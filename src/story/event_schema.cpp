#include "tt/story/event_schema.hpp"
#include <map>
#include <stdexcept>
#include <string_view>

namespace tt {
namespace {
enum class FieldKind {Integer,Boolean,String,Array,Object,Condition};
using Fields=std::map<std::string,FieldKind>;
struct OperationSpec {EventExecutor executor;Fields required,optional;};

const OperationSpec& operation(std::string_view name){
    static const std::map<std::string,OperationSpec,std::less<>> definitions={
#include "event_contract.inc"
    };
    const auto found=definitions.find(name);
    if(found==definitions.end())throw std::runtime_error("Unknown event operation: "+std::string(name));
    return found->second;
}

bool matches(const Json& value,FieldKind kind){
    switch(kind){
    case FieldKind::Integer:return value.is_number_integer();
    case FieldKind::Boolean:return value.is_boolean();
    case FieldKind::String:return value.is_string();
    case FieldKind::Array:return value.is_array();
    case FieldKind::Object:return value.is_object();
    case FieldKind::Condition:return value.is_object()||value.is_boolean();
    }
    return false;
}
}

EventExecutor eventExecutor(std::string_view name){return operation(name).executor;}

std::string validateEventNodeShape(const Json& instruction){
    if(!instruction.is_object()||!instruction.contains("op")||!instruction.at("op").is_string())
        throw std::runtime_error("Invalid event operation");
    const auto name=instruction.at("op").get<std::string>();
    const auto& spec=operation(name);
    for(const auto& field:spec.required)
        if(!instruction.contains(field.first))throw std::runtime_error("Missing event field: "+name+"/"+field.first);
    for(const auto& field:instruction.items()){
        if(field.key()=="op")continue;
        const auto required=spec.required.find(field.key());
        const auto optional=spec.optional.find(field.key());
        if(required==spec.required.end()&&optional==spec.optional.end())
            throw std::runtime_error("Unknown event field: "+name+"/"+field.key());
        if(!matches(field.value(),required==spec.required.end()?optional->second:required->second))
            throw std::runtime_error("Invalid event field type: "+name+"/"+field.key());
    }
    return name;
}
}
