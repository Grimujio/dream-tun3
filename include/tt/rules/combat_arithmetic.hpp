#pragma once
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>

namespace tt {
enum class CombatRuleSet {LegacyCompatible,ExtendedProgression};
}

namespace tt::combat_arithmetic {
inline constexpr unsigned valueCycle=unsigned(std::numeric_limits<uint16_t>::max())+1;
inline constexpr unsigned signedLimit=std::numeric_limits<int16_t>::max();

// Potency and legacy resource sums cycle in the unsigned 16-bit value range.
constexpr unsigned cyclicValue(int64_t value){
    const auto remainder=value%valueCycle;
    return unsigned(remainder<0?remainder+valueCycle:remainder);
}
inline uint64_t percent(uint64_t base,unsigned rate){
    return checkedAdd(checkedMultiply(base/100,rate),checkedMultiply(base%100,rate)/100);
}
// Exact floor(base * rate / 100 * numerator / denominator) for a bounded ratio.
inline uint64_t ratioPercent(uint64_t base,unsigned rate,uint64_t numerator,uint64_t denominator){
    if(!denominator||!numerator||!rate)return 0;
    if(numerator>=denominator)return percent(base,rate);
    uint64_t quotient=0,remainder=0;
    if(base<=std::numeric_limits<uint64_t>::max()/numerator){
        const auto product=base*numerator;
        quotient=product/denominator;
        remainder=product%denominator;
    }else{
        // Divide during multiplication so no intermediate exceeds 64 bits.
        const auto addRemainder=[&](uint64_t value){
            if(remainder>=denominator-value){remainder-=denominator-value;++quotient;}
            else remainder+=value;
        };
        for(auto bit=uint64_t(1)<<63;bit;bit>>=1){
            quotient*=2;
            addRemainder(remainder);
            if(base&bit)addRemainder(numerator);
        }
    }
    const auto scaled=percent(quotient,rate);
    const auto fraction=(quotient%100)*rate%100;
    // The callers use rates in 0..100. A fractional remainder can add at most one.
    const auto needed=100-fraction;
    if(needed>rate)return scaled;
    const auto threshold=denominator/rate*needed+((denominator%rate)*needed+rate-1)/rate;
    return scaled+(remainder>=threshold);
}
inline uint64_t boosted(uint64_t base,unsigned rate,CombatRuleSet mode){
    if(mode==CombatRuleSet::LegacyCompatible)return cyclicValue(int64_t(base%valueCycle)+int64_t(percent(base,rate)%valueCycle));
    return checkedAdd(base,percent(base,rate));
}
inline uint64_t reduced(uint64_t base,unsigned rate){
    return base-percent(base,rate);
}
// Signed damage and power scaling for trait effects; never wraps or underflows.
inline uint64_t scaled(uint64_t base,int rate){
    if(rate>=0)return checkedAdd(base,percent(base,unsigned(rate)));
    const auto magnitude=percent(base,unsigned(-rate));
    return base>magnitude?base-magnitude:0;
}
inline uint64_t adjusted(uint64_t base,int64_t delta,CombatRuleSet mode){
    if(mode==CombatRuleSet::LegacyCompatible)return cyclicValue(int64_t(base%valueCycle)+delta%valueCycle);
    if(delta>=0)return checkedAdd(base,static_cast<uint64_t>(delta));
    const auto magnitude=uint64_t(-(delta+1))+1;
    return base>magnitude?base-magnitude:0;
}
inline uint64_t restored(uint64_t current,uint64_t amount,uint64_t maximum){
    if(current>=maximum)return maximum;
    return current+std::min(maximum-current,amount);
}
}
