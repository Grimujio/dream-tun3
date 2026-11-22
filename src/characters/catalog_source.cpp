#include "tt/original_character_catalog.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/core/resource_bundle.hpp"

namespace tt {
namespace {
CharacterGrowthCurve decodeGrowth(const Json& raw){
    static const std::map<std::string,GrowthShape> shapes={
        {"erf",GrowthShape::Erf},{"exp",GrowthShape::Exponential},{"log",GrowthShape::Logarithm},
        {"square",GrowthShape::Square},{"arctan",GrowthShape::Arctangent},{"tanh",GrowthShape::HyperbolicTangent},
        {"root",GrowthShape::Root},{"inverse-square",GrowthShape::InverseSquare}};
    CharacterGrowthCurve result;
    result.shape=shapes.at(raw.at("shape").get<std::string>());
    result.middleLevel=raw.at("middle_level");
    result.tailWidth=raw.at("tail_width");
    const auto& one=raw.at("base_level_1");
    const auto& fifteen=raw.at("level_15");
    const auto& parameters=raw.at("parameters_by_stat");
    if(one.size()!=result.stats.size()||fifteen.size()!=result.stats.size()||parameters.size()!=result.stats.size())
        throw std::runtime_error("Unsupported character growth dimensions");
    for(size_t i=0;i<result.stats.size();++i){
        const auto& row=parameters.at(i);
        result.stats[i]={one.at(i),fifteen.at(i),row.at("initialSlope"),row.at("slopeAcceleration_1to15"),
            row.at("slopeAt15"),row.at("T2"),row.at("T3"),row.at("k2"),row.at("k3"),row.at("tail")};
    }
    return result;
}
OriginalCharacterDefinition decode(const Json& raw,const Json& entry){
    if(raw.at("schema")!=3)throw std::runtime_error("Unsupported character definition schema");
    OriginalCharacterDefinition result;
    result.id=entry.at("id");
    result.worldActorId=entry.at("world_actor_id");
    result.battleActorId=entry.at("battle_actor_id");
    result.presentation=entry.at("presentation");
    result.equipmentProfile=entry.at("inventory").at("equipment_profile");
    result.tacticCompatibilityMask=entry.at("inventory").at("tactic_compatibility_mask");
    auto& character=result.initial;
    const auto& initial=raw.at("initial");
    character.id=uint8_t(result.id);character.level=initial.at("level");
    character.equipment=initial.at("equipment_ids").get<decltype(character.equipment)>();
    character.tactics=initial.at("tactic_slots").get<decltype(character.tactics)>();
    result.growth=decodeGrowth(raw.at("growth"));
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
    const auto& rawExperience=resources->experience();
    CharacterExperienceCurve experience;
    if(rawExperience.at("schema")!=1||rawExperience.at("requirements").size()!=experience.requirements.size())
        throw std::runtime_error("Unsupported character experience table");
    rawExperience.at("requirements").get_to(experience.requirements);
    experience.extensionAnchorLevel=rawExperience.at("extension_anchor_level");
    experience.extensionExponent=rawExperience.at("extension_exponent");
    return OriginalCharacterCatalog(std::move(definitions),std::move(experience));
}
}
