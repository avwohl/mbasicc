#include "mbasic/program_io.hpp"
#include "mbasic/error.hpp"
#include "mbasic/lexer.hpp"
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <sys/stat.h>
#if !defined(_WIN32) && !defined(__DJGPP__)
#include <unistd.h>
#endif

namespace mbasic {

static std::string trim(const std::string& s) {
    auto first = s.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t") - first + 1);
}

int line_number(const std::string& text, std::optional<int> current) {
    auto s = trim(text);
    if (s == "." && current) return *current;
    if (s.empty()) fail(ErrorCode::SYNTAX_ERROR);
    int value = 0;
    for (char c : s) {
        if (c < '0' || c > '9') fail(ErrorCode::SYNTAX_ERROR);
        value = value * 10 + c - '0';
        if (value > 65529) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    }
    return value;
}

Range line_range(const std::string& text, std::optional<int> current, bool deletion) {
    auto s = trim(text);
    auto dash = s.find('-');
    if (s.empty() || (dash != std::string::npos && trim(s.substr(dash+1)).empty())) {
        if (deletion) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
        if (s.empty()) return {0, 65529};
    }
    int first = dash == 0 ? 0 : line_number(s.substr(0, dash), current);
    int last = dash == std::string::npos ? first :
        (trim(s.substr(dash+1)).empty() ? 65529 : line_number(s.substr(dash+1), current));
    if (first > last) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    return {first, last};
}

void delete_lines(Listing& lines, Range range) {
    auto [first, last] = range;
    if (first > last || !lines.count(last)) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    lines.erase(lines.lower_bound(first), lines.upper_bound(last));
}

int edit_line(Listing& lines, const std::string& line) {
    if (line.size() > 255) fail(ErrorCode::LINE_BUFFER_OVERFLOW);
    auto start = line.find_first_not_of(" \t");
    if (start == std::string::npos || !std::isdigit(static_cast<unsigned char>(line[start])))
        fail(ErrorCode::DIRECT_STATEMENT_IN_FILE);
    auto end = line.find_first_not_of("0123456789", start);
    int n = line_number(line.substr(start, end - start));
    if (end == std::string::npos || line.find_first_not_of(" \t", end) == std::string::npos) {
        if (!lines.erase(n)) fail(ErrorCode::UNDEFINED_LINE);
    } else {
        // Check numeric overflow before replacement. Statement syntax can wait until RUN.
        try {
            tokenize(line);
        } catch (const LexerError&) {
            // A stored program can contain a syntax error.
        }
        lines[n] = line;
    }
    return n;
}

static std::string update_targets(const std::string& line, const std::map<int,int>& numbers) {
    auto tokens = tokenize(line);
    std::string result;
    size_t start = 0;
    bool target = false;
    bool list = false;
    for (const Token& t : tokens) {
        using T = TokenType;
        if (t.type == T::LINE_NUMBER || (target && t.type == T::NUMBER)) {
            size_t pos = t.column - 1;
            size_t end = line.find_first_not_of("0123456789", pos);
            if (end == std::string::npos) end = line.size();
            if (end > pos) {
                int n = line_number(line.substr(pos, end-pos));
                auto it = numbers.find(n);
                if (it != numbers.end()) {
                    result.append(line, start, pos-start);
                    result += std::to_string(it->second);
                    start = end;
                }
            }
            target = false;
            continue;
        }
        if (list && t.type == T::COMMA) {
            target = true;
            continue;
        }
        list = t.type == T::GOTO || t.type == T::GOSUB;
        target = list || t.type == T::THEN || t.type == T::ELSE ||
                 t.type == T::RESTORE || t.type == T::RESUME || t.type == T::RUN;
    }
    result.append(line, start, std::string::npos);
    if (result.size() > 255) fail(ErrorCode::LINE_BUFFER_OVERFLOW);
    return result;
}

void renumber(Listing& lines, int first, int old, int step) {
    if (step <= 0) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    int previous = -1;
    std::map<int,int> numbers;
    for (const auto& entry : lines) {
        int n = entry.first;
        if (n >= old) {
            if (first <= previous || first > 65529) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
            numbers[n] = first;
            first += step;
        }
        previous = n >= old ? numbers.at(n) : n;
    }
    Listing next;
    for (const auto& [n, text] : lines)
        next.emplace(n >= old ? numbers.at(n) : n, update_targets(text, numbers));
    lines.swap(next);
}

std::string program_path(const std::string& name) {
    if (name.empty() || name.find('\0') != std::string::npos) fail(ErrorCode::BAD_FILE_NAME);
    auto base = name.find_last_of("/\\:") + 1;
    if (name.back() == '.') return name.substr(0, name.size()-1);
    if (name.find('.', base) != std::string::npos) return name;
    return name + ".bas";
}

void read_program(Listing& lines, const std::string& name, bool merge, std::optional<Range> deletion,
                  bool exact_path) {
    auto path = exact_path ? name : program_path(name);
    std::ifstream file(path, std::ios::binary);
    if (!file && path == name + ".bas") file.open(name + ".BAS", std::ios::binary);
    if (!file && path != name) file.open(name, std::ios::binary);
    if (!file) fail(ErrorCode::FILE_NOT_FOUND);
    int first = file.peek();
    if (file.bad()) fail(ErrorCode::DISK_IO_ERROR);
    if (first == 0xff || first == 0xfe) fail(ErrorCode::BAD_FILE_MODE);
    if (deletion) delete_lines(lines, *deletion);
    if (!merge) lines.clear();
    std::string line;
    auto finish = [&] {
        if (!trim(line).empty()) edit_line(lines, line);
        line.clear();
    };
    char ch;
    while (file.get(ch) && ch != '\x1a') {
        if (ch == '\n' || ch == '\r') finish();
        else {
            if (line.size() == 255) fail(ErrorCode::LINE_BUFFER_OVERFLOW);
            line += ch;
        }
    }
    if (file.bad()) fail(ErrorCode::DISK_IO_ERROR);
    finish();
}

void save_program(const Listing& lines, const std::string& name) {
    auto path = program_path(name);
    std::ifstream existing(path, std::ios::binary);
    if (existing) {
        int first = existing.peek();
        if (first == 0xff || first == 0xfe) fail(ErrorCode::BAD_FILE_MODE);
        existing.close();
    }
    std::ofstream file(path);
    for (const auto& entry : lines) file << entry.second << '\n';
    file.close();
    if (!file) fail(ErrorCode::DISK_IO_ERROR);
}

void rename_file(const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from.find('\0') != std::string::npos ||
        to.find('\0') != std::string::npos) fail(ErrorCode::BAD_FILE_NAME);
#if defined(_WIN32) || defined(__DJGPP__)
    struct stat info;
    if (stat(to.c_str(), &info) == 0) fail(ErrorCode::FILE_ALREADY_EXISTS);
    if (std::rename(from.c_str(), to.c_str()) == 0) return;
#else
    // A link cannot replace the destination, even if another process creates it.
    if (::link(from.c_str(), to.c_str()) == 0) {
        if (::unlink(from.c_str()) == 0) return;
        fail(ErrorCode::DISK_IO_ERROR);
    }
#endif
    if (errno == EEXIST) fail(ErrorCode::FILE_ALREADY_EXISTS);
    fail(errno == ENOENT ? ErrorCode::FILE_NOT_FOUND : ErrorCode::DISK_IO_ERROR);
}

} // namespace mbasic
