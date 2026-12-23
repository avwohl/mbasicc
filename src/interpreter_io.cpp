#include "mbasic/interpreter.hpp"
#include <algorithm>
#include <cctype>
#include <iostream>

namespace mbasic {

static int file_number(const Value& index) {
    return checked_number(index, 1, 15, ErrorCode::BAD_FILE_NUMBER);
}

int Interpreter::channel(const Value& index) {
    int number = file_number(index);
    if (!runtime_.files.count(number)) fail(ErrorCode::BAD_FILE_NUMBER);
    return number;
}

void Interpreter::exec_open(OpenStmt& s) {
    auto mode = s.mode;
    if (s.mode_expr) {
        auto text = string_value(eval(*s.mode_expr));
        if (text.empty()) fail(ErrorCode::BAD_FILE_MODE);
        switch (std::toupper(static_cast<unsigned char>(text.front()))) {
            case 'I': mode = FileMode::INPUT; break;
            case 'O': mode = FileMode::OUTPUT; break;
            case 'A': mode = FileMode::APPEND; break;
            case 'R': mode = FileMode::RANDOM; break;
            default: fail(ErrorCode::BAD_FILE_MODE);
        }
    }
    int n = file_number(eval(s.file_number));
    if (runtime_.files.count(n)) fail(ErrorCode::FILE_ALREADY_OPEN);
    auto name = string_value(eval(s.filename));
    if (name.empty() || name.find('\0') != std::string::npos) fail(ErrorCode::BAD_FILE_NAME);
    if (s.record_length && mode != FileMode::RANDOM) fail(ErrorCode::SYNTAX_ERROR);
    int length = s.record_length ? checked_number(eval(*s.record_length), 0, 128) : 128;

    auto flags = std::ios::binary;
    switch (mode) {
        case FileMode::INPUT: flags |= std::ios::in; break;
        case FileMode::OUTPUT: flags |= std::ios::out | std::ios::trunc; break;
        case FileMode::APPEND: flags |= std::ios::out | std::ios::app; break;
        case FileMode::RANDOM: flags |= std::ios::in | std::ios::out; break;
    }
    std::fstream file(name, flags);
    if (!file && mode == FileMode::RANDOM) {
        // Append mode creates a missing file and preserves an existing file.
        std::ofstream create(name, std::ios::app | std::ios::binary);
        create.close();
        if (create) file.open(name, flags);
    }
    if (!file) fail(mode == FileMode::INPUT ? ErrorCode::FILE_NOT_FOUND : ErrorCode::DISK_IO_ERROR);
    runtime_.files.emplace(n, std::move(file));
    runtime_.modes[n] = mode;
    runtime_.columns[n] = 0;
    if (mode == FileMode::RANDOM) {
        auto& buf = runtime_.field_buffers[n];
        buf.buffer.assign(length, '\0');
        buf.current_record = 0;
        buf.cursor = 0;
        buf.eof = false;
        runtime_.refresh_fields(n);
    }
}

void Interpreter::exec_close(CloseStmt& s) {
    if (s.file_numbers.empty()) runtime_.close_files();
    for (const auto& expr : s.file_numbers) {
        int n = file_number(eval(expr));
        runtime_.files.erase(n);
        runtime_.modes.erase(n);
        runtime_.columns.erase(n);
    }
}

void Interpreter::exec_field(FieldStmt& s) {
    int n = channel(eval(s.file_number));
    if (runtime_.modes.at(n) != FileMode::RANDOM) fail(ErrorCode::BAD_FILE_MODE);
    auto& buf = runtime_.field_buffers.at(n);
    int offset = 0;
    for (auto& field : s.fields) {
        int width = byte_value(eval(field.width));
        if (offset+width > static_cast<int>(buf.buffer.size())) fail(ErrorCode::FIELD_OVERFLOW);
        auto name = runtime_.key(field.variable.name);
        if (runtime_.resolve_type(name) != VarType::STRING) fail(ErrorCode::TYPE_MISMATCH);
        for (auto& entry : runtime_.field_buffers) entry.second.fields.erase(name);
        buf.fields[name] = {offset, width};
        offset += width;
    }
    runtime_.refresh_fields(n);
}

void Interpreter::transfer_record(Expr& file, std::optional<Expr>& record, bool write) {
    int n = channel(eval(file));
    if (runtime_.modes.at(n) != FileMode::RANDOM) fail(ErrorCode::BAD_FILE_MODE);
    auto& stream = runtime_.files.at(n);
    auto& buf = runtime_.field_buffers.at(n);
    int r = record ? checked_number(eval(*record), 1, 65535, ErrorCode::BAD_RECORD_NUMBER)
                   : buf.current_record + 1;
    if (r > 65535) fail(ErrorCode::BAD_RECORD_NUMBER);
    std::streamoff length = buf.buffer.size();
    auto offset = (r-1)*length;
    stream.clear();
    if (write) {
        stream.seekp(offset);
        stream.write(buf.buffer.data(), length);
        stream.flush();
        if (!stream) fail(ErrorCode::DISK_IO_ERROR);
    } else {
        stream.seekg(offset);
        if (!stream) fail(ErrorCode::DISK_IO_ERROR);
        stream.read(buf.buffer.data(), length);
        if (stream.bad()) fail(ErrorCode::DISK_IO_ERROR);
        buf.eof = stream.gcount() != length;
        std::fill(buf.buffer.begin()+stream.gcount(), buf.buffer.end(), '\0');
        runtime_.refresh_fields(n);
    }
    buf.current_record = r;
    buf.cursor = 0;
    runtime_.columns[n] = 0;
}

void Interpreter::exec_get(GetStmt& s) {
    transfer_record(s.file_number, s.record_number, false);
}

void Interpreter::exec_put(PutStmt& s) {
    transfer_record(s.file_number, s.record_number, true);
}

void Interpreter::align_field(const VariableExpr& dest, const Expr& source, bool right) {
    size_t width = string_value(runtime_.get_variable(dest.name)).size();
    auto text = string_value(eval(source)).substr(0,width);
    if (right) text.insert(0, width-text.size(), ' ');
    else text.resize(width, ' ');
    runtime_.set_field(dest.name, text);
}

void Interpreter::exec_lset(LsetStmt& s) {
    align_field(s.variable, s.value, false);
}

void Interpreter::exec_rset(RsetStmt& s) {
    align_field(s.variable, s.value, true);
}

int Interpreter::read_byte(int file, bool consume) {
    auto mode = runtime_.modes.at(file);
    if (mode == FileMode::RANDOM) {
        auto& buf = runtime_.field_buffers.at(file);
        if (buf.cursor >= buf.buffer.size()) return -1;
        unsigned char c = buf.buffer[buf.cursor];
        if (consume) ++buf.cursor;
        return c;
    }
    if (mode != FileMode::INPUT) fail(ErrorCode::BAD_FILE_MODE);
    auto& stream = runtime_.files.at(file);
    int c = stream.peek();
    if (stream.bad()) fail(ErrorCode::DISK_IO_ERROR);
    if (c == 0x1a || c == EOF) return -1;
    if (consume) stream.get();
    return c;
}

Value Interpreter::builtin_eof(const std::vector<Value>& args) {
    int n = channel(args[0]);
    bool end = runtime_.modes.at(n) == FileMode::RANDOM ?
        runtime_.field_buffers.at(n).eof : read_byte(n, false) < 0;
    return static_cast<int16_t>(end ? -1 : 0);
}

Value Interpreter::builtin_lof(const std::vector<Value>& args) {
    int n = channel(args[0]);
    auto& stream = runtime_.files.at(n);
    auto mode = runtime_.modes.at(n);
    if (mode == FileMode::OUTPUT || mode == FileMode::APPEND)
        return static_cast<float>(std::streamoff(stream.tellp()) / 128);
    auto state = stream.rdstate();
    stream.clear();
    auto pos = stream.tellg();
    stream.seekg(0, std::ios::end);
    std::streamoff bytes = stream.tellg();
    stream.seekg(pos);
    if (!stream) fail(ErrorCode::DISK_IO_ERROR);
    stream.clear(state);
    return static_cast<float>((bytes+127) / 128);
}

Value Interpreter::builtin_loc(const std::vector<Value>& args) {
    int n = channel(args[0]);
    auto& stream = runtime_.files.at(n);
    auto mode = runtime_.modes.at(n);
    if (mode == FileMode::RANDOM)
        return static_cast<float>(runtime_.field_buffers.at(n).current_record);
    if (mode == FileMode::INPUT) {
        auto state = stream.rdstate();
        stream.clear();
        std::streamoff pos = stream.tellg();
        stream.clear(state);
        return static_cast<float>(std::max<std::streamoff>(1, (pos+127)/128));
    }
    return static_cast<float>(std::streamoff(stream.tellp())/128);
}

Value Interpreter::builtin_input_func(const std::vector<Value>& args) {
    int count = checked_number(args[0], 1, 255);
    int file = args.size() == 2 ? channel(args[1]) : 0;
    std::string text;
    while (count--) {
        int c = file ? read_byte(file, true) : std::cin.get();
        if (c < 0) {
            if (file && runtime_.modes.at(file) == FileMode::RANDOM) fail(ErrorCode::FIELD_OVERFLOW);
            fail(ErrorCode::INPUT_PAST_END);
        }
        text += static_cast<char>(c);
    }
    return text;
}

// Leave the first byte of the next field for the next INPUT statement.
template<class Read>
static std::string read_field(Read read, bool numeric, bool line = false) {
    auto space = [&] { return read(false) == ' ' || read(false) == '\t'; };
    if (!line) while (space()) read(true);
    std::string text;
    bool quoted = !line && read(false) == '"';
    if (quoted) read(true);
    for (;;) {
        int ch = read(false);
        if (ch < 0 || ch == '\r' || ch == '\n') break;
        if (quoted && ch == '"') {
            read(true);
            break;
        }
        if (!line && !quoted && (ch == ',' || (numeric && space()))) break;
        text += static_cast<char>(read(true));
        if (text.size() > 255) fail(ErrorCode::STRING_TOO_LONG);
    }
    if (!line) {
        if (!quoted) text.erase(text.find_last_not_of(" \t")+1);
        while (space()) read(true);
    }
    int ch = read(false);
    if (ch == '\r' || ch == '\n' || (!line && ch == ',')) {
        read(true);
        if (ch == '\r' && read(false) == '\n') read(true);
    }
    return text;
}

void Interpreter::exec_input(InputStmt& s) {
    int file = s.file_number ? channel(eval(*s.file_number)) : 0;
    std::string prompt = s.prompt ? string_value(eval(*s.prompt)) : "";
    if (!s.suppress_question) prompt += "? ";
    for (;;) {
        std::string response;
        size_t cursor = 0;
        if (!file) {
            int col = io_->get_column();
            response = io_->input(prompt);
            if (s.same_line) io_->set_column(col + prompt.size() + response.size());
        }
        auto read = [&](bool consume) -> int {
            if (file) return read_byte(file,consume);
            if (cursor >= response.size()) return -1;
            unsigned char c = response[cursor];
            if (consume) ++cursor;
            return c;
        };
        try {
            bool first = true;
            for (auto& var : s.variables) {
                if (read(false) < 0) {
                    if (file) fail(ErrorCode::INPUT_PAST_END);
                    if (!first) {
                        response = io_->input("?? ");
                        cursor = 0;
                    }
                }
                first = false;
                auto type = std::visit([&](const auto& v) { return runtime_.resolve_type(v.name); }, var);
                auto field = read_field(read, type != VarType::STRING);
                if (type == VarType::STRING) set_lvalue(var, field);
                else set_lvalue(var, input_number(field, type, file != 0));
            }
            if (!file && cursor < response.size()) io_->print("?Extra ignored\n");
            return;
        } catch (const RuntimeError& e) {
            if (file || (e.error_code != ErrorCode::SYNTAX_ERROR && e.error_code != ErrorCode::OVERFLOW_ERROR))
                throw;
            io_->print("?Redo from start\n");
        }
    }
}

void Interpreter::exec_line_input(LineInputStmt& s) {
    if (runtime_.resolve_type(s.variable.name) != VarType::STRING) fail(ErrorCode::TYPE_MISMATCH);
    std::string text;
    if (s.file_number) {
        int file = channel(eval(*s.file_number));
        if (read_byte(file,false) < 0) fail(ErrorCode::INPUT_PAST_END);
        text = read_field([&](bool consume) { return read_byte(file, consume); }, false, true);
    } else {
        auto prompt = s.prompt ? string_value(eval(*s.prompt)) : std::string{};
        int col = io_->get_column();
        text = io_->input(prompt);
        if (s.same_line) io_->set_column(col + prompt.size() + text.size());
    }
    runtime_.set_variable(s.variable.name, text);
}

} // namespace mbasic
