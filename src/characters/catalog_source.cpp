#include "tt/original_character_catalog.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"

namespace tt {
namespace {
using json_checks::bounded;
OriginalCharacterDefinition decode(const Json& raw,const Json& entry){
    OriginalCharacterDefinition result;
    result.id=unsigned(bounded(entry.at("id"),255));
    if(raw.at("schema")!=2||raw.at("actor_id")!=result.id)throw std::runtime_error("Character rule/registry identity mismatch");
    result.worldActorId=unsigned(bounded(entry.at("world_actor_id"),127));result.battleActorId=unsigned(bounded(entry.at("battle_actor_id"),127));
    result.battleRuleId=unsigned(bounded(entry.at("battle_rule_id"),255));result.presentation=entry.at("presentation");
    result.minimumJoinLevel=unsigned(bounded(entry.at("recruitment").at("minimum_level"),99));result.followActiveLevel=entry.at("recruitment").at("follow_active_level").get<bool>();
    result.equipmentProfile=unsigned(bounded(entry.at("inventory").at("equipment_profile"),255));
    result.tacticCompatibilityMask=uint32_t(bounded(entry.at("inventory").at("tactic_compatibility_mask"),0xffffffff));
    result.rules=raw;result.specialProgression=entry.at("special_progression");
    if(!entry.at("excluded_skills").is_array())throw std::runtime_error("Invalid excluded skill list");
    for(const auto& skill:entry.at("excluded_skills"))result.excludedSkills.push_back(unsigned(bounded(skill,255)));
    return result;
}
}
OriginalCharacterCatalog OriginalCharacterCatalog::fromContent(const Content& content,const Json& combat){
    const OriginalCharacterResources resources(content);
    const ResourceBundle bundle(content);
    std::vector<OriginalCharacterDefinition> definitions;
    for(const auto& entry:resources.characters()){
        const auto raw=bundle.json(entry.at("definition_file").get<std::string>());
        definitions.push_back(decode(raw,entry));
    }
    OriginalCharacterCatalog result(std::move(definitions));const auto& skills=combat.at("skills");
    if(!skills.is_array()||skills.empty())throw std::runtime_error("Missing combat skill definitions");
    const auto maximum=skills.size()-1;
    for(const auto& entry:result.entries()){
        for(const auto& skill:entry.second.rules.at("initial").at("tactic_slots"))bounded(skill,maximum);
        for(const auto& row:entry.second.specialProgression)bounded(row.at("skill"),maximum);
        for(auto skill:entry.second.excludedSkills)if(skill>maximum)throw std::runtime_error("Excluded skill has no definition");
    }
    return result;
}
}
