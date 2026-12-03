#pragma once
#include <cstdint>
#include <string_view>
#include <stdexcept>

namespace tt {
// The battle view and the battle renderer share these helpers.
inline int byteSigned(unsigned n){return int(int8_t(uint8_t(n)));}
inline const char* elementName(unsigned element){
    static const char* const names[]={"none","ice","earth","thunder","wind","fire"};
    if(element>=6)throw std::runtime_error("Elemental type out of range");
    return names[element];
}
inline unsigned elementIndex(std::string_view name){
    static const char* const names[]={"none","ice","earth","thunder","wind","fire"};
    for(unsigned i=0;i<6;++i)if(name==names[i])return i;
    return unsigned(-1);
}
}
