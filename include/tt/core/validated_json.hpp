#pragma once
#include "tt/core/content.hpp"
#include <set>
#include <stdexcept>

namespace tt::json_checks {
inline uint64_t bounded(const Json& value,uint64_t maximum){
    if(!value.is_number_integer() || (!value.is_number_unsigned() && value.get<int64_t>()<0)
       || value.get<uint64_t>()>maximum)throw std::runtime_error("JSON number outside supported range");
    return value.get<uint64_t>();
}
inline void fields(const Json& object,const std::set<std::string>& expected){
    if(!object.is_object() || object.size()!=expected.size())throw std::runtime_error("JSON fields mismatch");
    for(const auto& entry:object.items())
        if(!expected.count(entry.key()))throw std::runtime_error("Unknown JSON field: "+entry.key());
}
}
