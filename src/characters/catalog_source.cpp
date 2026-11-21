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
    auto& character=result.initial;
    const auto& initial=raw.at("initial");
    character.id=uint8_t(result.id);character.level=initial.at("level");
    character.intelligence=initial.at("intelligence");character.speed=initial.at("speed");
    character.hp=initial.at("hp");character.maxHp=initial.at("max_hp");
    character.mp=initial.at("mp");character.maxMp=initial.at("max_mp");
    character.strength=initial.at("strength");character.defense=initial.at("defense");
    character.xp=initial.at("xp");character.remainingXp=initial.at("remaining_xp_word");
    character.equipment=initial.at("equipment_ids").get<decltype(character.equipment)>();
    character.tactics=initial.at("tactic_slots").get<decltype(character.tactics)>();
    for(const auto& row:raw.at("growth_by_level")){
        const auto& gains=row.at("attribute_gains");
        result.growth.push_back({row.at("level"),row.at("xp_requirement_table_word"),gains.at("max_hp"),
            gains.at("max_mp"),gains.at("strength"),gains.at("defense"),gains.at("intelligence"),gains.at("speed")});
    }
    for(const auto& row:entry.at("special_progression"))
        result.specialProgression.push_back({row.at("level_upper_bound"),row.at("skill")});
    for(const auto& row:raw.at("special_notifications"))
        result.skillNotices.push_back({row.at("level"),row.at("special_name_index")});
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
