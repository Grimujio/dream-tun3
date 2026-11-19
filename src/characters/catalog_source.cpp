#include "tt/original_character_catalog.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/core/resource_bundle.hpp"

namespace tt {
namespace {
OriginalCharacterDefinition decode(const Json& raw,const Json& entry){
    OriginalCharacterDefinition result;
    result.id=entry.at("id");
    result.worldActorId=entry.at("world_actor_id");
    result.battleActorId=entry.at("battle_actor_id");
    result.presentation=entry.at("presentation");
    result.minimumJoinLevel=entry.at("recruitment").at("minimum_level");
    result.followActiveLevel=entry.at("recruitment").at("follow_active_level").get<bool>();
    result.equipmentProfile=entry.at("inventory").at("equipment_profile");
    result.tacticCompatibilityMask=entry.at("inventory").at("tactic_compatibility_mask");
    result.rules=raw;result.specialProgression=entry.at("special_progression");
    for(const auto& skill:entry.at("excluded_skills"))result.excludedSkills.push_back(skill);
    return result;
}
}
OriginalCharacterCatalog OriginalCharacterCatalog::fromContent(const Content& content){
    const auto resources=content.characterResources();
    const ResourceBundle bundle(content);
    std::vector<OriginalCharacterDefinition> definitions;
    for(const auto& entry:resources->characters()){
        const auto raw=bundle.json(entry.at("definition_file").get<std::string>());
        definitions.push_back(decode(raw,entry));
    }
    return OriginalCharacterCatalog(std::move(definitions));
}
}
