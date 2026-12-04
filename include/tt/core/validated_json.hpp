#pragma once
#include "tt/core/content.hpp"
#include <set>
#include <stdexcept>

namespace tt::json_checks {
class InvalidValue : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline uint64_t bounded(const Json& value,uint64_t maximum){
    if(!value.is_number_integer() || (!value.is_number_unsigned() && value.get<int64_t>()<0)
       || value.get<uint64_t>()>maximum)throw InvalidValue("JSON number outside supported range");
    return value.get<uint64_t>();
}
inline uint64_t positive(const Json& value,uint64_t maximum){
    const auto result=bounded(value,maximum);
    if(!result)throw InvalidValue("JSON number must be positive");
    return result;
}
inline void fields(const Json& object,const std::set<std::string>& expected){
    if(!object.is_object() || object.size()!=expected.size())throw InvalidValue("JSON fields mismatch");
    for(const auto& entry:object.items())
        if(!expected.count(entry.key()))throw InvalidValue("Unknown JSON field: "+entry.key());
}
// Save payloads are additive: only the required facts must exist, unknown keys are ignored.
inline void requiredFields(const Json& object, const std::set<std::string>& required) {
    if(!object.is_object()) throw InvalidValue("JSON fields mismatch");
    for(const auto& name : required)
        if(!object.contains(name)) throw InvalidValue("Missing JSON field: " + name);
}
}
