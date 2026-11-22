#pragma once
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace tt {
inline uint64_t checkedAdd(uint64_t value,uint64_t amount){
    if(amount>std::numeric_limits<uint64_t>::max()-value)throw std::overflow_error("Unsigned sum exceeds 64 bits");
    return value+amount;
}
inline uint64_t checkedMultiply(uint64_t value,uint64_t factor){
    if(factor&&value>std::numeric_limits<uint64_t>::max()/factor)throw std::overflow_error("Unsigned product exceeds 64 bits");
    return value*factor;
}
}
