#include "tt/characters/catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/rules/combat_traits.hpp"
#include <algorithm>
#include <climits>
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
    result.middleLevel = json_checks::positive(raw.at("middle_level"), UINT64_MAX - 1);
    result.tailStartLevel = json_checks::positive(raw.at("tail_start_level"), UINT64_MAX);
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
    if(result.middleLevel <= 15 || result.tailStartLevel <= result.middleLevel ||
       !json_checks::positive(stats.at("hp").at("level_1"), UINT64_MAX))
        throw std::runtime_error("Invalid character growth definition");
    return result;
}
CharacterDefinition decode(const Json& raw,const Json& entry){
    if(raw.at("schema")!=3)throw std::runtime_error("Unsupported character definition schema");
    CharacterDefinition result;
    result.id = unsigned(json_checks::positive(entry.at("id"), UINT32_MAX));
    result.worldActorId = unsigned(json_checks::positive(entry.at("world_actor_id"), UINT32_MAX));
    result.battleActorId = unsigned(json_checks::positive(entry.at("battle_actor_id"), UINT32_MAX));
    result.presentation=entry.at("presentation");
    result.weaponTypes=raw.at("weapon_types").get<std::vector<std::string>>();
    auto& character=result.initial;
    const auto& initial=raw.at("initial");
    character.id = result.id;
    character.level = initial.at("level");
    const auto readIds = [](const Json& source, auto& ids, uint64_t maximum) {
        if(!source.is_array() || source.size() != ids.size())
            throw std::runtime_error("Invalid initial character identity list");
        for(size_t i = 0; i < ids.size(); ++i)
            ids[i] = static_cast<typename std::decay_t<decltype(ids)>::value_type>(
                json_checks::bounded(source.at(i), maximum));
    };
    readIds(initial.at("equipment_ids"), character.equipment, UINT16_MAX);
    readIds(initial.at("tactic_slots"), character.tactics, UINT32_MAX);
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
    const auto& progression = raw.at("special_progression");
    if(!progression.is_array() || progression.empty())
        throw std::runtime_error("Missing character special progression");
    uint64_t previous = 0;
    for(const auto& row : progression) {
        const auto upper = json_checks::positive(row.at("level_upper_bound"), UINT64_MAX);
        if(upper <= previous) throw std::runtime_error("Character special progression levels out of order");
        result.specialProgression.push_back({ upper, unsigned(json_checks::bounded(row.at("skill"), UINT_MAX)) });
        previous = upper;
    }
    const auto& notices = raw.at("special_notifications");
    if(!notices.is_array()) throw std::runtime_error("Invalid character special notices");
    previous = 0;
    for(const auto& row : notices) {
        const auto level = json_checks::positive(row.at("level"), UINT64_MAX);
        if(level <= previous) throw std::runtime_error("Character special notice levels out of order");
        result.skillNotices.push_back(
            { level, unsigned(json_checks::bounded(row.at("special_name_index"), UINT_MAX)) });
        previous = level;
    }
    for(const auto& skill : raw.at("excluded_skills"))
        result.excludedSkills.push_back(unsigned(json_checks::bounded(skill, UINT32_MAX)));
    const auto& traits = raw.at("traits");
    if(!traits.is_array() || traits.size() > characterTraitCapacity)
        throw std::runtime_error("Character trait capacity exceeded");
    for(const auto& row : traits) {
        const auto id = uint16_t(json_checks::positive(row.at("id"), UINT16_MAX));
        const auto level = json_checks::positive(row.at("min_level"), UINT64_MAX);
        if(std::any_of(result.traits.begin(), result.traits.end(), [id](const auto& trait) { return trait.id == id; }))
            throw std::runtime_error("Duplicate character trait binding");
        result.traits.push_back({ id, level });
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
        if(!worldActors.emplace(definition.worldActorId, id).second ||
           !battleActors.emplace(definition.battleActorId, id).second ||
           !definitions.emplace(id, std::move(definition)).second)
            throw std::runtime_error("Duplicate character identity or actor binding");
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
