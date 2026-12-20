#include "tt/rules/combat_catalog.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/inventory/equipment_upgrade.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace tt {
namespace {
template<class Enum>
Enum namedValue(const Json& value,const std::map<std::string,Enum>& names){
    const auto name=value.get<std::string>();
    const auto found=names.find(name);
    if(found==names.end())throw std::runtime_error("Unknown compiled combat definition: "+name);
    return found->second;
}
SkillDefinition readSkill(const Json& row){
    static const std::map<std::string,SkillOperation> operations{
        {"inspect_enemy",SkillOperation::Inspect},
        {"heal_hp",SkillOperation::Heal},{"elemental_damage",SkillOperation::ElementalDamage},
        {"cure_status",SkillOperation::Cure},{"revive",SkillOperation::Revive},{"smoke_escape",SkillOperation::Escape},
        {"timed_modifier",SkillOperation::Modifier},{"drain_hp",SkillOperation::DrainHealth},
        {"drain_mp",SkillOperation::DrainMana},{"instant_ko",SkillOperation::Assassinate},{"status_sleep",SkillOperation::Sleep},
        {"status_blind",SkillOperation::Blind},{"status_poison",SkillOperation::Poison},
        {"status_confusion",SkillOperation::Confusion},{"status_silence",SkillOperation::Silence}
    };
    static const std::map<std::string,SkillModifier> modifiers{
        {"attack_boost",SkillModifier::AttackBoost},{"attack_weaken",SkillModifier::AttackWeaken},
        {"defense_boost",SkillModifier::DefenseBoost},{"defense_weaken",SkillModifier::DefenseWeaken},
        {"haste",SkillModifier::Haste},{"slow",SkillModifier::Slow}
    };
    static const std::map<std::string,unsigned> elementNames{
        {"none",0},{"ice",1},{"earth",2},{"thunder",3},{"wind",4},{"fire",5}};
    static const std::map<std::string,unsigned> statusNames{{"sleep",0},{"blind",1},{"poison",2},{"confusion",3},{"silence",4}};
    SkillDefinition skill;
    skill.id = unsigned(json_checks::positive(row.at("id"), UINT32_MAX));
    skill.mpCost = unsigned(json_checks::bounded(row.at("mp_cost"), UINT32_MAX));
    skill.visual = unsigned(json_checks::positive(row.value("presentation_skill", Json(skill.id)), UINT32_MAX));
    skill.operation=namedValue(row.at("operation"),operations);
    if(skill.operation == SkillOperation::Heal)
        skill.healingPower = unsigned(json_checks::bounded(row.at("power"), UINT32_MAX));
    if(skill.operation==SkillOperation::ElementalDamage){
        skill.offensivePower = unsigned(json_checks::bounded(row.at("power"), UINT32_MAX));
        skill.element = namedValue(row.at("element"), elementNames);
        if(row.contains("stat_scale_percent"))
            skill.statScalePercent = unsigned(json_checks::bounded(row.at("stat_scale_percent"), 1000));
        if(row.contains("mdef_pierce_percent"))
            skill.mdefPiercePercent = unsigned(json_checks::bounded(row.at("mdef_pierce_percent"), 100));
    }
    if(skill.operation==SkillOperation::Modifier)skill.modifier=namedValue(row.at("modifier"),modifiers);
    const bool ally=skill.operation==SkillOperation::Heal||skill.operation==SkillOperation::Revive||
        skill.operation==SkillOperation::Cure||skill.operation==SkillOperation::Escape||
        skill.modifier==SkillModifier::AttackBoost||skill.modifier==SkillModifier::DefenseBoost||skill.modifier==SkillModifier::Haste;
    const bool group=row.at("all_targets");
    if(group && (skill.operation == SkillOperation::DrainHealth || skill.operation == SkillOperation::DrainMana))
        throw std::runtime_error("skills.json/skills/" + std::to_string(skill.id) +
                                 "/all_targets: drain requires a single target");
    skill.targets={ally?TargetSide::Ally:TargetSide::Opponent,group?TargetShape::Group:TargetShape::Single,
        skill.operation==SkillOperation::Revive?TargetLife::Down:TargetLife::Living,
        ally||group?DepartedTarget::Reject:DepartedTarget::KeepSelected};
    if(row.contains("cured_status"))skill.curedStatus=namedValue(row.at("cured_status"),statusNames);
    skill.fullRevival=row.value("full_revival",false);
    skill.special = row.at("category").get_ref<const std::string&>() == "special";
    return skill;
}
EnemySpeedRoles readSpeedRoles(const Json& doc) {
    if(!doc.is_object()) throw std::runtime_error("Invalid enemy speed_roles table");
    const auto positiveDouble = [](const Json& value, const char* name) {
        if(!value.is_number()) throw std::runtime_error(std::string("Invalid speed_roles field: ") + name);
        const double parsed = value.get<double>();
        if(!std::isfinite(parsed) || parsed <= 0.0)
            throw std::runtime_error(std::string("Non-positive speed_roles field: ") + name);
        return parsed;
    };
    EnemySpeedRoles out;
    out.minMultiplier = positiveDouble(doc.at("min_multiplier"), "min_multiplier");
    out.maxMultiplier = positiveDouble(doc.at("max_multiplier"), "max_multiplier");
    if(out.minMultiplier > out.maxMultiplier) throw std::runtime_error("speed_roles multiplier bounds must be ordered");
    const auto& roles = doc.at("roles");
    out.mobMultiplier = positiveDouble(roles.at("mob"), "roles.mob");
    out.eliteMultiplier = positiveDouble(roles.at("elite"), "roles.elite");
    out.bossMultiplier = positiveDouble(roles.at("boss"), "roles.boss");
    const auto& playthroughs = doc.at("playthrough_multipliers");
    for(unsigned cycle = 2; cycle <= 5; ++cycle)
        out.playthroughMultipliers[cycle - 2] =
            positiveDouble(playthroughs.at(std::to_string(cycle)), "playthrough_multipliers");
    return out;
}
EnemyDefinition readEnemy(const Json& row){
    static const std::map<std::string,unsigned> elements{
        {"none",0},{"ice",1},{"earth",2},{"thunder",3},{"wind",4},{"fire",5}
    };
    static const std::map<std::string, rules::EnemyRole> roles{
        { "mob", rules::EnemyRole::Mob },
        { "elite", rules::EnemyRole::Elite },
        { "boss", rules::EnemyRole::Boss },
        { "story_special", rules::EnemyRole::StorySpecial },
    };
    static const std::map<std::string, rules::MagicDefenseTier> mdefTiers{
        { "C", rules::MagicDefenseTier::C },
        { "B", rules::MagicDefenseTier::B },
        { "A", rules::MagicDefenseTier::A },
        { "S", rules::MagicDefenseTier::S },
    };
    const auto& ai=row.at("ai");
    EnemyAiWeights weights{ai.at("attack"),ai.at("wait"),ai.at("escape"),ai.at("cast")};
    EnemyDefinition definition;
    definition.id = unsigned(json_checks::positive(row.at("id"), UINT16_MAX));
    definition.effectBand = unsigned(json_checks::bounded(row.at("effect_band"), UINT16_MAX));
    if(row.contains("effect_immunities")) {
        static const std::map<std::string, bool EnemyEffectImmunities::*> immunities{
            { "drain_hp", &EnemyEffectImmunities::drainHealth },
            { "drain_mp", &EnemyEffectImmunities::drainMana },
            { "assassinate", &EnemyEffectImmunities::assassination },
            { "assassinate_item", &EnemyEffectImmunities::itemAssassination },
        };
        const auto& effects = row.at("effect_immunities");
        if(!effects.is_array()) throw std::runtime_error("Invalid enemy effect immunities");
        for(const auto& effect : effects) {
            bool& immune = definition.effectImmunities.*namedValue(effect, immunities);
            if(immune) throw std::runtime_error("Duplicate enemy effect immunity");
            immune = true;
        }
    }
    definition.maxMp = unsigned(json_checks::bounded(row.at("mp"), UINT32_MAX));
    definition.speedTier = unsigned(json_checks::bounded(row.at("speed_tier"), UINT32_MAX));
    definition.level = unsigned(json_checks::positive(row.at("level"), UINT32_MAX));
    const auto& targets = row.at("target_levels");
    if(!targets.is_array() || targets.size() != 4)
        throw std::runtime_error("Enemy target_levels must contain 4 playthrough levels");
    for(size_t i = 0; i < 4; ++i) {
        definition.targetLevels[i] = unsigned(json_checks::positive(targets[i], UINT32_MAX));
        if(i > 0 && definition.targetLevels[i] <= definition.targetLevels[i - 1])
            throw std::runtime_error("Enemy target_levels must strictly increase");
    }
    definition.role = namedValue(row.at("role"), roles);
    definition.mdefTier = namedValue(row.at("mdef_tier"), mdefTiers);
    if(row.contains("archetype")) {
        const auto& arch = row.at("archetype");
        if(!arch.is_object()) throw std::runtime_error("Invalid enemy archetype");
        const auto readWeight = [&](const char* key) {
            const auto value = json_checks::positive(arch.at(key), 2000);
            if(value < 500) throw std::runtime_error("Enemy archetype weight below 500");
            return uint16_t(value);
        };
        definition.archetype = { readWeight("hp"), readWeight("attack"), readWeight("defense"),
                                 readWeight("intelligence") };
    }
    if(row.contains("stat_overrides")) {
        const auto& ov = row.at("stat_overrides");
        if(!ov.is_object()) throw std::runtime_error("Invalid enemy stat_overrides");
        if(ov.contains("max_hp")) definition.statOverrides.maxHp = json_checks::positive(ov.at("max_hp"), UINT64_MAX);
        if(ov.contains("attack")) definition.statOverrides.attack = json_checks::positive(ov.at("attack"), UINT64_MAX);
        if(ov.contains("defense"))
            definition.statOverrides.defense = json_checks::positive(ov.at("defense"), UINT64_MAX);
        if(ov.contains("magic_defense"))
            definition.statOverrides.magicDefense = json_checks::bounded(ov.at("magic_defense"), UINT64_MAX);
        if(ov.contains("intelligence"))
            definition.statOverrides.intelligence = json_checks::bounded(ov.at("intelligence"), UINT64_MAX);
    }
    definition.element=namedValue(row.at("element"),elements);
    definition.hitRate=row.at("hit_rate");definition.criticalRate=row.at("critical_rate");
    definition.goldReward = json_checks::bounded(row.at("gold_reward"), UINT64_MAX);
    definition.xpReward = unsigned(json_checks::bounded(row.at("xp_reward"), UINT32_MAX));
    definition.hardHpPercent = unsigned(json_checks::positive(row.value("hard_hp_percent", 100u), 10000));
    if(row.contains("hard_hp_percent") && definition.role != rules::EnemyRole::Boss)
        throw std::runtime_error("Only boss enemies can declare hard_hp_percent");
    definition.ai = weights;
    const auto& enemySkills = row.at("skills");
    if(!enemySkills.is_array()) throw std::runtime_error("Invalid enemy skill list");
    for(const auto& skill : enemySkills)
        definition.skills.push_back(unsigned(json_checks::positive(skill, UINT32_MAX)));
    if(definition.ai.cast && definition.maxMp && definition.skills.empty())
        throw std::runtime_error("Enemy " + std::to_string(definition.id) +
                                 "/skills: a positive cast weight with positive MP requires at least one skill");
    const auto traits = row.value("traits", Json::array());
    if(!traits.is_array() || traits.size() > enemyTraitCapacity)
        throw std::runtime_error("Enemy trait capacity exceeded");
    for(const auto& entry : traits) {
        const auto id = uint16_t(json_checks::positive(entry, UINT16_MAX));
        if(std::find(definition.traits.begin(), definition.traits.end(), id) != definition.traits.end())
            throw std::runtime_error("Duplicate enemy trait binding");
        definition.traits.push_back(id);
    }
    for(const auto& entry:row.value("drops",Json::array())){
        EnemyDrop drop;
        drop.item=unsigned(json_checks::positive(entry.at("item"),65535));
        drop.quantity=unsigned(json_checks::positive(entry.at("quantity"),99));
        drop.chance=unsigned(json_checks::positive(entry.at("chance"),10000));
        definition.drops.push_back(drop);
    }
    if(row.contains("first_win")){
        EnemyReward reward;
        reward.item=unsigned(json_checks::positive(row.at("first_win").at("item"),65535));
        reward.quantity=unsigned(json_checks::positive(row.at("first_win").at("quantity"),99));
        definition.firstWin=reward;
    }
    return definition;
}
EquipmentBattleDefinition readEquipment(const Json& row){
    static const std::map<std::string,EquipmentPassive> passives{
        {"all",EquipmentPassive::All},{"critical",EquipmentPassive::Critical},{"physical",EquipmentPassive::Physical},
        {"spell",EquipmentPassive::Spell},{"elements",EquipmentPassive::Elements},{"reflect",EquipmentPassive::Reflect},
        {"ice",EquipmentPassive::Ice},{"earth",EquipmentPassive::Earth},{"thunder",EquipmentPassive::Thunder},
        {"wind",EquipmentPassive::Wind},{"fire",EquipmentPassive::Fire},{"ice_half",EquipmentPassive::IceHalf},
        {"earth_half",EquipmentPassive::EarthHalf},{"thunder_half",EquipmentPassive::ThunderHalf},
        {"wind_half",EquipmentPassive::WindHalf},{"fire_half",EquipmentPassive::FireHalf},
        {"immune_assassination",EquipmentPassive::ImmuneAssassination},{"immune_common5",EquipmentPassive::ImmuneCommon},
        {"immune_confusion",EquipmentPassive::ImmuneConfusion},{"immune_sleep",EquipmentPassive::ImmuneSleep},
        {"immune_sleep_confusion",EquipmentPassive::ImmuneSleepConfusion}
    };
    EquipmentBattleDefinition result;
    const auto signedModifier = [&](const char* key) {
        const auto& value = row.at(key);
        if(!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > INT32_MAX))
            throw std::runtime_error(std::string("Invalid equipment modifier: ") + key);
        const auto parsed = value.get<int64_t>();
        if(parsed < INT32_MIN || parsed > INT32_MAX)
            throw std::runtime_error(std::string("Invalid equipment modifier: ") + key);
        return int32_t(parsed);
    };
    result.attack = uint32_t(json_checks::bounded(row.at("attack"), UINT32_MAX));
    result.defense = uint32_t(json_checks::bounded(row.at("defense"), UINT32_MAX));
    result.magicDefense = uint32_t(json_checks::bounded(row.value("magic_defense", Json(0)), UINT32_MAX));
    result.maxHp = json_checks::bounded(row.value("max_hp", Json(0)), UINT64_MAX);
    result.intelligence = signedModifier("intelligence");
    result.speed = signedModifier("speed");
    result.hitRate=row.at("hit_rate");result.criticalRate=row.at("critical_rate");
    result.atbRatePercent = row.at("atb_rate_percent");
    if(row.contains("passive")){
        const auto& passive=row.at("passive");
        result.passive=namedValue(passive.at("id"),passives);result.rate=passive.at("percent");
    }
    return result;
}
std::optional<BattleItemDefinition> readBattleItem(const Json& row, const std::map<unsigned, SkillDefinition>& skills) {
    if(!row.contains("use"))return std::nullopt;
    const auto& use=row.at("use");
    const auto& kind=use.at("kind").get_ref<const std::string&>();
    BattleItemDefinition item;
    if(kind=="restore"){
        if(!use.value("battle",false))return std::nullopt;
        item.hp = uint32_t(json_checks::bounded(use.value("hp", Json(0)), UINT32_MAX));
        item.mp = uint32_t(json_checks::bounded(use.value("mp", Json(0)), UINT32_MAX));
        item.fullHp = use.value("full_hp", false);
        item.fullMp = use.value("full_mp", false);
        if((item.hp && item.fullHp) || (item.mp && item.fullMp))
            throw std::runtime_error("Fixed and full battle restoration are mutually exclusive");
        const bool healsHp = item.hp || item.fullHp, healsMp = item.mp || item.fullMp;
        if(!healsHp && !healsMp) return std::nullopt;
        if(healsHp && healsMp)
            item.operation = BattleItemOperation::HealBoth;
        else if(healsHp)
            item.operation = BattleItemOperation::HealHealth;
        else
            item.operation = BattleItemOperation::HealMana;
        item.targets.side=TargetSide::Ally;
        item.targets.shape=use.at("all_targets").get<bool>()?TargetShape::Group:TargetShape::Single;
        return item;
    }
    if(kind=="skill"||kind=="revive_full"){
        item.operation=kind=="revive_full"?BattleItemOperation::ReviveFull:BattleItemOperation::Skill;
        item.skill = unsigned(json_checks::positive(use.at("skill"), UINT32_MAX));
        if(!skills.count(item.skill)) throw std::runtime_error("Unknown battle item skill");
        item.targets=skills.at(item.skill).targets;
        return item;
    }
    return std::nullopt;
}
// +1..+10 tiers are derived from the authored row at load time; nothing is stored in items.json.
EquipmentBattleDefinition upgradedEquipment(const EquipmentBattleDefinition& base, UpgradeSlot slot, unsigned tier) {
    EquipmentBattleDefinition result = base;
    EquipmentUpgradeStats stats{ base.attack, base.defense, base.magicDefense, base.maxHp, base.intelligence };
    applyEquipmentTier(slot, tier, stats);
    result.attack = clampToUint32(stats.attack);
    result.defense = clampToUint32(stats.defense);
    result.magicDefense = clampToUint32(stats.magicDefense);
    result.maxHp = stats.maxHp;
    result.intelligence = stats.intelligence;
    return result;
}
}
CombatCatalog::CombatCatalog(const Content& content):characters(CharacterCatalog::fromContent(content)){
    const ResourceBundle resources(content);
    resourceIdentity=resources.identity();
    const auto& skillsDoc = resources.json("skills.json");
    if(skillsDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled skills schema");
    const auto& skillRows = skillsDoc.at("skills");
    if(!skillRows.is_array() || skillRows.empty()) throw std::runtime_error("Invalid compiled skills list");
    for(const auto& row : skillRows) {
        auto definition = readSkill(row);
        if(!skills.emplace(definition.id, std::move(definition)).second) throw std::runtime_error("Duplicate skill ID");
    }
    for(const auto& [id, definition] : skills) {
        if(id == definition.visual) continue;
        const auto visual = skills.find(definition.visual);
        if(visual == skills.end() || visual->second.operation != definition.operation)
            throw std::runtime_error("Invalid skill presentation reference");
    }
    const auto checkCharacterSkill = [this](unsigned skill) {
        if(skill && !hasSkill(skill)) throw std::runtime_error("Unknown character skill reference");
    };
    for(const auto& entry : characters.entries()) {
        const auto& character = entry.second;
        for(const auto skill : character.initial.tactics) checkCharacterSkill(skill);
        for(const auto& tier : character.specialProgression) checkCharacterSkill(tier.skill);
        for(const auto& notice : character.skillNotices) checkCharacterSkill(notice.name);
        for(const auto skill : character.excludedSkills) checkCharacterSkill(skill);
    }
    const auto& enemiesDoc = resources.json("enemies.json");
    if(enemiesDoc.at("schema") != 2) throw std::runtime_error("Invalid compiled enemies schema");
    speedRoles = readSpeedRoles(enemiesDoc.at("speed_roles"));
    const auto& enemyRows = enemiesDoc.at("enemies");
    if(!enemyRows.is_array() || enemyRows.empty()) throw std::runtime_error("Invalid compiled enemies list");
    enemies.reserve(enemyRows.size());
    for(const auto& row : enemyRows) {
        auto definition = readEnemy(row);
        for(const auto skill : definition.skills)
            if(!hasSkill(skill)) throw std::runtime_error("Unknown enemy skill");
        if(!enemyIndex.emplace(definition.id, enemies.size()).second) throw std::runtime_error("Duplicate enemy ID");
        enemies.push_back(std::move(definition));
    }
    for(auto& definition : enemies) {
        const auto stats = resolveEnemyStats(uint16_t(definition.id), definition.level, 1);
        definition.hp = stats.maxHp;
        definition.attack = stats.attack;
        definition.defense = stats.defense;
        definition.magicDefense = stats.magicDefense;
        definition.intelligence = stats.intelligence;
        definition.speed = stats.speed;
    }
    const auto& itemsDoc = resources.json("items.json");
    if(itemsDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled items schema");
    for(const auto& row:itemsDoc.at("items")){
        const unsigned id=row.at("id").get<unsigned>();
        const auto& type=row.at("type").get_ref<const std::string&>();
        if(type=="medicine"||type=="tool"){
            if(auto battleItem=readBattleItem(row,skills))items.emplace(id,*battleItem);
        }else{
            const auto base = equipment.emplace(id, readEquipment(row)).first->second;
            const auto slot = upgradeSlotForType(type);
            if(slot == UpgradeSlot::None) continue;
            if(id >= kEquipmentTierStride)
                throw std::runtime_error("Upgradeable equipment identity must stay below the tier stride");
            for(unsigned tier = 1; tier <= kMaxEquipmentTier; ++tier)
                if(!equipment.emplace(upgradedEquipmentId(id, tier), upgradedEquipment(base, slot, tier)).second)
                    throw std::runtime_error("Duplicate equipment tier identity");
        }
    }
    const auto& encountersDoc = resources.json("encounters.json");
    if(encountersDoc.at("schema") != 2) throw std::runtime_error("Invalid compiled encounters schema");
    const auto& encounterRows = encountersDoc.at("encounters");
    if(!encounterRows.is_array() || encounterRows.empty()) throw std::runtime_error("Invalid compiled encounters list");
    for(const auto& enc : encounterRows) {
        const auto kind = unsigned(json_checks::bounded(enc.at("id"), UINT16_MAX));
        const auto choiceCount = unsigned(json_checks::bounded(enc.at("choice_count"), UINT8_MAX));
        const bool enabled = enc.value("enabled", true);
        if(!encounters
                .emplace(kind, EncounterDefinition{ readMusicId(enc.at("music")), choiceCount,
                                                    enc.at("can_escape").get<bool>(),
                                                    enc.at("allow_defeat").get<bool>(), enabled })
                .second)
            throw std::runtime_error("Duplicate encounter ID");
        const auto& formationRows = enc.at("formations");
        const auto choices = std::max(1u, choiceCount);
        if(!formationRows.is_array()) throw std::runtime_error("Invalid formation choices");
        if(!enabled) {
            if(!formationRows.empty() || choiceCount)
                throw std::runtime_error("Disabled encounter must not have formations or choices: " +
                                         std::to_string(kind));
            continue;
        }
        if(formationRows.size() != choices)
            throw std::runtime_error("Missing formation choices for encounter " + std::to_string(kind));
        for(const auto& row : formationRows) {
            const auto choice = unsigned(json_checks::bounded(row.at("choice"), choices - 1));
            EnemyFormation formation{ kind, choice, {} };
            const auto& members = row.at("members");
            if(!members.is_array() || members.empty() || members.size() > 4)
                throw std::runtime_error("Invalid formation members");
            uint64_t gold = 0;
            for(const auto& member : members) {
                const auto enemyId = unsigned(json_checks::positive(member.at("enemy"), UINT16_MAX));
                const int x = member.at("x").get<int>();
                const int y = member.at("y").get<int>();
                if(!hasEnemy(enemyId)) throw std::runtime_error("Unknown encounter enemy ID");
                if(x < -512 || x > 512 || y < -512 || y > 512)
                    throw std::runtime_error("Encounter member coordinate out of range");
                const auto reward = enemy(enemyId).goldReward;
                if(reward > UINT64_MAX - gold)
                    throw std::runtime_error("Encounter " + std::to_string(kind) + "/" + std::to_string(choice) +
                                             ": total gold reward exceeds 64-bit range");
                gold += reward;
                formation.members.push_back({ enemyId, x, y });
            }
            if(!formationIndex.emplace(std::make_pair(kind, choice), formations.size()).second)
                throw std::runtime_error("Duplicate formation choice");
            formations.push_back(std::move(formation));
        }
    }
    for(const auto& entry : encountersDoc.at("map_encounters").items()) {
        const auto kind = unsigned(json_checks::bounded(entry.value(), UINT16_MAX));
        if(!encounter(kind).enabled)
            throw std::runtime_error("Map references disabled encounter ID: " + std::to_string(kind));
        if(!formationIndex.count({ kind, 0 })) throw std::runtime_error("Unknown map encounter ID");
        mapKinds.emplace(unsigned(std::stoul(entry.key())), kind);
    }
    const auto& rulesDoc = resources.json("combat_rules.json");
    if(rulesDoc.at("schema") != 3) throw std::runtime_error("Invalid compiled combat rules schema");
    const auto& party = rulesDoc.at("party_formation");
    partyFormation = { unsigned(json_checks::bounded(party.at("front_x"), 256)),
                       unsigned(json_checks::bounded(party.at("rear_offset"), 32)),
                       unsigned(json_checks::bounded(party.at("column_step"), 32)),
                       unsigned(json_checks::bounded(party.at("first_y"), 224)),
                       unsigned(json_checks::bounded(party.at("row_step"), 64)) };
    using Row=std::vector<unsigned>;
    const auto& acc=rulesDoc.at("accuracy");
    const auto& atbDoc = rulesDoc.at("atb");
    const auto validateLevel = [](std::vector<unsigned>& levels, const Json& row) {
        const auto level = unsigned(json_checks::positive(row.at("level_up_to"), UINT32_MAX));
        if(!levels.empty() && level <= levels.back()) throw std::runtime_error("Combat level bands must increase");
        levels.push_back(level);
    };
    for(const auto& row:acc.at("level_bands")){
        validateLevel(accuracy.levels, row);
        accuracy.partyLevelHitRates.push_back(unsigned(json_checks::bounded(row.at("party_hit_percent"), 100)));
        accuracy.enemyLevelHitRates.push_back(unsigned(json_checks::bounded(row.at("enemy_hit_percent"), 100)));
    }
    atb = { atbDoc.at("base_rate").get<double>(), atbDoc.at("speed_exponent").get<double>(),
            atbDoc.at("max_rate").get<double>(), atbDoc.at("haste_rate_percent").get<unsigned>(),
            atbDoc.at("slow_rate_percent").get<unsigned>() };
    if(!std::isfinite(atb.baseRate) || atb.baseRate <= 0 || !std::isfinite(atb.speedExponent) ||
       atb.speedExponent < 0 || !std::isfinite(atb.maxRate) || atb.maxRate <= 0 || !atb.hastePercent ||
       !atb.slowPercent)
        throw std::runtime_error("Invalid ATB curve definition");
    // Rolls 0 and 9 restart at the edge bound, 1..4 at the low and 5..8 at the high bound.
    const auto& reset = atbDoc.at("enemy_action_reset");
    const unsigned edge = unsigned(json_checks::bounded(reset.at("edge_restart_bound"), 32));
    for(const auto& row:reset.at("bands")){
        validateLevel(enemyRecoveryLevels, row);
        const auto high = unsigned(json_checks::bounded(row.at("high_restart_bound"), 32));
        const auto low = unsigned(json_checks::bounded(row.at("low_restart_bound"), high));
        recoveryRows.push_back(Row{ edge, low, low, low, low, high, high, high, high, edge });
    }
    // elementalDefense[attacker][defender]: 1 resisted, 2 weak, 0 neutral.
    static const std::array<const char*,5> elemOrder{"ice","earth","thunder","wind","fire"};
    const auto elementIndex=[&](const std::string& name){
        for(unsigned i=0;i<5;++i)if(name==elemOrder[i])return i;
        throw std::runtime_error("Unknown combat element "+name);
    };
    const auto& matchup=rulesDoc.at("element_matchup");
    spellWeakBonusPercent = unsigned(json_checks::bounded(matchup.at("spell_weak_bonus_percent"), 100));
    spellResistPenaltyPercent = unsigned(json_checks::bounded(matchup.at("spell_resist_penalty_percent"), 100));
    elementalDefense.assign(5,Row(5,0));
    for(unsigned outcome=1;outcome<=2;++outcome)
        for(const auto& pair:matchup.at(outcome==1?"resisted":"weak"))
            elementalDefense.at(elementIndex(pair.at("attacker").get<std::string>()))
                        .at(elementIndex(pair.at("defender").get<std::string>()))=outcome;
    const auto& rec=rulesDoc.at("recovery");
    for(const auto& row:rec.at("level_bands")){
        const auto band = recoveryLevels.size();
        validateLevel(recoveryLevels, row);
        try {
            recoveryDivisors.push_back(unsigned(json_checks::positive(row.at("divisor"), maxRecoveryDivisor)));
        } catch(const std::exception& error) {
            throw std::runtime_error("combat_rules.json/recovery/level_bands/" + std::to_string(band) +
                                     "/divisor: " + error.what());
        }
    }
    if(accuracy.levels.empty() || enemyRecoveryLevels.empty() || recoveryLevels.empty())
        throw std::runtime_error("Missing combat level bands");
    const auto& ec = rulesDoc.at("effect_chance");
    json_checks::fields(ec, { "base_percent", "band_step_percent", "penalty_step_percent", "min_percent", "max_percent",
                              "levels_per_band", "max_level_band", "assassination_penalty" });
    const auto chanceValue = [&](const char* field, unsigned maximum = 100) {
        return unsigned(json_checks::bounded(ec.at(field), maximum));
    };
    effectChance = { chanceValue("base_percent"),
                     chanceValue("band_step_percent"),
                     chanceValue("penalty_step_percent"),
                     chanceValue("min_percent"),
                     chanceValue("max_percent"),
                     unsigned(json_checks::positive(ec.at("levels_per_band"), UINT16_MAX)),
                     chanceValue("max_level_band", UINT16_MAX),
                     chanceValue("assassination_penalty") };
    if(effectChance.minPercent > effectChance.maxPercent) throw std::runtime_error("Invalid effect chance range");
    const auto& limits = rulesDoc.at("enemy_effect_limits");
    json_checks::fields(limits, { "drain_hp", "drain_mp", "assassinate", "assassinate_item" });
    const auto readLimit = [&](const char* effect) -> std::optional<uint64_t> {
        const auto& limit = limits.at(effect);
        if(limit.is_null()) return std::nullopt;
        return json_checks::bounded(limit, UINT64_MAX);
    };
    enemyEffectLimits = { readLimit("drain_hp"), readLimit("drain_mp"), readLimit("assassinate"),
                          readLimit("assassinate_item") };
    const auto& pd = rulesDoc.at("poison_damage");
    poisonDamage.maximum = unsigned(json_checks::positive(pd.at("maximum"), UINT32_MAX));
    poisonDamage.minimum = unsigned(json_checks::positive(pd.at("minimum"), poisonDamage.maximum));
    static const std::array<const char*,5> statusOrder{"sleep","blind","poison","confusion","silence"};
    const auto& sf=rulesDoc.at("status_frames");
    const auto& clips = resources.json("battle_art.json").at("presentation").at("status_animations");
    std::set<unsigned> statusStarts;
    for(const auto& clip : clips)
        statusStarts.insert(unsigned(json_checks::bounded(clip.at("frames").at(0).at(0), UINT32_MAX)));
    statusFrames.clear();
    for(const char* name : statusOrder) {
        const auto frame = unsigned(json_checks::positive(sf.at(name), UINT32_MAX));
        if(!statusStarts.count(frame)) throw std::runtime_error(std::string("Unknown status animation frame: ") + name);
        statusFrames.push_back(frame);
    }
    const auto& traitData = resources.json("battle_traits.json");
    if(traitData.at("schema")!=2)throw std::runtime_error("Invalid battle trait schema");
    static const std::map<std::string,TraitEvent> traitEvents{
        {"battle_start",TraitEvent::BattleStart},
        {"attack_resolving",TraitEvent::AttackResolving},{"attack_missed",TraitEvent::AttackMissed},{"attack_landed",TraitEvent::AttackLanded},
        {"attack_received",TraitEvent::AttackReceived},{"heal_cast",TraitEvent::HealCast},
        {"action_end",TraitEvent::ActionEnd},{"enemy_down",TraitEvent::EnemyDown},
        {"physical_defense",TraitEvent::PhysicalDefense},{"damage_dealt",TraitEvent::DamageDealt},
        {"damage_taken",TraitEvent::DamageTaken},{"lethal_damage",TraitEvent::LethalDamage},
        {"primary_attack_settled",TraitEvent::PrimaryAttackSettled},
        {"direct_damage_received",TraitEvent::DirectDamageReceived},
        {"offensive_tactic_landed",TraitEvent::OffensiveTacticLanded},{"tactic_cost",TraitEvent::TacticCost},
        {"ally_active_attack",TraitEvent::AllyActiveAttack},{"effective_ally_treatment",TraitEvent::EffectiveAllyTreatment},
        {"attack_item_power",TraitEvent::AttackItemPower},{"offensive_action_hit",TraitEvent::OffensiveActionHit},
        {"action_memory",TraitEvent::ActionMemory},{"opening_atb",TraitEvent::OpeningAtb},
        {"ailment_duration",TraitEvent::AilmentDuration},{"enemy_attack_target",TraitEvent::EnemyAttackTarget},
        {"normal_attack_hit",TraitEvent::NormalAttackHit}};
    static const std::map<std::string, TraitEffectKind> traitEffects{
        { "capped_defense_pierce", TraitEffectKind::CappedDefensePierce },
        { "critical_defense_pierce", TraitEffectKind::CriticalDefensePierce },
        { "hit_reroll", TraitEffectKind::HitReroll },
        { "critical_chance_points", TraitEffectKind::CriticalChancePoints },
        { "critical_damage_percent", TraitEffectKind::CriticalDamagePercent },
        { "lifesteal_percent", TraitEffectKind::LifestealPercent },
        { "reflect_percent", TraitEffectKind::ReflectPercent },
        { "free_strike", TraitEffectKind::FreeStrike },
        { "counter_strike", TraitEffectKind::CounterStrike },
        { "combo_strike", TraitEffectKind::ComboStrike },
        { "guard_substitute", TraitEffectKind::GuardSubstitute },
        { "physical_defense_percent", TraitEffectKind::PhysicalDefensePercent },
        { "damage_percent", TraitEffectKind::DamagePercent },
        { "owner_hp_at_most_damage", TraitEffectKind::OwnerHpAtMostDamage },
        { "owner_low_hp_damage", TraitEffectKind::OwnerLowHpDamage },
        { "owner_high_hp_damage", TraitEffectKind::OwnerHighHpDamage },
        { "target_low_hp_damage", TraitEffectKind::TargetLowHpDamage },
        { "target_ailment_damage", TraitEffectKind::TargetAilmentDamage },
        { "target_atb_scaled_damage", TraitEffectKind::TargetAtbScaledDamage },
        { "formation_damage", TraitEffectKind::FormationDamage },
        { "elemental_damage", TraitEffectKind::ElementalDamage },
        { "survive_lethal_damage", TraitEffectKind::SurviveLethalDamage },
        { "splash_attack", TraitEffectKind::SplashAttack },
        { "lone_opponent_damage", TraitEffectKind::LoneOpponentDamage },
        { "apply_intimidate", TraitEffectKind::ApplyIntimidate },
        { "intimidate_damage", TraitEffectKind::IntimidateDamage },
        { "intimidate_detonate", TraitEffectKind::IntimidateDetonate },
        { "execute_threshold", TraitEffectKind::ExecuteThreshold },
        { "sharp_arrow_crit_bonus", TraitEffectKind::SharpArrowCritBonus },
        { "gain_sharp_arrow", TraitEffectKind::GainSharpArrow },
        { "charged_sniper_shot", TraitEffectKind::ChargedSniperShot },
        { "charged_sniper_drain_atb", TraitEffectKind::ChargedSniperDrainAtb },
        { "defense_to_attack_percent", TraitEffectKind::DefenseToAttackPercent },
        { "speed_to_attack_percent", TraitEffectKind::SpeedToAttackPercent },
        { "sealed_target_damage", TraitEffectKind::SealedTargetDamage },
        { "missing_hp_damage", TraitEffectKind::MissingHpDamage },
        { "atb_drain_resistance", TraitEffectKind::AtbDrainResistance },
        { "seal_duration_cap", TraitEffectKind::SealDurationCap },
        { "repeat_offensive_tactic", TraitEffectKind::RepeatOffensiveTactic },
        { "ally_health_recovery", TraitEffectKind::AllyHealthRecovery },
        { "tactic_health_recovery", TraitEffectKind::TacticHealthRecovery },
        { "item_recovery", TraitEffectKind::ItemRecovery },
        { "wound", TraitEffectKind::Wound },
        { "tactic_mp_reduction", TraitEffectKind::TacticMpReduction },
        { "team_active_damage", TraitEffectKind::TeamActiveDamage },
        { "heal_attack_boost", TraitEffectKind::HealAttackBoost },
        { "item_attack_power", TraitEffectKind::ItemAttackPower },
        { "weaken_next_tactic", TraitEffectKind::WeakenNextTactic },
        { "exchange_attack_element", TraitEffectKind::ExchangeAttackElement },
        { "initial_atb", TraitEffectKind::InitialAtb },
        { "drain_atb", TraitEffectKind::DrainAtb },
        { "refund_kill_atb", TraitEffectKind::RefundKillAtb },
        { "cleanse_on_action_end", TraitEffectKind::CleanseOnActionEnd },
        { "shorten_ailment", TraitEffectKind::ShortenAilment },
        { "regenerate_on_action_end", TraitEffectKind::RegenerateOnActionEnd },
        { "poison_on_hit", TraitEffectKind::PoisonOnHit },
        { "drain_special_gauge", TraitEffectKind::DrainSpecialGauge },
        { "prefer_low_hp_target", TraitEffectKind::PreferLowHpTarget },
        { "seal_combat_traits", TraitEffectKind::SealCombatTraits },
        { "action_chain_recovery", TraitEffectKind::ActionChainRecovery },
        { "qimou_follow_up", TraitEffectKind::QimouFollowUp }
    };
    static const std::map<std::string,ChainRecoveryResourceMode> resourceModes{
        {"hp_first_then_mp",ChainRecoveryResourceMode::HpFirstThenMp},
        {"hp_only",ChainRecoveryResourceMode::HpOnly},
        {"mp_only",ChainRecoveryResourceMode::MpOnly}};
    static const std::map<std::string,DamageFilter> damageFilters{
        {"any_direct",DamageFilter::AnyDirect},{"physical",DamageFilter::Physical},
        {"physical_or_tactic",DamageFilter::PhysicalOrTactic},{"tactic",DamageFilter::Tactic},
        {"normal_attack",DamageFilter::NormalAttack},{"elemental",DamageFilter::Elemental}};
    const auto readEffect=[&](const Json& row){
        TraitEffect definition;
        definition.event=namedValue(row.at("event"),traitEvents);
        const auto readUnsigned = [&](const char* key, uint64_t fallback, uint64_t maximum) {
            return json_checks::bounded(row.value(key, Json(fallback)), maximum);
        };
        const auto readSigned = [&](const char* key) {
            const auto value = row.value(key, Json(0));
            if(!value.is_number_integer() ||
               (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX)))
                throw std::runtime_error(std::string("Invalid battle trait ") + key);
            return value.get<int64_t>();
        };
        const auto hpThreshold = readUnsigned("owner_hp_below_percent", 0, 100);
        definition.effect=namedValue(row.at("effect"),traitEffects);
        const auto primary = readSigned("primary"), secondary = readSigned("secondary");
        using Kind = TraitEffectKind;
        const bool damageEvent =
            definition.event == TraitEvent::DamageDealt || definition.event == TraitEvent::DamageTaken;
        const int64_t primaryMaximum = definition.effect == Kind::SurviveLethalDamage ? INT64_MAX
                                       : definition.effect == Kind::SealCombatTraits  ? UINT32_MAX
                                                                                      : 100;
        const int64_t secondaryMaximum = definition.effect == Kind::HealAttackBoost ? UINT32_MAX
                                         : definition.effect == Kind::ActionChainRecovery ||
                                                 definition.effect == Kind::IntimidateDetonate ||
                                                 definition.effect == Kind::QimouFollowUp
                                             ? 1000
                                             : 100;
        if(primary < (damageEvent ? -100 : 0) || primary > primaryMaximum || secondary < 0 ||
           secondary > secondaryMaximum)
            throw std::runtime_error("Battle trait effect parameter outside its semantic range");
        definition.primary=primary;
        definition.secondary=secondary;
        if(row.contains("damage_filter")){
            if(!damageEvent)throw std::runtime_error("Damage filter is only valid on a damage event");
            definition.damageFilter=namedValue(row.at("damage_filter"),damageFilters);
        }
        if(damageEvent&&(primary<-100||primary>100||secondary<0||secondary>100))
            throw std::runtime_error("Damage trait percentage out of range");
        if((definition.effect == TraitEffectKind::PhysicalDefensePercent ||
            definition.effect == TraitEffectKind::TargetAtbScaledDamage ||
            definition.effect == TraitEffectKind::FormationDamage ||
            definition.effect == TraitEffectKind::ElementalDamage ||
            definition.effect == TraitEffectKind::IntimidateDamage) &&
           (primary < 0 || primary > 100))
            throw std::runtime_error("Invalid damage or defense trait rate");
        const bool piercePair=definition.effect==TraitEffectKind::CappedDefensePierce||
                              definition.effect==TraitEffectKind::CriticalDefensePierce;
        if((piercePair||definition.effect==TraitEffectKind::CriticalChancePoints||
            definition.effect==TraitEffectKind::CriticalDamagePercent)&&(primary<0||primary>100))
            throw std::runtime_error("Invalid battle trait percentage");
        if(piercePair&&(secondary<0||secondary>100||
           (definition.effect==TraitEffectKind::CriticalDefensePierce&&secondary<primary)))
            throw std::runtime_error("Invalid battle trait defense pierce parameters");
        if((definition.effect==TraitEffectKind::ComboStrike||definition.effect==TraitEffectKind::CounterStrike||
            definition.effect==TraitEffectKind::ReflectPercent)&&(primary<0||primary>100))
            throw std::runtime_error("Invalid derived strike power or reflection rate");
        if(definition.effect==TraitEffectKind::ReflectPercent&&(secondary<0||secondary>100))
            throw std::runtime_error("Invalid reflection cap");
        if(row.contains("replace_defeated_target")){
            if((definition.effect!=TraitEffectKind::ComboStrike&&definition.effect!=TraitEffectKind::QimouFollowUp)||
               !row.at("replace_defeated_target").is_boolean())
                throw std::runtime_error("Replacement target option requires a follow-up strike");
            definition.replaceDefeatedTarget=row.at("replace_defeated_target");
        }
        if(row.contains("resource_mode")){
            if(definition.effect!=TraitEffectKind::ActionChainRecovery)
                throw std::runtime_error("Resource mode is only valid on action_chain_recovery");
            definition.resourceMode=namedValue(row.at("resource_mode"),resourceModes);
        }
        if(definition.effect==TraitEffectKind::ActionChainRecovery&&(primary<1||primary>100||secondary<0||secondary>1000))
            throw std::runtime_error("Invalid action chain recovery ratio or cap");
        if(definition.effect == TraitEffectKind::QimouFollowUp &&
           (primary < 1 || primary > 100 || secondary < 0 || secondary > 1000))
            throw std::runtime_error("Invalid Qimou HP cost or power conversion percentage");
        if(row.contains("free_cost_hp_percent")) {
            if(definition.effect != TraitEffectKind::QimouFollowUp)
                throw std::runtime_error("free_cost_hp_percent is only valid on qimou_follow_up");
            definition.freeCostHpPercent = uint8_t(json_checks::bounded(row.at("free_cost_hp_percent"), 100));
        }
        const auto probability = readUnsigned("probability", 100, 100);
        if(row.contains("low_hp_guard_probability")){
            const auto& value=row.at("low_hp_guard_probability");
            if(definition.effect!=TraitEffectKind::GuardSubstitute||!value.is_number_unsigned()||
               value.get<uint64_t>()<1||value.get<uint64_t>()>100||primary<1||primary>100)
                throw std::runtime_error("Invalid low-HP guard chance or threshold");
            definition.lowHpGuardProbability=value.get<uint8_t>();
        }
        if(row.contains("guard_single_tactic")) {
            if(definition.effect != TraitEffectKind::GuardSubstitute || !row.at("guard_single_tactic").is_boolean())
                throw std::runtime_error("guard_single_tactic is only valid on guard_substitute");
            definition.guardSingleTactic = row.at("guard_single_tactic");
        }
        if(row.contains("guard_atb_reward")) {
            if(definition.effect != TraitEffectKind::GuardSubstitute)
                throw std::runtime_error("guard_atb_reward is only valid on guard_substitute");
            definition.guardAtbReward = uint8_t(json_checks::bounded(row.at("guard_atb_reward"), 33));
        }
        if(row.contains("guard_attack_boost")) {
            if(definition.effect != TraitEffectKind::GuardSubstitute)
                throw std::runtime_error("guard_attack_boost is only valid on guard_substitute");
            definition.guardAttackBoost = uint8_t(json_checks::bounded(row.at("guard_attack_boost"), 100));
        }
        if(definition.effect==TraitEffectKind::GuardSubstitute&&(secondary<0||secondary>100))
            throw std::runtime_error("Invalid protector HP threshold");
        if(definition.effect==TraitEffectKind::SplashAttack&&(primary<1||primary>100||secondary<1||secondary>3))
            throw std::runtime_error("Invalid splash power or target count");
        if(definition.effect == TraitEffectKind::ApplyIntimidate &&
           (primary < 1 || primary > 3 || secondary < primary || secondary > 3))
            throw std::runtime_error("Invalid intimidate stack parameters");
        if(definition.effect == TraitEffectKind::IntimidateDamage &&
           (primary < 1 || primary > 100 || secondary < 0 || secondary > 100))
            throw std::runtime_error("Invalid intimidate damage or defense pierce percentage");
        if(definition.effect == TraitEffectKind::IntimidateDetonate &&
           (primary < 1 || primary > 100 || secondary < 1 || secondary > 1000))
            throw std::runtime_error("Invalid intimidate detonate parameters");
        if(row.contains("boss_strength_multiplier")) {
            if(definition.effect != TraitEffectKind::ExecuteThreshold)
                throw std::runtime_error("Boss strength multiplier is only valid on execute_threshold");
            definition.bossStrengthMultiplier =
                uint32_t(json_checks::positive(row.at("boss_strength_multiplier"), 1000));
        }
        if(definition.effect == TraitEffectKind::ExecuteThreshold &&
           (primary < 1 || primary > 100 || secondary < 1 || secondary > 100 || !definition.bossStrengthMultiplier))
            throw std::runtime_error("Invalid execute threshold parameters");
        if(definition.effect == TraitEffectKind::SharpArrowCritBonus &&
           (primary < 1 || primary > 100 || secondary < 1 || secondary > 3))
            throw std::runtime_error("Invalid sharp arrow crit bonus parameters");
        if(definition.effect == TraitEffectKind::GainSharpArrow &&
           (primary < 1 || primary > 3 || secondary < primary || secondary > 3))
            throw std::runtime_error("Invalid sharp arrow gain parameters");
        if(definition.effect == TraitEffectKind::ChargedSniperShot &&
           (primary < 1 || primary > 100 || secondary < 0 || secondary > 100))
            throw std::runtime_error("Invalid charged sniper shot parameters");
        if(definition.effect == TraitEffectKind::ChargedSniperDrainAtb && (primary < 1 || primary > 33))
            throw std::runtime_error("Invalid charged sniper ATB drain");
        if((definition.effect == TraitEffectKind::RepeatOffensiveTactic ||
            definition.effect == TraitEffectKind::DefenseToAttackPercent ||
            definition.effect == TraitEffectKind::SpeedToAttackPercent ||
            definition.effect == TraitEffectKind::SealedTargetDamage ||
            definition.effect == TraitEffectKind::MissingHpDamage ||
            definition.effect == TraitEffectKind::AtbDrainResistance) &&
           (primary < 1 || primary > 100))
            throw std::runtime_error("Invalid trait percentage");
        if(definition.effect == TraitEffectKind::MissingHpDamage && (secondary < 1 || secondary > 100))
            throw std::runtime_error("Invalid missing HP damage cap");
        if(definition.effect == TraitEffectKind::SealDurationCap && (primary < 1 || primary > 10))
            throw std::runtime_error("Invalid seal duration cap");
        const auto maxUses = readUnsigned("max_uses", 0, UINT32_MAX);
        if(definition.effect==TraitEffectKind::SurviveLethalDamage&&(primary<1||maxUses!=1))
            throw std::runtime_error("Lethal damage protection needs retained HP and exactly one use");
        const auto cooldown = readUnsigned("cooldown_steps", 0, UINT32_MAX);
        const auto priority = readSigned("priority");
        if((definition.effect==TraitEffectKind::AllyHealthRecovery||definition.effect==TraitEffectKind::TacticHealthRecovery||
            definition.effect==TraitEffectKind::ItemRecovery||definition.effect==TraitEffectKind::Wound||
            definition.effect==TraitEffectKind::TacticMpReduction)&&(primary<1||primary>100))
            throw std::runtime_error("Invalid recovery, wound or MP percentage");
        if(definition.effect==TraitEffectKind::AllyHealthRecovery&&(secondary<1||secondary>100))
            throw std::runtime_error("Invalid low-HP ally recovery percentage");
        if((definition.effect==TraitEffectKind::TacticMpReduction||definition.effect==TraitEffectKind::TeamActiveDamage||
            definition.effect==TraitEffectKind::ExchangeAttackElement||definition.effect==TraitEffectKind::InitialAtb||
            definition.effect==TraitEffectKind::ShortenAilment)&&
           (probability!=100||maxUses||cooldown||hpThreshold))
            throw std::runtime_error("Passive trait property must be unconditional");
        if((definition.effect==TraitEffectKind::TeamActiveDamage||definition.effect==TraitEffectKind::HealAttackBoost)&&
           (primary<1||primary>100||(definition.effect==TraitEffectKind::HealAttackBoost&&secondary<1)))
            throw std::runtime_error("Invalid active attack bonus or duration");
        if(definition.effect==TraitEffectKind::ItemAttackPower&&(primary<0||primary>100||secondary<0||secondary>100))
            throw std::runtime_error("Invalid attack item power or intelligence percentage");
        if((definition.effect==TraitEffectKind::WeakenNextTactic||definition.effect==TraitEffectKind::ExchangeAttackElement)&&
           (primary<1||primary>100||
            (definition.effect==TraitEffectKind::WeakenNextTactic&&(secondary<0||secondary>100))||
            (definition.effect==TraitEffectKind::ExchangeAttackElement&&(secondary<1||secondary>100))))
            throw std::runtime_error("Invalid next-tactic or attack exchange percentage");
        if((definition.effect==TraitEffectKind::InitialAtb||definition.effect==TraitEffectKind::DrainAtb||
            definition.effect==TraitEffectKind::RefundKillAtb||definition.effect==TraitEffectKind::DrainSpecialGauge)&&
           (primary<1||primary>33))
            throw std::runtime_error("Invalid trait gauge adjustment");
        if((definition.effect==TraitEffectKind::ShortenAilment||definition.effect==TraitEffectKind::RegenerateOnActionEnd||
            definition.effect==TraitEffectKind::PreferLowHpTarget)&&(primary<1||primary>100))
            throw std::runtime_error("Invalid trait duration, regeneration or target percentage");
        if(definition.effect==TraitEffectKind::SealCombatTraits&&primary<1)
            throw std::runtime_error("Trait seal needs a positive allied action limit");
        if((!probability&&!definition.lowHpGuardProbability)||probability>100)
            throw std::runtime_error("Battle trait probability out of range");
        if(priority < INT32_MIN || priority > INT32_MAX) throw std::runtime_error("Battle trait priority out of range");
        if(hpThreshold>100)throw std::runtime_error("Battle trait hp threshold out of range");
        definition.ownerHpBelowPercent=uint8_t(hpThreshold);
        definition.probability=uint8_t(probability);
        definition.maxUses = uint32_t(maxUses);
        definition.cooldownSteps = uint32_t(cooldown);
        definition.priority = int32_t(priority);
        // Every effect kind is bound to the trigger events whose settlement
        // stage provides the data the effect needs.
        auto eventCompatible=[&]() -> bool {
            switch(definition.effect){
            case TraitEffectKind::FreeStrike:
                return definition.event==TraitEvent::BattleStart||definition.event==TraitEvent::ActionEnd;
            case TraitEffectKind::ComboStrike:return definition.event==TraitEvent::AttackLanded;
            case TraitEffectKind::Wound:
            case TraitEffectKind::DrainAtb:
            case TraitEffectKind::PoisonOnHit:
            case TraitEffectKind::DrainSpecialGauge:return definition.event==TraitEvent::AttackLanded;
            case TraitEffectKind::SplashAttack:return definition.event==TraitEvent::AttackLanded;
            case TraitEffectKind::CounterStrike:
                return definition.event == TraitEvent::AttackReceived ||
                       definition.event == TraitEvent::DirectDamageReceived;
            case TraitEffectKind::GuardSubstitute:return definition.event==TraitEvent::AttackResolving;
            case TraitEffectKind::RefundKillAtb:return definition.event==TraitEvent::EnemyDown;
            case TraitEffectKind::LifestealPercent:return definition.event==TraitEvent::AttackLanded;
            case TraitEffectKind::ReflectPercent:return definition.event==TraitEvent::AttackReceived;
            case TraitEffectKind::AllyHealthRecovery:
            case TraitEffectKind::TacticHealthRecovery:
            case TraitEffectKind::ItemRecovery:return definition.event==TraitEvent::HealCast;
            case TraitEffectKind::TacticMpReduction:return definition.event==TraitEvent::TacticCost;
            case TraitEffectKind::TeamActiveDamage:return definition.event==TraitEvent::AllyActiveAttack;
            case TraitEffectKind::HealAttackBoost:return definition.event==TraitEvent::EffectiveAllyTreatment;
            case TraitEffectKind::ItemAttackPower:return definition.event==TraitEvent::AttackItemPower;
            case TraitEffectKind::WeakenNextTactic:return definition.event==TraitEvent::OffensiveActionHit;
            case TraitEffectKind::ExchangeAttackElement:return definition.event==TraitEvent::ActionMemory;
            case TraitEffectKind::InitialAtb:return definition.event==TraitEvent::OpeningAtb;
            case TraitEffectKind::ShortenAilment:return definition.event==TraitEvent::AilmentDuration;
            case TraitEffectKind::PreferLowHpTarget:return definition.event==TraitEvent::EnemyAttackTarget;
            case TraitEffectKind::SealCombatTraits:return definition.event==TraitEvent::NormalAttackHit;
            case TraitEffectKind::CleanseOnActionEnd:
            case TraitEffectKind::RegenerateOnActionEnd:return definition.event==TraitEvent::ActionEnd;
            case TraitEffectKind::HitReroll:return definition.event==TraitEvent::AttackMissed;
            case TraitEffectKind::PhysicalDefensePercent:return definition.event==TraitEvent::PhysicalDefense;
            case TraitEffectKind::SurviveLethalDamage:return definition.event==TraitEvent::LethalDamage;
            case TraitEffectKind::ApplyIntimidate:
                return definition.event == TraitEvent::BattleStart || definition.event == TraitEvent::NormalAttackHit ||
                       definition.event == TraitEvent::EnemyDown;
            case TraitEffectKind::IntimidateDetonate:
            case TraitEffectKind::ExecuteThreshold: return definition.event == TraitEvent::PrimaryAttackSettled;
            case TraitEffectKind::RepeatOffensiveTactic:return definition.event==TraitEvent::OffensiveTacticLanded;
            case TraitEffectKind::DamagePercent:
            case TraitEffectKind::OwnerLowHpDamage:return damageEvent;
            case TraitEffectKind::FormationDamage:
            case TraitEffectKind::OwnerHighHpDamage:
            case TraitEffectKind::AtbDrainResistance:
            case TraitEffectKind::SealDurationCap: return definition.event == TraitEvent::DamageTaken;
            case TraitEffectKind::OwnerHpAtMostDamage:
            case TraitEffectKind::TargetLowHpDamage:
            case TraitEffectKind::TargetAilmentDamage:
            case TraitEffectKind::TargetAtbScaledDamage:
            case TraitEffectKind::LoneOpponentDamage:
            case TraitEffectKind::IntimidateDamage:
            case TraitEffectKind::SealedTargetDamage:
            case TraitEffectKind::MissingHpDamage:
            case TraitEffectKind::ElementalDamage:return definition.event==TraitEvent::DamageDealt;
            case TraitEffectKind::CappedDefensePierce:
            case TraitEffectKind::CriticalDefensePierce:
            case TraitEffectKind::CriticalChancePoints:
            case TraitEffectKind::CriticalDamagePercent:
            case TraitEffectKind::SharpArrowCritBonus:
            case TraitEffectKind::DefenseToAttackPercent:
            case TraitEffectKind::SpeedToAttackPercent:
            case TraitEffectKind::ChargedSniperShot: return definition.event == TraitEvent::AttackResolving;
            case TraitEffectKind::GainSharpArrow:
            case TraitEffectKind::ChargedSniperDrainAtb: return definition.event == TraitEvent::AttackLanded;
            case TraitEffectKind::ActionChainRecovery:
            case TraitEffectKind::QimouFollowUp:return definition.event==TraitEvent::ActionEnd;
            }
            return false;
        }();
        if(!eventCompatible)throw std::runtime_error("Battle trait effect is incompatible with its trigger event");
        return definition;
    };
    const auto readEffects=[&](const Json& rows){
        if(!rows.is_array())throw std::runtime_error("Battle trait effects must be an array");
        std::set<std::pair<TraitEvent,TraitEffectKind>> keys;
        std::vector<TraitEffect> effects;
        for(const auto& row:rows){
            const auto effect=readEffect(row);
            if(!keys.emplace(effect.event,effect.effect).second)
                throw std::runtime_error("Duplicate effect in battle trait");
            effects.push_back(effect);
        }
        return effects;
    };
    std::set<unsigned> traitIds;
    for(const auto& row:traitData.at("traits")){
        const auto& id=row.at("id");
        if(!id.is_number_unsigned()||id.get<uint64_t>()>UINT16_MAX||id==0)
            throw std::runtime_error("Battle trait id out of range");
        TraitDefinition definition;
        definition.id=id.get<uint16_t>();
        if(!traitIds.insert(definition.id).second) throw std::runtime_error("Duplicate battle trait ID");
        definition.name=row.value("name",std::string());
        definition.description=row.value("description",std::string());
        const auto effects=row.find("effects");
        if(effects==row.end())throw std::runtime_error("Battle trait requires grouped effects");
        for(const auto& field:row.items())
            if(field.key()!="id"&&field.key()!="name"&&field.key()!="description"&&
               field.key()!="effects"&&field.key()!="boss_effects")
                throw std::runtime_error("Battle trait mixes grouped and top-level effect fields");
        definition.effects=readEffects(*effects);
        if(const auto bossEffects=row.find("boss_effects");bossEffects!=row.end())
            definition.bossEffects=readEffects(*bossEffects);
        if(definition.effects.empty()&&(!definition.bossEffects||definition.bossEffects->empty()))
            throw std::runtime_error("Battle trait needs at least one effect");
        traits.push_back(std::move(definition));
    }
    rebuildTraitIndex();
    // Bindings come from their owners: the character definitions and the enemy rows.
    const auto boundTrait=[&](uint16_t id){
        const auto* definition=trait(id);
        if(!definition)throw std::runtime_error("Trait binding references an invalid trait ID");
        return definition;
    };
    for(const auto& [id,definition]:characters.entries())
        for(const auto& binding:definition.traits){
            if(boundTrait(binding.id)->bossEffects)throw std::runtime_error("Character trait cannot have boss effects");
            characterTraits[id].push_back({binding.id,binding.minLevel});
        }
    for(const auto& definition:enemies){
        if(definition.role == rules::EnemyRole::StorySpecial) {
            storySpecialEnemies.insert(definition.id);
            if(!definition.traits.empty())throw std::runtime_error("Story special enemy cannot have battle traits");
        }
        if(definition.traits.empty())continue;
        for(const auto id:definition.traits)
            if(boundTrait(id)->effectsFor(definition.role == rules::EnemyRole::Boss).empty())
                throw std::runtime_error("Enemy trait has no effects for the assigned role");
        enemyTraits.emplace(definition.id,definition.traits);
    }
}
rules::EnemyCombatStats CombatCatalog::resolveEnemyStats(uint16_t enemyId, uint64_t effectiveLevel,
                                                         unsigned playthrough,
                                                         std::optional<rules::EnemyRole> roleOverride) const {
    const auto& def = enemy(enemyId);
    const uint64_t level = std::max<uint64_t>(1ULL, effectiveLevel);
    const auto role = roleOverride.value_or(def.role);
    const auto derived =
        rules::evaluateEnemyStats(level, role, def.mdefTier, def.archetype, playthrough, def.statOverrides);

    double speedSum = 0.0;
    const auto& roster = characters.entries();
    for(const auto& [id, character] : roster) speedSum += static_cast<double>(character.growth.at(level).speed);
    const double partyAvgSpeed = roster.empty() ? 1.0 : speedSum / static_cast<double>(roster.size());

    double multiplier = 1.0;
    if(playthrough <= 1 && !roleOverride.has_value()) {
        multiplier = std::clamp(static_cast<double>(def.speedTier) / 120.0, 0.5, 2.5);
    } else {
        double roleMult = speedRoles.mobMultiplier;
        switch(role) {
        case rules::EnemyRole::Mob: roleMult = speedRoles.mobMultiplier; break;
        case rules::EnemyRole::Elite: roleMult = speedRoles.eliteMultiplier; break;
        case rules::EnemyRole::Boss:
        case rules::EnemyRole::StorySpecial: roleMult = speedRoles.bossMultiplier; break;
        }
        const double ptMult =
            playthrough <= 1 ? 1.0 : speedRoles.playthroughMultipliers[std::min<unsigned>(playthrough, 5u) - 2u];
        multiplier = std::clamp(roleMult * ptMult, speedRoles.minMultiplier, speedRoles.maxMultiplier);
    }
    const uint64_t speed =
        std::max<uint64_t>(1ULL, static_cast<uint64_t>(std::floor(partyAvgSpeed * multiplier + 0.5)));
    return rules::EnemyCombatStats{
        level, derived.maxHp, derived.attack, derived.defense, derived.magicDefense, derived.intelligence, speed
    };
}
// The catalog is static content, so its lookups live with the decoder and
// the rule layer only consumes the decoded definitions.
const EnemyDefinition& CombatCatalog::enemy(unsigned id) const { return enemies.at(enemyIndex.at(id)); }
EnemyDefinition& CombatCatalog::enemy(unsigned id) { return enemies.at(enemyIndex.at(id)); }
const SkillDefinition& CombatCatalog::skill(unsigned id) const{return skills.at(id);}
const EquipmentBattleDefinition& CombatCatalog::equipmentItem(unsigned id) const{return equipment.at(id);}
const EnemyFormation& CombatCatalog::formation(unsigned kind,unsigned choice) const {
    if(!encounter(kind).enabled) throw std::runtime_error("Disabled encounter ID: " + std::to_string(kind));
    const auto found = formationIndex.find({ kind, choice });
    if(found == formationIndex.end())
        throw std::runtime_error("Unknown encounter formation: " + std::to_string(kind) + "/" + std::to_string(choice));
    return formations.at(found->second);
}
const EncounterDefinition& CombatCatalog::encounter(unsigned id) const {
    const auto found = encounters.find(id);
    if(found == encounters.end()) throw std::runtime_error("Unknown encounter ID: " + std::to_string(id));
    return found->second;
}
const TraitDefinition* CombatCatalog::trait(unsigned id) const {
    if(traitIndexSize != traits.size()) rebuildTraitIndex();
    const auto found = traitIndex.find(id);
    if(found != traitIndex.end() && found->second < traits.size() && traits[found->second].id == id)
        return &traits[found->second];
    // A fixture replaced entries without changing the table size; rebuild once.
    rebuildTraitIndex();
    const auto retry = traitIndex.find(id);
    return retry == traitIndex.end() ? nullptr : &traits[retry->second];
}
void CombatCatalog::rebuildTraitIndex() const {
    traitIndex.clear();
    traitIndex.reserve(traits.size());
    for(size_t i = 0; i < traits.size(); ++i) traitIndex.emplace(traits[i].id, i);
    traitIndexSize = traits.size();
}
}
