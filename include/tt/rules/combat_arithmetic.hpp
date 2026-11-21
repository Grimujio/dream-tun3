#pragma once
#include <cstdint>
#include <limits>

namespace tt::combat_arithmetic {
inline constexpr unsigned valueCycle=unsigned(std::numeric_limits<uint16_t>::max())+1;
inline constexpr unsigned signedLimit=std::numeric_limits<int16_t>::max();

// Potency and legacy resource sums cycle in the unsigned 16-bit value range.
constexpr unsigned cyclicValue(int64_t value){
    const auto remainder=value%valueCycle;
    return unsigned(remainder<0?remainder+valueCycle:remainder);
}
constexpr unsigned percent(unsigned base,unsigned rate){
    return unsigned(uint64_t(base)*rate/100);
}
constexpr unsigned boosted(unsigned base,unsigned rate){
    return cyclicValue(int64_t(base)+percent(base,rate));
}
constexpr unsigned reduced(unsigned base,unsigned rate){
    return base-percent(base,rate);
}
}
