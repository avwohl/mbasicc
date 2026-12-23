#pragma once

#include <cstdint>

namespace mbasic {

// Each BASIC session has its own RND sequence.
class RandomSequence {
public:
    float next(double argument = 1);
    void randomize(int16_t seed);

private:
    uint32_t state_ = 0x804fc752;  // RNDCOP in f4.mac
    uint8_t multiplier_ = 0;
    uint8_t addend_ = 0;
    uint8_t count_ = 0;
};

float log_521(double argument);
float scale_single(double digits, int power);
double round_single_for_print(double magnitude);

} // namespace mbasic
