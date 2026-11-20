#include "tt/story/event_schema.hpp"
#include "tt/core/validated_json.hpp"
#include <initializer_list>
#include <map>

namespace tt {
namespace {
struct OperationFields {std::set<std::string> required,optional;};
const std::map<std::string,OperationFields>& operationFields(){
    static const auto definitions=[](){
        std::map<std::string,OperationFields> result;
        const auto add=[&](std::initializer_list<const char*> operations,
                           std::set<std::string> required={},std::set<std::string> optional={}){
            for(const auto* operation:operations)result.emplace(operation,OperationFields{required,optional});
        };
        add({"end","jump","commit_scene","fade_in","fade_out","fade_white","fade_from_white",
             "flash","await_camera","restore_health","release_cast","remember_formation","restore_formation","falling_effect","credits","ending_card","toggle_palette_pulse","toggle_screen_overlay"});
        add({"select"},{"targets"});
        add({"condition"},{"when","yes","no"});
        add({"set_variable","increment_variable"},{"key","value"});
        add({"grant_item"},{"value","success","failure"});
        add({"reward"},{"reward","from_backup"});
        add({"treasure","select_party_tactic"},{"reward"});
        add({"shop"},{"shop"});
        add({"wait","music","sound","full_screen_message"},{"value"});
        add({"field_wave"},{"mode"});
        add({"dialogue"},{"profile"});
        add({"message"},{"dialogue"},{"choice"});
        add({"battle"},{"value"},{"outcomes"});
        add({"recruit_character"},{"value","inherit_leader"});
        add({"prepare_scene"},{"map","visual"});
        add({"palette_pulse","screen_overlay"},{"enabled"});
        add({"scene_sequence"},{"enabled","phase"});
        add({"scene_object"},{"object","visible"});
        add({"toggle_scene_object"},{"object"});
        add({"scene_overlay"},{"kind"});
        add({"set_formation"},{"members"});
        add({"assemble_formation"},{"members","retain"});
        add({"fade_settings"},{"mask","rate"});
        add({"pan_camera"},{"x","y","speed","asynchronous","policy"});
        add({"walk_leader"},{"x","y","speed"},{"followers"});
        add({"cast_actors"},{"operations"});
        add({"move_actors"},{"space","speed","targets"},{"animation"});
        add({"actor_reaction"},{"effect","targets"});
        add({"actor_state","release_actors"},{"targets"});
        return result;
    }();
    return definitions;
}
}

std::string validateEventNodeShape(const Json& instruction){
    if(!instruction.is_object()||!instruction.contains("op")||!instruction.at("op").is_string())
        throw std::runtime_error("Invalid shared event instruction");
    const auto operation=instruction.at("op").get<std::string>();
    const auto definition=operationFields().find(operation);
    if(definition==operationFields().end())throw std::runtime_error("Invalid campaign operation: "+operation);
    auto expected=definition->second.required;expected.insert("op");
    if(operation!="end"&&operation!="select")expected.insert("next");
    for(const auto& optional:definition->second.optional)if(instruction.contains(optional))expected.insert(optional);
    for(const auto& field:instruction.items())if(!expected.count(field.key()))
        throw std::runtime_error("Unknown shared event field: "+operation+"/"+field.key());
    json_checks::fields(instruction,expected);
    return operation;
}

void validateEventTargetShape(const Json& target,const std::string& operation){
    std::set<std::string> expected={"actor"};
    if(operation=="move_actors")expected.insert("position");
    else if(operation=="actor_state"){
        if(target.contains("position"))expected.insert("position");
        if(target.contains("pose"))expected.insert("pose");
    }else if(operation!="actor_reaction"&&operation!="release_actors")throw std::runtime_error("Unknown named actor operation");
    if(operation!="release_actors"){
        if(target.contains("lifetime")!=target.contains("reference"))throw std::runtime_error("Incomplete existing actor reference");
        if(target.contains("lifetime")){expected.insert("lifetime");expected.insert("reference");}
    }
    json_checks::fields(target,expected);
}
}
