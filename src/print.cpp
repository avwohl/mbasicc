#include "mbasic/interpreter.hpp"
#include <algorithm>
#include <iomanip>
#include <math.h>
#include <sstream>

namespace mbasic {

int Interpreter::output_channel(const std::optional<Expr>& file) {
    if (!file) return 0;
    int n = channel(eval(*file));
    if (runtime_.modes.at(n) == FileMode::INPUT) fail(ErrorCode::BAD_FILE_MODE);
    return n;
}

int Interpreter::column(int file) {
    return file ? static_cast<int>(runtime_.columns.at(file)) : io_->get_column();
}

void Interpreter::emit(int file, const std::string& text) {
    if (!file) {
        io_->print(text);
        return;
    }
    if (runtime_.modes.at(file) == FileMode::RANDOM) {
        auto& buf = runtime_.field_buffers.at(file);
        if (text.size() > buf.buffer.size()-buf.cursor) fail(ErrorCode::FIELD_OVERFLOW);
        std::copy(text.begin(), text.end(), buf.buffer.begin()+buf.cursor);
        buf.cursor += text.size();
        runtime_.refresh_fields(file);
    } else {
        auto& stream = runtime_.files.at(file);
        stream.write(text.data(), text.size());
        stream.flush();
        if (!stream) fail(ErrorCode::DISK_IO_ERROR);
    }
    auto& col = runtime_.columns.at(file);
    for (char ch : text) col = ch == '\n' || ch == '\r' ? 0 : col+1;
}

void Interpreter::print_list(PrintStmt& s, int file, bool prefix) {
    for (size_t i = 0; i < s.expressions.size(); ++i) {
        const auto& expr = s.expressions[i];
        const auto* fn = std::get_if<std::unique_ptr<FunctionCallExpr>>(&expr);
        if (fn && ((*fn)->name == "tab" || (*fn)->name == "spc")) {
            bool tab = (*fn)->name == "tab";
            int n = to_integer(eval((*fn)->args.front()));
            int offset = std::max(0, n - (tab ? 1 : 0));
            int width = io_->get_width();
            if (!file && width > 0 && width < 255) offset %= width;
            if (tab) {
                if (offset < column(file)) emit(file, "\n");
                offset -= column(file);
            }
            emit(file, std::string(offset, ' '));
        } else {
            emit(file, to_string(eval(expr)));
        }
        if (s.separators[i] == ',') {
            int spaces = 14 - column(file)%14;
            if (!file && io_->get_width() < 255 && column(file)+spaces >= io_->get_width())
                emit(file, "\n");
            else emit(file, std::string(spaces, ' '));
        }
    }
    if (s.invalid_separator) fail(ErrorCode::SYNTAX_ERROR);
    if (!prefix && (s.separators.empty() || !s.separators.back())) emit(file, "\n");
}

void Interpreter::exec_print(PrintStmt& s) {
    print_list(s, output_channel(s.file_number));
}

void Interpreter::exec_write(WriteStmt& s) {
    int file = output_channel(s.file_number);
    bool first = true;
    for (const auto& expr : s.expressions) {
        if (!first) emit(file, ",");
        first = false;
        auto value = eval(expr);
        emit(file, is_string(value) ? '"' + string_value(value) + '"' : number_text(value));
    }
    emit(file, "\n");
}

namespace {
struct NumericField {
    size_t width = 0;
    int integers = 0;
    int decimals = 0;
    bool leading_sign = false;
    bool stars = false;
    bool currency = false;
    bool group = false;
    bool point = false;
    bool exponent = false;
    char trailing_sign = 0;

    bool scan(const std::string& fmt, size_t start) {
        size_t i = start;
        leading_sign = fmt[i] == '+';
        if (leading_sign) ++i;
        stars = fmt.compare(i, 2, "**") == 0;
        if (stars) i += 2;
        if (stars && fmt[i] == '$') {
            currency = true;
            ++i;
        } else if (!stars && fmt.compare(i, 2, "$$") == 0) {
            currency = true;
            i += 2;
        }
        if (!stars && !currency && fmt[i] != '#' && fmt.compare(i, 2, ".#") != 0) return false;
        while (fmt[i] == '#' || fmt[i] == ',') {
            if (fmt[i++] == ',') group = true;
            else ++integers;
        }
        if (fmt[i] == '.') {
            point = true;
            ++i;
            while (fmt[i] == '#') { ++decimals; ++i; }
        }
        if (i-start > 24) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
        if (fmt.compare(i, 4, "^^^^") == 0) {
            exponent = true;
            i += 4;
        }
        if (!leading_sign && (fmt[i] == '+' || fmt[i] == '-')) trailing_sign = fmt[i++];
        width = i-start;
        return true;
    }

    std::string format(const Value& value) const {
        double n = to_number(value);
        long double magnitude = std::abs(n);
        int power = 0;
        if (exponent && magnitude != 0) {
            int places = std::max(1, integers - (!leading_sign && !trailing_sign ? 1 : 0));
            power = static_cast<int>(std::floor(std::log10(magnitude))) - places + 1;
            magnitude /= std::pow(10.0L, power);
        }
        // Free output and formatted output use the same significant digit limit.
        int precision = get_type(value) == VarType::DOUBLE ? 16 : 6;
        int places = magnitude == 0 ? decimals :
            std::min(decimals, precision-1-static_cast<int>(std::floor(std::log10(magnitude))));
        long double scale = std::pow(10.0L, places);
        long double scaled = magnitude*scale;
        if (get_type(value) == VarType::SINGLE && places < precision-1)
            scaled = static_cast<float>(scaled);
        if (std::isfinite(scaled) && scale != 0) magnitude = ::round(scaled)/scale;
        std::ostringstream out;
        out << std::fixed << std::setprecision(decimals) << magnitude;
        auto text = out.str();
        if (point && !decimals) text += '.';
        int sign = (n < 0 && !trailing_sign && !leading_sign) ? 1 : 0;
        if (integers <= sign && decimals && text.front() == '0') text.erase(0,1);
        if (group && !exponent) {
            int end = static_cast<int>(text.size()) - decimals - (point ? 1 : 0);
            for (int i = end-3; i > 0; i -= 3) text.insert(i, 1, ',');
        }
        if (exponent) {
            std::ostringstream suffix;
            suffix << (get_type(value) == VarType::DOUBLE ? 'D' : 'E') << (power < 0 ? '-' : '+')
                   << std::setfill('0') << std::setw(2) << std::abs(power);
            text += suffix.str();
        }
        if (currency) text.insert(0, 1, '$');
        if (trailing_sign) text += n < 0 ? '-' : trailing_sign == '+' ? '+' : ' ';
        else if (n < 0 || leading_sign) text.insert(0, 1, n < 0 ? '-' : '+');
        if (text.size() > width) return "%" + text;
        return std::string(width-text.size(), stars ? '*' : ' ') + text;
    }
};
} // namespace

void Interpreter::exec_print_using(PrintUsingStmt& s) {
    int file = output_channel(s.file_number);
    print_list(s.prefix, file, true);
    const auto format = string_value(eval(s.format_string));
    size_t item = 0;
    do {
        size_t before = item;
        for (size_t i = 0; i < format.size();) {
            char ch = format[i];
            size_t width = 0;
            if (ch == '!' || ch == '&') width = 1;
            if (ch == '\\') {
                auto end = format.find_first_not_of(' ', i+1);
                if (end != std::string::npos && format[end] == '\\') width = end-i+1;
            }
            NumericField numeric;
            if (!width && !numeric.scan(format, i)) {
                if (ch == '_' && i+1 < format.size()) ++i;
                emit(file, format.substr(i++, 1));
                continue;
            }

            // Emit literals before evaluation so POS and errors see the current column.
            if (s.expressions.empty()) fail(ErrorCode::MISSING_OPERAND);
            if (item == s.expressions.size()) break;
            auto value = eval(s.expressions[item++]);
            if (width) {
                auto text = string_value(value);
                if (ch != '&') text.resize(width, ' ');
                emit(file, text);
                i += width;
            } else {
                emit(file, numeric.format(value));
                i += numeric.width;
            }
            if (item == s.expressions.size() && s.invalid_separator && !s.suppress_newline)
                fail(ErrorCode::SYNTAX_ERROR);
        }
        if (item == before) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    } while (item < s.expressions.size());
    if (s.invalid_separator) fail(ErrorCode::SYNTAX_ERROR);
    if (!s.suppress_newline) emit(file, "\n");
}

} // namespace mbasic
