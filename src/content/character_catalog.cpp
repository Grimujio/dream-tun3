#include "tt/characters/catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
const std::array<const char*,6> statNames{"hp","mp","strength","defense","intelligence","speed"};
CharacterGrowthCurve decodeGrowth(const Json& raw){
    static const std::map<std::string,GrowthShape> shapes={
        {"erf",GrowthShape::Erf},{"exp",GrowthShape::Exponential},{"log",GrowthShape::Logarithm},
        {"square",GrowthShape::Square},{"arctan",GrowthShape::Arctangent},{"tanh",GrowthShape::HyperbolicTangent},
        {"root",GrowthShape::Root},{"inverse-square",GrowthShape::InverseSquare}};
    CharacterGrowthCurve result;
    const auto shape=shapes.find(raw.at("shape").get<std::string>());
    if(shape==shapes.end())throw std::runtime_error("Unknown character growth shape");
    result.shape=shape->second;
    result.middleLevel=raw.at("middle_level");
    result.tailStartLevel=raw.at("tail_start_level");
    result.tailWidth=raw.at("tail_width");
    const auto& stats=raw.at("stats");
    for(size_t i=0;i<result.stats.size();++i){
        const auto& row=stats.at(statNames[i]);
        CharacterStatGrowth& stat=result.stats[i];
        stat.atLevelOne=row.at("level_1");stat.atLevelFifteen=row.at("level_15");
        stat.initialSlope=row.at("initial_slope");stat.acceleration=row.at("slope_acceleration");
        stat.slopeAtFifteen=row.at("slope_at_15");
        stat.widthAfterFifteen=row.at("width_after_15");stat.widthAfterMiddle=row.at("width_after_middle");
        stat.growthAfterFifteen=row.at("growth_after_15");stat.growthAfterMiddle=row.at("growth_after_middle");
        stat.growthAfterTail=row.at("growth_after_tail");
    }
    if(!result.middleLevel||result.tailStartLevel<result.middleLevel||!json_checks::positive(stats.at("hp").at("level_1"),UINT64_MAX))
        throw std::runtime_error("Invalid character growth definition");
    return result;
}
CharacterDefinition decode(const Json& raw,const Json& entry){
    if(raw.at("schema")!=3)throw std::runtime_error("Unsupported character definition schema");
    CharacterDefinition result;
    result.id=entry.at("id");
    result.worldActorId=entry.at("world_actor_id");
    result.battleActorId=entry.at("battle_actor_id");
    result.presentation=entry.at("presentation");
    result.weaponTypes=raw.at("weapon_types").get<std::vector<std::string>>();
    auto& character=result.initial;
    const auto& initial=raw.at("initial");
    character.id=uint8_t(result.id);character.level=initial.at("level");
    character.equipment=initial.at("equipment_ids").get<decltype(character.equipment)>();
    character.tactics=initial.at("tactic_slots").get<decltype(character.tactics)>();
    result.growth=decodeGrowth(raw.at("growth"));
    if(raw.contains("derived_growth")) {
        const auto& refs = raw.at("derived_growth");
        CharacterGrowthReferences parsed;
        parsed.jiangWei = refs.at("jiangwei").get<std::string>();
        parsed.huangZhong = refs.at("huangzhong").get<std::string>();
        parsed.liuBei = refs.at("liubei").get<std::string>();
        parsed.zhaoYun = refs.at("zhaoyun").get<std::string>();
        result.growthReferences = std::move(parsed);
    }
    for(const auto& row:raw.at("special_progression"))
        result.specialProgression.push_back({row.at("level_upper_bound"),row.at("skill")});
    for(const auto& row:raw.at("special_notifications"))
        result.skillNotices.push_back({row.at("level"),row.at("special_name_index")});
    for(const auto& skill:raw.at("excluded_skills"))result.excludedSkills.push_back(skill);
    for(const auto& row:raw.at("traits")){
        const auto id=json_checks::positive(row.at("id"),UINT16_MAX);
        const auto level=json_checks::positive(row.at("min_level"),UINT64_MAX);
        result.traits.push_back({uint16_t(id),level});
    }
    return result;
}
}
// The character definitions are static content, so the catalog is decoded in
// the content layer while the character entities keep the catalog itself.
CharacterCatalog CharacterCatalog::fromContent(const Content& content){
    const auto resources=content.characterResources();
    const ResourceBundle bundle(content);
    std::vector<CharacterDefinition> definitions;
    std::map<std::string, unsigned> byDefinition;
    for(const auto& entry:resources->characters()){
        const auto& raw = bundle.json(entry.at("definition_file").get<std::string>());
        auto definition = decode(raw, entry);
        byDefinition.emplace(entry.at("definition_file").get<std::string>(), definition.id);
        definitions.push_back(std::move(definition));
    }
    for(auto& definition : definitions) {
        if(!definition.growthReferences) continue;
        const auto resolve = [&](const std::string& key) {
            const auto found = byDefinition.find(key);
            if(found == byDefinition.end()) throw std::runtime_error("Unknown derived growth character: " + key);
            const auto target =
                std::find_if(definitions.begin(), definitions.end(),
                             [&](const CharacterDefinition& value) { return value.id == found->second; });
            if(target == definitions.end()) throw std::runtime_error("Invalid derived growth character: " + key);
            return target->growth;
        };
        const auto& refs = *definition.growthReferences;
        definition.growth.weiYanV3 = std::make_shared<const WeiYanV3GrowthRefs>(WeiYanV3GrowthRefs{
            resolve(refs.jiangWei), resolve(refs.huangZhong), resolve(refs.liuBei), resolve(refs.zhaoYun) });
    }
    const auto& rawExperience=resources->experience();
    CharacterExperienceCurve experience;
    if(rawExperience.at("schema")!=1||rawExperience.at("requirements").size()!=experience.requirements.size())
        throw std::runtime_error("Unsupported character experience table");
    rawExperience.at("requirements").get_to(experience.requirements);
    experience.extensionAnchorLevel=rawExperience.at("extension_anchor_level");
    experience.extensionExponent=rawExperience.at("extension_exponent");
    return CharacterCatalog(std::move(definitions),std::move(experience));
}
CharacterCatalog::CharacterCatalog(std::vector<CharacterDefinition> source,CharacterExperienceCurve experience)
    :experienceCurve(std::move(experience)){
    for(auto& definition:source){
        const auto id=definition.id;
        worldActors.emplace(definition.worldActorId,id);
        battleActors.emplace(definition.battleActorId,id);
        definitions.emplace(id,std::move(definition));
    }
}

const CharacterDefinition& CharacterCatalog::at(unsigned id) const {
    const auto found=definitions.find(id);
    if(found==definitions.end())throw std::runtime_error("Unknown character identity: "+std::to_string(id));
    return found->second;
}
const CharacterDefinition& CharacterCatalog::byWorldActor(unsigned id) const {
    const auto found=worldActors.find(id);
    if(found==worldActors.end())throw std::runtime_error("Unknown world character actor: "+std::to_string(id));
    return at(found->second);
}
const CharacterDefinition& CharacterCatalog::byBattleActor(unsigned id) const {
    const auto found=battleActors.find(id);
    if(found==battleActors.end())throw std::runtime_error("Unknown battle character actor: "+std::to_string(id));
    return at(found->second);
}
unsigned CharacterCatalog::battleActorForWorld(unsigned id) const {
    return id?byWorldActor(id).battleActorId:0;
}
}
