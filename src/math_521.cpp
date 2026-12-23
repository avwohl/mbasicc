#include "mbasic/math_521.hpp"
#include "mbasic/error.hpp"
#include <cmath>

namespace mbasic {
namespace {

// The tables in f4.mac use Microsoft Binary Format (MBF). The top byte
// holds the exponent. Bit 23 holds the sign in place of the leading one.
double unpack(uint32_t word) {
    int exponent = word >> 24;
    if (!exponent) return 0;
    double magnitude = std::ldexp((word & 0x7fffff) | 0x800000, exponent - 152);
    return word & 0x800000 ? -magnitude : magnitude;
}

// The ROUND routine uses the first bit after the 24-bit significand.
double round_significand(double value) {
    int exponent;
    double fraction = std::frexp(value, &exponent);
    return std::ldexp(std::round(std::ldexp(fraction, 24)), exponent - 24);
}

double single(double value) {
    if (!std::isfinite(value)) fail(ErrorCode::OVERFLOW_ERROR);
    double rounded = round_significand(value);
    // MBF singles have exponents from -128 to 126.
    if (std::abs(rounded) >= 0x1p127) fail(ErrorCode::OVERFLOW_ERROR);
    return std::abs(rounded) < 0x1p-128 ? 0 : rounded;
}

uint32_t pack(double value) {
    value = single(value);
    if (value == 0) return 0;
    int exponent;
    double fraction = std::frexp(std::abs(value), &exponent);
    auto significand = static_cast<uint32_t>(std::ldexp(fraction, 24));
    return (static_cast<uint32_t>(exponent + 128) << 24) |
           (value < 0 ? 0x800000 : 0) | (significand & 0x7fffff);
}

} // namespace

float scale_single(double digits, int power) {
    // FIN reads the digits as an integer and then applies the decimal exponent.
    double value = single(digits);
    while (power < 0 && value != 0) {
        value = single(value / 10);
        ++power;
    }
    while (power > 0 && value != 0) {
        value = single(value * 10);
        --power;
    }
    return static_cast<float>(value);
}

double round_single_for_print(double magnitude) {
    if (magnitude <= 0 || !std::isfinite(magnitude)) return magnitude;
    // FOUTNV rounds at each step. Keep the host exponent range for IEEE subnormals.
    int power = 0;
    while (magnitude >= 999999.5) {
        magnitude = round_significand(magnitude / 10);
        ++power;
    }
    while (magnitude < 99999.9453125) {
        magnitude = round_significand(magnitude * 10);
        --power;
    }
    return std::round(magnitude) * std::pow(10.0, power);
}

float RandomSequence::next(double argument) {
    // RNDTAB and RNDTB2 from the 5.21 math package.
    static constexpr uint32_t multipliers[] = {
        0x99ca4a35, 0x98761c39, 0x98b39522, 0x9847dd0a,
        0x9999d153, 0x989f1a0a, 0x98cdbc65, 0x983e77d6
    };
    static constexpr uint32_t addends[] = {0x6846b168, 0x6992e999, 0x6875d110};

    argument = single(argument);
    if (argument == 0) return static_cast<float>(unpack(state_));
    uint32_t word;
    if (argument < 0) {
        word = pack(argument);
        // SIGN leaves FF in the accumulator. RNDSTR copies it to all three counters.
        multiplier_ = addend_ = count_ = 0xff;
    } else {
        multiplier_ = (multiplier_ + 1) & 7;
        addend_ = addend_ < 3 ? addend_ + 1 : 1;
        double product = single(unpack(state_) * unpack(multipliers[multiplier_]));
        word = pack(product + unpack(addends[addend_-1]));
    }

    // RND1 exchanges the outer bytes and uses the old exponent as a guard byte.
    uint8_t high = (word & 0xff) ^ 0x4f;
    uint8_t middle = (word >> 8) & 0xff;
    uint8_t low = (word >> 16) & 0xff;
    if (++count_ == 171) {
        count_ = 0;
        ++high;
        --middle;
        ++low;
    }
    uint32_t bits = (uint32_t(high) << 24) | (uint32_t(middle) << 16) |
                    (uint32_t(low) << 8) | (word >> 24);
    state_ = pack(std::ldexp(static_cast<double>(bits), -32));
    return static_cast<float>(unpack(state_));
}

void RandomSequence::randomize(int16_t seed) {
    // STRNDS in bintrp.mac changes the middle two bytes and consumes one value.
    state_ = (state_ & 0xff0000ff) | (uint32_t(static_cast<uint16_t>(seed)) << 8);
    next();
}

float log_521(double argument) {
    // LOG2 in f4.mac uses Hart 2524 on the fraction from x = fraction * 2^exponent.
    // Each multiply and add rounds separately, including the steps inside POLY.
    static constexpr uint32_t logp[] = {0x8319f79a, 0x83436324, 0x848dcd75, 0x82837fa9};
    static constexpr uint32_t logq[] = {0x81000000, 0x834db0e2, 0x8311720a, 0x7f3504f4};
    double x = single(argument);
    if (x <= 0) fail(ErrorCode::ILLEGAL_FUNCTION_CALL);
    int exponent;
    double fraction = std::frexp(x, &exponent);
    auto polynomial = [fraction](const uint32_t (&coefficients)[4]) {
        double value = unpack(coefficients[0]);
        for (int i = 1; i < 4; ++i)
            value = single(single(value * fraction) + unpack(coefficients[i]));
        return value;
    };
    double ratio = single(polynomial(logp) / polynomial(logq));
    double log2 = single(exponent + ratio);
    return static_cast<float>(single(log2 * unpack(0x80317218)));
}

} // namespace mbasic
