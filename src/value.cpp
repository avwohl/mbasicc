#include "mbasic/value.hpp"
#include "mbasic/math_521.hpp"
#include <algorithm>
#include <iomanip>
#include <cstdlib>
#include <sstream>

namespace mbasic {

// The lexer, VAL, READ and INPUT use the same numeric conversions.
Value scan_number(std::string_view text, size_t& used, VarType target) {
    size_t i = 0;
    auto ch = [&] { return i < text.size() ? text[i] : '\0'; };
    auto digit = [&] { return ch() >= '0' && ch() <= '9'; };
    if (ch() == '&') {
        ++i;
        bool hex = ch() == 'H' || ch() == 'h';
        if (hex || ch() == 'O' || ch() == 'o') ++i;
        size_t start = i;
        int n = 0;
        while (true) {
            int d;
            if (digit()) d = ch() - '0';
            else if (ch() >= 'A' && ch() <= 'F') d = ch() - 'A' + 10;
            else if (ch() >= 'a' && ch() <= 'f') d = ch() - 'a' + 10;
            else break;
            if (!hex && d >= 8) break;
            n = n * (hex ? 16 : 8) + d;
            if (n > 65535 || (hex && i-start >= 4)) fail(ErrorCode::OVERFLOW_ERROR);
            ++i;
        }
        used = i;
        return static_cast<int16_t>(n > 32767 ? n - 65536 : n);
    }

    std::string number;
    auto digits = [&] {
        while (digit()) {
            number += text[i++];
            size_t end = i;
            while (ch() == ' ' || ch() == '\t') ++i;
            if (!digit()) i = end;
        }
    };
    digits();
    size_t whole = number.size();
    bool point = ch() == '.';
    if (point) {
        number += text[i++];
        size_t after_point = i;
        while (ch() == ' ' || ch() == '\t') ++i;
        if (!digit()) i = after_point;
        digits();
    }
    if (number.empty()) {
        used = 0;
        return int16_t{0};
    }
    size_t significant = 0;
    for (char c : number)
        if (c != '.' && (significant || c != '0')) ++significant;
    // VAL and double-precision input use FINDBL. A suffix can still change the type.
    bool wide = target == VarType::DOUBLE || significant > 7;
    size_t mantissa = number.size();
    char type = 0;
    if (ch() == 'E' || ch() == 'e' || ch() == 'D' || ch() == 'd') {
        size_t mark = i++;
        if (ch() == '+' || ch() == '-') ++i;
        if (digit()) {
            type = text[mark] == 'd' || text[mark] == 'D' || wide ? '#' : '!';
            number += 'e';
            number += text.substr(mark+1, i-mark-1);
            digits();
        } else i = mark;
    } else if (ch() == '!' || ch() == '%' || ch() == '#') {
        type = text[i++];
    }
    used = i;
    if (!type && wide) type = '#';
    if (type != '#' && significant <= 7 && (point || number.size() > mantissa)) {
        int power = 0;
        if (number.size() > mantissa) {
            long exponent = std::strtol(number.c_str() + mantissa + 1, nullptr, 10);
            power = static_cast<int>(std::clamp(exponent, -127L, 127L));
            number.resize(mantissa);
        }
        if (point) {
            number.erase(whole, 1);
            power -= static_cast<int>(std::min<size_t>(number.size() - whole, 255));
        }
        float n = scale_single(std::strtod(number.c_str(), nullptr), power);
        if (type == '%') return to_integer(n);
        return n;
    }
    double n = std::strtod(number.c_str(), nullptr);
    if (type) return coerce_to(n, type_from_suffix(type));
    if (!point && n <= 32767) return static_cast<int16_t>(n);
    return coerce_to(n, VarType::SINGLE);
}

Value input_number(std::string_view text, VarType target, bool prefix) {
    std::string compact;
    for (char c : text) if (c != ' ' && c != '\t') compact += c;
    text = compact;
    bool negative = !text.empty() && text.front() == '-';
    if (negative || (!text.empty() && text.front() == '+')) text.remove_prefix(1);
    size_t used;
    Value value = scan_number(text, used, target);
    if (!prefix && (used != text.size() || (!used && !compact.empty()))) fail(ErrorCode::SYNTAX_ERROR);
    if (!negative) return value;
    if (to_number(value) == -32768) return 32768.0f;
    return coerce_to(-to_number(value), get_type(value));
}

std::string number_text(const Value& v) {
    if (auto i = std::get_if<int16_t>(&v)) return std::to_string(*i);
    const double n = to_number(v);
    if (n == 0) return "0";
    const bool wide = get_type(v) == VarType::DOUBLE;
    const int digits = wide ? 16 : 6;
    std::ostringstream out;
    double magnitude = std::abs(n);
    if (!wide) magnitude = round_single_for_print(magnitude);
    out << std::scientific << std::setprecision(digits - 1) << magnitude;
    auto text = out.str();
    auto e = text.find('e');
    if (e == std::string::npos) fail(ErrorCode::OVERFLOW_ERROR);
    int exponent = std::stoi(text.substr(e + 1));
    auto suffix = text.substr(e + 1);
    text.resize(e);
    text.erase(1, 1);
    text.erase(text.find_last_not_of('0') + 1);
    if (exponent >= digits || static_cast<int>(text.size()) - 1 - exponent > digits + 1) {
        if (text.size() > 1) text.insert(1, ".");
        text += wide ? 'D' : 'E';
        text += suffix;
    } else if (exponent < 0) {
        text = "." + std::string(-exponent - 1, '0') + text;
    } else if (static_cast<int>(text.size()) <= exponent + 1) {
        text.resize(exponent + 1, '0');
    } else {
        text.insert(exponent + 1, ".");
    }
    return n < 0 ? "-" + text : text;
}

} // namespace mbasic
