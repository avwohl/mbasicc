#include <iostream>
#include <fstream>
#include <sstream>
#include <map>
#include <iomanip>
#include "mbasic/program_io.hpp"
#if !defined(__DJGPP__)
#include <filesystem>
#endif
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#if defined(__DJGPP__)
#include <dir.h>  // findfirst/findnext for FILES command
#endif
#include "mbasic/readline.hpp"
#include "mbasic/lexer.hpp"
#include "mbasic/parser.hpp"
#include "mbasic/runtime.hpp"
#include "mbasic/interpreter.hpp"
#include "mbasic/error.hpp"

// Maximum line length (MBASIC limit)
constexpr size_t MAX_LINE_LENGTH = 255;

// Read a line with optional pre-filled text for editing
std::string read_line_prefilled(const char* prompt, const std::string& prefill) {
    return mbasic::readline_getline_prefilled(prompt, prefill);
}

// Read a line with editing support
std::string read_line(const char* prompt = "", bool check_length = false) {
    std::string result = mbasic::readline_getline(prompt);

    if (result == "\x04") {
        return result;  // EOF marker
    }

    // Check for line buffer overflow if requested
    if (check_length && result.size() > MAX_LINE_LENGTH) {
        std::cerr << "?" << mbasic::error_message(mbasic::ErrorCode::LINE_BUFFER_OVERFLOW) << "\n";
        return "";  // Return empty to indicate error
    }

    return result;
}

void print_tokens(const std::vector<mbasic::Token>& tokens) {
    for (const auto& tok : tokens) {
        std::cout << mbasic::token_type_name(tok.type);
        if (!tok.value.empty()) {
            std::cout << "(" << tok.value << ")";
        }
        if (!tok.original_case.empty() && tok.original_case != tok.value) {
            std::cout << "[" << tok.original_case << "]";
        }
        std::cout << " ";
        if (tok.type == mbasic::TokenType::NEWLINE) {
            std::cout << "\n";
        }
    }
    std::cout << std::endl;
}

void print_program(const mbasic::Program& program) {
    std::cout << "Parsed " << program.lines.size() << " lines:\n";
    for (const auto& line : program.lines) {
        std::cout << "  Line " << line.line_number << ": "
                  << line.statements.size() << " statement(s)\n";
    }
}

namespace {
using namespace mbasic;

Program compile_listing(const Listing& lines) {
    Program program;
    for (const auto& [n, text] : lines) {
        Line line;
        try {
            auto parsed = Parser(tokenize(text + "\n"), true).parse();
            line = std::move(parsed.lines.at(0));
        } catch (const MBasicError&) {
            // An unreachable syntax error must not prevent RUN.
            line.line_number = n;
            auto error = std::make_unique<ErrorStmt>();
            error->error_code = make_expr<NumberExpr>(double(ErrorCode::SYNTAX_ERROR), n, 1);
            line.statements.emplace_back(std::move(error));
        }
        line.source_text = text;
        program.lines.push_back(std::move(line));
    }
    return program;
}

struct BasicSession {
    Listing lines;
    Program program;
    Program direct;
    Runtime runtime;
    ConsoleIO io;
    std::optional<PC> continuation;
    std::optional<int> current;
    int increment = 10;

    void edited() {
        continuation.reset();
        runtime.clear();
        runtime.statements = StatementTable{};
        runtime.pc = PC::halted();
        program = Program{};
    }

    void enter(const std::string& text) {
        current = edit_line(lines, text);
        edited();
    }

    void install(Program next, std::optional<int> start = {}) {
        continuation.reset();
        program = std::move(next);
        runtime.load(program);
        runtime.direct_mode = false;
        if (start) {
            runtime.pc = runtime.statements.find_line(*start);
            if (!runtime.pc.is_running()) {
                runtime.pc.line = -1;
                fail(ErrorCode::UNDEFINED_LINE);
            }
        }
    }

    void transfer(const InterpreterState& state) {
        const auto& chain = state.chain_request;
        const auto& run = state.run_request;
        bool merge = chain ? chain->merge : run->merge;
        Listing next = merge ? lines : Listing{};
        read_program(next, chain ? chain->filename : run->filename,
                     merge, chain ? chain->deletion : std::nullopt);
        auto parsed = compile_listing(next);
        if (chain) runtime.retain_common(program, chain->all, merge);
        else runtime.reset();
        lines = std::move(next);
        current = lines.empty() ? std::optional<int>{} : lines.rbegin()->first;
        install(std::move(parsed), chain ? chain->line_number : run->start_line);
        if (run && run->load_only) runtime.pc = PC::halted();
    }

    bool execute() {
        while (runtime.pc.is_running()) {
            Interpreter interp(runtime, &io);
            interp.run();
            const auto& state = interp.state();
            if (runtime.cleared) {
                continuation.reset();
                runtime.cleared = false;
            }
            if (state.chain_request || state.run_request || state.delete_request) {
                try {
                    if (state.delete_request) {
                        delete_lines(lines, *state.delete_request);
                        edited();
                        return true;
                    }
                    transfer(state);
                    continue;
                } catch (const RuntimeError& error) {
                    if (interp.handle_error(error)) continue;
                }
            }
            if (state.error) {
                auto& error = *state.error;
                if (io.get_column()) io.print("\n");
                std::cerr << "?" << error.message;
                if (error.pc.line >= 0) std::cerr << " in " << error.pc.line;
                std::cerr << "\n";
                return false;
            }
            if (runtime.pc.reason == StopReason::STOP && runtime.pc.line >= 0) {
                io.print("Break in " + std::to_string(runtime.pc.line) + "\n");
                continuation = runtime.statements.next(runtime.pc);
            }
        }
        return true;
    }

    bool run(std::optional<int> start = {}) {
        auto next = compile_listing(lines);
        runtime.reset();
        install(std::move(next), start);
        return execute();
    }

    void resume() {
        if (!continuation) fail(ErrorCode::CANT_CONTINUE);
        runtime.direct_mode = false;
        runtime.pc = *continuation;
        continuation.reset();
        execute();
    }

    void immediate(const std::string& text) {
        if (program.lines.empty() && !lines.empty()) {
            program = compile_listing(lines);
            runtime.load(program);
        }
        auto parsed = parse("0 " + text + "\n");
        if (parsed.lines.empty() || parsed.lines[0].statements.empty()) return;
        direct = std::move(parsed);
        runtime.statements.set_direct(direct.lines.front());
        runtime.direct_mode = true;
        runtime.pc = PC::running_at(-1,0);
        execute();
        runtime.direct_mode = false;
    }
};

std::vector<std::string> arguments(std::string s, size_t limit) {
    std::vector<std::string> result;
    while (true) {
        size_t comma = s.find(',');
        auto arg = s.substr(0,comma);
        if (arg.find_first_not_of(" \t") == std::string::npos) arg.clear();
        result.push_back(arg);
        if (comma == std::string::npos) break;
        if (result.size() == limit) fail(ErrorCode::SYNTAX_ERROR);
        s.erase(0, comma+1);
    }
    return result;
}

std::string file_argument(const std::string& text, bool save) {
    std::istringstream in(text);
    std::string name;
    if (in.peek() == '"') {
        if (!std::getline(in.ignore(), name, '"') || in.eof()) fail(ErrorCode::SYNTAX_ERROR);
    } else {
        std::getline(in, name, ',');
        if (!in.eof()) in.unget();
    }
    in >> std::ws;
    if (!in.eof()) {
        char comma, option;
        if (!save || !(in >> comma >> option) || comma != ',' || !(in >> std::ws).eof())
            fail(ErrorCode::SYNTAX_ERROR);
        if (std::toupper(option) == 'P') fail(ErrorCode::BAD_FILE_MODE);
        if (std::toupper(option) != 'A') fail(ErrorCode::SYNTAX_ERROR);
    }
    if (name.empty()) fail(ErrorCode::BAD_FILE_NAME);
    return name;
}

#if !defined(__DJGPP__)
bool wildcard(const std::string& name, const std::string& pattern) {
    size_t star = std::string::npos, retry = 0, i = 0, j = 0;
    while (i < name.size()) {
        if (j < pattern.size() && pattern[j] == '*') {
            star = j++;
            retry = i;
        } else if (j < pattern.size() && (pattern[j] == '?' ||
                   std::toupper((unsigned char)pattern[j]) == std::toupper((unsigned char)name[i]))) {
            ++i;
            ++j;
        } else if (star != std::string::npos) {
            j = star + 1;
            i = ++retry;
        } else return false;
    }
    return pattern.find_first_not_of('*', j) == std::string::npos;
}
#endif

void list_files(const std::string& pattern) {
#if defined(__DJGPP__)
    struct ffblk ff;
    int done = findfirst(pattern.c_str(), &ff, FA_RDONLY | FA_ARCH);
    while (!done) {
        std::cout << ff.ff_name << "\n";
        done = findnext(&ff);
    }
#else
    namespace fs = std::filesystem;
    fs::path path(pattern);
    auto dir = path.has_parent_path() ? path.parent_path() : fs::path(".");
    std::set<std::string> names;
    for (auto& entry : fs::directory_iterator(dir)) {
        auto name = entry.path().filename().string();
        if (entry.is_regular_file() && wildcard(name, path.filename().string())) names.insert(name);
    }
    for (const auto& name : names) std::cout << name << "\n";
#endif
}

void command(BasicSession& session, const std::string& line) {
    size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos) return;
    if (std::isdigit(static_cast<unsigned char>(line[start]))) {
        session.enter(line);
        return;
    }
    size_t pos = line.find_first_of(" \t", start);
    std::string word = line.substr(start, pos-start);
    for (char& c : word) c = std::toupper(static_cast<unsigned char>(c));
    pos = line.find_first_not_of(" \t", pos);
    auto rest = pos == std::string::npos ? "" : line.substr(pos);
    auto& lines = session.lines;
    if (word == "SYSTEM" || word == "QUIT" || word == "EXIT") {
        session.runtime.system_exit = true;
    } else if (word == "NEW" && rest.empty()) {
        lines.clear();
        session.current.reset();
        session.edited();
    } else if (word == "RUN" && rest.empty()) {
        session.run();
    } else if (word == "RUN" && std::isdigit(static_cast<unsigned char>(rest.front()))) {
        session.run(line_number(rest));
    } else if (word == "CONT" && rest.empty()) {
        session.resume();
    } else if (word == "LIST" || word == "LLIST" || word == "DELETE") {
        auto range = line_range(rest, session.current, word == "DELETE");
        if (word == "DELETE") {
            delete_lines(lines, range);
            session.edited();
        } else {
            for (auto it = lines.lower_bound(range.first); it != lines.end() && it->first <= range.second; ++it)
                std::cout << it->second << "\n";
        }
    } else if (word == "SAVE") {
        save_program(lines, file_argument(rest, true));
    } else if (word == "FILES") {
        list_files(rest.empty() ? "*" : file_argument(rest, false));
    } else if (word == "AUTO") {
        auto args = arguments(rest, 2);
        int n = args[0].empty() ? 10 : line_number(args[0], session.current);
        int step = args.size() == 1 ? 10 : args[1].empty() ? session.increment : line_number(args[1]);
        if (step == 0) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
        session.increment = step;
        while (n <= 65529) {
            auto prefix = std::to_string(n) + " ";
            auto text = read_line(prefix.c_str());
            if (text.empty() || text == "\x04") break;
            session.enter(prefix + text);
            n += step;
        }
    } else if (word == "EDIT") {
        int n = line_number(rest, session.current);
        if (!lines.count(n)) fail(ErrorCode::UNDEFINED_LINE);
        auto text = read_line_prefilled("", lines.at(n));
        if (text == "\x04") return;
        if (text.empty() || !std::isdigit(static_cast<unsigned char>(text.front())))
            text = std::to_string(n) + " " + text;
        int updated = edit_line(lines, text);
        if (n != updated) lines.erase(n);
        session.current = updated;
        session.edited();
    } else if (word == "RENUM") {
        auto args = arguments(rest, 3);
        args.resize(3);
        int first = args[0].empty() ? 10 : line_number(args[0]);
        int old = args[1].empty() ? 0 : line_number(args[1]);
        int step = args[2].empty() ? 10 : line_number(args[2]);
        renumber(lines, first, old, step);
        if (!lines.empty()) session.current = lines.rbegin()->first;
        session.edited();
    } else if ((word == "LOAD" || word == "RUN" || word == "MERGE") &&
               !rest.empty() && rest[0] != '"' && rest.find('$') == std::string::npos) {
        // Also accept an unquoted host path.
        auto comma = rest.find(',');
        session.immediate(word + " \"" + rest.substr(0,comma) + "\"" +
                          (comma == std::string::npos ? "" : rest.substr(comma)));
    } else {
        session.immediate(line);
    }
}
} // namespace

void run_repl() {
    std::cout << "MBASIC 5.21 Interpreter (C++ Edition)\n";
    std::cout << "Copyright (c) 2025. Type SYSTEM to exit.\n\n";
    BasicSession session;
    while (!session.runtime.system_exit) {
        auto line = read_line("Ok\n", true);
        if (line == "\x04" || (line.empty() && std::cin.eof())) break;
        try {
            command(session, line);
        } catch (const mbasic::MBasicError& error) {
            std::cerr << "?" << error.what() << "\n";
        } catch (const std::exception& error) {
            std::cerr << "?" << error.what() << "\n";
        }
    }
}

int main(int argc, char* argv[]) {
    enum class Mode { TOKENIZE, PARSE, RUN };
    Mode mode = Mode::RUN;  // Default to run

    int file_arg = 1;

    // Parse flags
    while (file_arg < argc && argv[file_arg][0] == '-') {
        std::string flag = argv[file_arg];
        if (flag == "--parse") {
            mode = Mode::PARSE;
        } else if (flag == "--tokenize" || flag == "-t") {
            mode = Mode::TOKENIZE;
        } else if (flag == "--run" || flag == "-r") {
            mode = Mode::RUN;
        } else if (flag == "--help" || flag == "-h") {
            std::cout << "MBASIC 5.21 Interpreter (C++ Edition)\n\n";
            std::cout << "Usage: mbasicc [OPTIONS] [filename.bas]\n\n";
            std::cout << "Options:\n";
            std::cout << "  --run, -r       Run the program (default)\n";
            std::cout << "  --parse         Parse and show AST structure\n";
            std::cout << "  --tokenize, -t  Tokenize and show tokens\n";
            std::cout << "  --help, -h      Show this help\n\n";
            std::cout << "If no file is specified, enters interactive REPL mode.\n";
            std::cout << "\nInteractive commands:\n";
            std::cout << "  NEW             Clear program\n";
            std::cout << "  RUN [n]         Run from the start or line n\n";
            std::cout << "  LIST [n[-m]]    List program lines\n";
            std::cout << "  LOAD \"file\"[,R] Load ASCII source and optionally run it\n";
            std::cout << "  SAVE \"file\"[,A] Save an ASCII program\n";
            std::cout << "  CONT            Continue after STOP\n";
            std::cout << "  SYSTEM          Exit interpreter\n";
            std::cout << "\nRepository: https://github.com/avwohl/mbasicc\n";
            std::cout << "Report bugs: https://github.com/avwohl/mbasicc/issues\n";
            return 0;
        } else {
            std::cerr << "Unknown option: " << flag << "\n";
            return 1;
        }
        file_arg++;
    }

    if (file_arg < argc) {
        std::string filename = argv[file_arg];
        if (mode == Mode::RUN) {
            try {
                BasicSession session;
                mbasic::read_program(session.lines, filename, false, {}, true);
                return session.run() ? 0 : 1;
            } catch (const std::exception& error) {
                std::cerr << "?" << error.what() << "\n";
                return 1;
            }
        }
        std::ifstream file(filename);
        if (!file) {
            std::cerr << "Error: Could not open file: " << filename << "\n";
            return 1;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        std::string source = buffer.str();

        try {
            switch (mode) {
                case Mode::TOKENIZE: {
                    auto tokens = mbasic::tokenize(source);
                    print_tokens(tokens);
                    break;
                }
                case Mode::PARSE: {
                    auto program = mbasic::parse(source);
                    print_program(program);
                    break;
                }
                case Mode::RUN: {
                    return 1;
                    break;
                }
            }
        } catch (const mbasic::ParseError& e) {
            std::cerr << "?" << e.what() << "\n";
            return 1;
        } catch (const mbasic::LexerError& e) {
            std::cerr << "?" << e.what() << "\n";
            return 1;
        } catch (const std::exception& e) {
            std::cerr << "?" << e.what() << "\n";
            return 1;
        }
    } else {
        // Interactive mode
        run_repl();
    }

    return 0;
}
