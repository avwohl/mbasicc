#pragma once

#include "error.hpp"
#include <variant>
#include <string>
#include <string_view>
#include <cstdint>
#include <cmath>
#include <limits>

namespace mbasic {

// MBASIC variable types
enum class VarType {
    INTEGER,    // 16-bit signed integer (% suffix)
    SINGLE,     // Single-precision float (! suffix, default)
    DOUBLE,     // Double-precision float (# suffix)
    STRING      // String ($ suffix)
};

// Runtime value - can hold any MBASIC type
// Order matters: index 0=INTEGER, 1=SINGLE, 2=DOUBLE, 3=STRING
using Value = std::variant<int16_t, float, double, std::string>;

// Get the VarType of a value
inline VarType get_type(const Value& v) {
    switch (v.index()) {
        case 0: return VarType::INTEGER;
        case 1: return VarType::SINGLE;
        case 2: return VarType::DOUBLE;
        case 3: return VarType::STRING;
        default: return VarType::SINGLE;  // Should never happen
    }
}

// Check if value is numeric
inline bool is_numeric(const Value& v) {
    return v.index() < 3;  // INTEGER, SINGLE, or DOUBLE
}

// Check if value is string
inline bool is_string(const Value& v) {
    return v.index() == 3;
}

inline double to_number(const Value& value) {
    if (auto i = std::get_if<int16_t>(&value)) return *i;
    if (auto s = std::get_if<float>(&value)) return *s;
    if (auto d = std::get_if<double>(&value)) return *d;
    fail(ErrorCode::TYPE_MISMATCH);
}

inline const std::string& string_value(const Value& v) {
    if (!is_string(v)) fail(ErrorCode::TYPE_MISMATCH);
    return std::get<std::string>(v);
}

inline int checked_number(const Value& v, int low, int high, int error = ErrorCode::ILLEGAL_FUNCTION_CALL) {
    double n = std::round(to_number(v));
    if (!(n >= low && n <= high)) fail(error);
    return static_cast<int>(n);
}

inline int16_t to_integer(const Value& v) {
    return static_cast<int16_t>(checked_number(v, -32768, 32767, ErrorCode::OVERFLOW_ERROR));
}

inline int byte_value(const Value& v) {
    return checked_number(v, 0, 255);
}

Value scan_number(std::string_view text, size_t& used, VarType target = VarType::SINGLE);
Value input_number(std::string_view text, VarType target = VarType::SINGLE, bool prefix = false);
std::string number_text(const Value& v);

inline std::string to_string(const Value& v) {
    if (is_string(v)) return string_value(v);
    return (to_number(v) < 0 ? "" : " ") + number_text(v) + " ";
}

inline bool to_bool(const Value& v) {
    return to_number(v) != 0;
}

inline Value coerce_to(const Value& v, VarType target) {
    if (target == VarType::STRING) {
        if (!is_string(v)) fail(ErrorCode::TYPE_MISMATCH);
        if (string_value(v).size() > 255) fail(ErrorCode::STRING_TOO_LONG);
        return v;
    }
    if (target == VarType::INTEGER) return to_integer(v);
    double n = to_number(v);
    if (!std::isfinite(n)) fail(ErrorCode::OVERFLOW_ERROR);
    if (target == VarType::DOUBLE) return n;
    if (std::abs(n) > std::numeric_limits<float>::max()) fail(ErrorCode::OVERFLOW_ERROR);
    return static_cast<float>(n);
}

// Get type suffix character
inline char type_suffix(VarType t) {
    switch (t) {
        case VarType::INTEGER: return '%';
        case VarType::SINGLE: return '!';
        case VarType::DOUBLE: return '#';
        case VarType::STRING: return '$';
    }
    return '!';
}

// Get VarType from suffix character
inline VarType type_from_suffix(char suffix) {
    switch (suffix) {
        case '%': return VarType::INTEGER;
        case '!': return VarType::SINGLE;
        case '#': return VarType::DOUBLE;
        case '$': return VarType::STRING;
        default:  return VarType::SINGLE;  // Default type
    }
}

// Default value for a type
inline Value default_value(VarType t) {
    switch (t) {
        case VarType::INTEGER: return int16_t{0};
        case VarType::SINGLE: return float{0.0f};
        case VarType::DOUBLE: return double{0.0};
        case VarType::STRING: return std::string{};
    }
    return float{0.0f};
}

} // namespace mbasic
