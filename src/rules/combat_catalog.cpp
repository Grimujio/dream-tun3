#include "tt/rules/combat_catalog.hpp"
#include "tt/core/resource_bundle.hpp"
#include <stdexcept>

namespace tt {
namespace {
template<class Enum>
Enum namedValue(const Json& value,const std::map<std::string,Enum>& names){
    const auto name=value.get<std::string>();
    const auto found=names.find(name);
    if(found==names.end())throw std::runtime_error("Unknown compiled combat definition: "+name);
    return found->second;
}
SkillDefinition readSkill(const Json& row,const std::vector<unsigned>& cureStatuses){
    static const std::map<std::string,SkillOperation> operations{
        {"unavailable",SkillOperation::Unavailable},{"source_no_effect",SkillOperation::NoEffect},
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
    SkillDefinition skill;
    skill.id=row.at("id");skill.mpCost=row.at("battle_mp_cost");
    skill.healingPower=row.value("healing_base_power",0u);skill.offensivePower=row.value("offensive_base_power",0u);
    skill.element=row.value("offensive_element",0u);skill.visual=row.value("presentation_skill",skill.id);
    skill.operation=namedValue(row.at("operation"),operations);
    if(skill.operation==SkillOperation::Unavailable)return skill;
    if(skill.operation==SkillOperation::Modifier)skill.modifier=namedValue(row.at("modifier"),modifiers);
    const bool ally=skill.operation==SkillOperation::Heal||skill.operation==SkillOperation::Revive||
        skill.operation==SkillOperation::Cure||skill.operation==SkillOperation::Escape||
        skill.modifier==SkillModifier::AttackBoost||skill.modifier==SkillModifier::DefenseBoost||skill.modifier==SkillModifier::Haste;
    const bool group=row.at("all_targets_mask_bit");
    skill.targets={ally?TargetSide::Ally:TargetSide::Opponent,group?TargetShape::Group:TargetShape::Single,
        skill.operation==SkillOperation::Revive?TargetLife::Down:TargetLife::Living,
        ally||group?DepartedTarget::Reject:DepartedTarget::KeepSelected};
    if(skill.operation==SkillOperation::Cure&&skill.visual!=11)skill.curedStatus=cureStatuses.at(skill.visual-6);
    skill.fullRevival=skill.operation==SkillOperation::Revive&&skill.visual==13;
    return skill;
}
EnemyDefinition readEnemy(const Json& row){
    return {row.at("id"),row.at("hp"),row.at("max_mp"),row.at("attack"),row.at("defense"),
            row.at("intelligence"),row.at("speed"),row.at("level"),row.at("type"),
            row.at("hit_probability_group"),row.at("critical_probability_group"),row.at("ai_group"),
            row.at("gold_reward"),row.at("xp_reward"),row.at("skills").get<std::vector<unsigned>>()};
}
EquipmentBattleDefinition readEquipment(const Json& row,const Json& weapon,const Json& spell,unsigned half){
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
    result.attack=weapon.at("attack");result.hitGroup=weapon.at("hit_group");result.criticalGroup=weapon.at("critical_group");
    result.weaponElement=weapon.at("type");result.spellElement=spell.at("type");result.halfElement=half;
    result.intelligence=spell.at("intelligence");result.defense=row.at("defense");result.speed=row.at("speed");
    result.element=row.at("type");
    if(row.contains("bonus")){
        const auto& bonus=row.at("bonus");
        result.bonusAttack=bonus.value("attack",0);result.bonusDefense=bonus.value("defense",0);
        result.bonusIntelligence=bonus.value("intelligence",0);result.bonusSpeed=bonus.value("speed",0);
        result.periodReduction=bonus.value("period_reduction",0u);
    }
    if(row.contains("passive")){
        const auto& passive=row.at("passive");
        result.passive=namedValue(passive.at("id"),passives);result.rate=passive.at("percent");
    }
    return result;
}
BattleItemDefinition readBattleItem(const Json& row,const std::vector<SkillDefinition>& skills){
    if(!row.is_object())return {};
    static const std::map<std::string,BattleItemOperation> operations{
        {"unavailable",BattleItemOperation::Unavailable},{"heal_hp",BattleItemOperation::HealHealth},
        {"heal_mp",BattleItemOperation::HealMana},{"heal_both",BattleItemOperation::HealBoth},
        {"revive_full",BattleItemOperation::ReviveFull},{"skill",BattleItemOperation::Skill},
        {"timed_modifier",BattleItemOperation::Skill}
    };
    BattleItemDefinition item;
    item.operation=namedValue(row.at("operation"),operations);
    if(item.operation==BattleItemOperation::Unavailable)return item;
    item.amount=row.value("amount",0u);item.skill=row.value("skill",0u);
    if(item.operation==BattleItemOperation::Skill||item.operation==BattleItemOperation::ReviveFull)
        item.targets=skills.at(item.skill).targets;
    else{
        item.targets.side=row.at("enemy_target").get<bool>()?TargetSide::Opponent:TargetSide::Ally;
        item.targets.shape=row.at("all_targets").get<bool>()?TargetShape::Group:TargetShape::Single;
    }
    return item;
}
}
OriginalCombatCatalog::OriginalCombatCatalog(const Content& content):characters(OriginalCharacterCatalog::fromContent(content)){
    const ResourceBundle resources(content);
    const auto data=resources.json("original_combat.json");
    if(data.at("schema")!=2)throw std::runtime_error("Invalid compiled combat schema");
    resourceIdentity=resources.identity();
    const auto cureStatuses=data.at("cure_status_bits").get<std::vector<unsigned>>();
    for(const auto& row:data.at("skills"))skills.push_back(readSkill(row,cureStatuses));
    for(const auto& row:data.at("enemies"))enemies.push_back(readEnemy(row));
    const auto& weapons=data.at("weapon_attack_rows");
    const auto& spells=data.at("skill_equipment_rows");
    const auto& half=data.at("accessory_element_resistance");
    for(const auto& entry:data.at("equipment").items()){
        const unsigned id=unsigned(std::stoul(entry.key()));
        const auto element=id>=337&&id<337+half.size()?half.at(id-337).get<unsigned>():0;
        equipment.emplace(id,readEquipment(entry.value(),weapons.at(entry.key()),spells.at(entry.key()),element));
    }
    const auto inventory=resources.json("original_inventory.json");
    for(const auto& row:inventory.at("battle_items"))items.push_back(readBattleItem(row,skills));
    const auto& encounters=data.at("formations");
    for(const auto& row:encounters.at("formations")){
        EnemyFormation formation{row.at("kind"),row.at("choice"),{}};
        for(const auto& member:row.at("rows")){
            const unsigned tag=member.at(0);
            formation.members.push_back({tag&32767u,member.at(2),member.at(1),bool(tag&32768u)});
        }
        formationIndex.emplace(std::make_pair(formation.kind,formation.choice),formations.size());
        formations.push_back(std::move(formation));
    }
    for(const auto& row:encounters.at("map_types"))mapKinds.emplace(row.at("map_id"),row.at("kind"));
    const auto& p=data.at("probabilities");
    accuracy={p.at("hit_rows_20x20"),p.at("critical_rows_20x20"),p.at("party_level_roll_rows_10x20"),
        p.at("enemy_level_roll_rows_10x20"),p.at("level_thresholds"),p.at("atb_speed_thresholds"),p.at("atb_periods")};
    for(const auto& row:data.at("enemy_ai_rows")){
        std::vector<EnemyDecision> decisions;
        for(const unsigned code:row){
            if(code>unsigned(EnemyDecision::Cast))throw std::runtime_error("Unknown compiled enemy decision");
            decisions.push_back(EnemyDecision(code));
        }
        enemyDecisions.push_back(std::move(decisions));
    }
    using Row=std::vector<unsigned>;
    using Table=std::vector<Row>;
    elementalDefense=data.at("elemental_defense").get<Table>();
    enemyRecoveryLevels=data.at("enemy_reset_level_thresholds").get<Row>();
    recoveryRows=data.at("enemy_reset_rows").get<Table>();
    recoveryLevels=data.at("recovery_level_thresholds").get<Row>();
    recoveryDivisors=data.at("recovery_divisors").get<Row>();
    effectScores=data.at("escape_score_rows").get<Table>();
    effectThresholds=data.at("escape_roll_thresholds").get<Row>();
    statusFrames=data.at("status_initial_frames").get<Row>();
    formationChoices=data.at("formation_choice_counts").get<Row>();
    battleMusic=data.at("battle_music").get<Row>();
    escapeAllowed=data.at("smoke_escape_allowed").get<Row>();
    maxDefenseGap=data.at("max_low_damage_defense_gap");
}
const EnemyDefinition& OriginalCombatCatalog::enemy(unsigned id) const{
    if(!id||id>enemies.size())throw std::out_of_range("Unknown enemy ID");
    return enemies[id-1];
}
const SkillDefinition& OriginalCombatCatalog::skill(unsigned id) const{return skills.at(id);}
const EquipmentBattleDefinition& OriginalCombatCatalog::equipmentItem(unsigned id) const{return equipment.at(id);}
const EnemyFormation& OriginalCombatCatalog::formation(unsigned kind,unsigned choice) const {
    return formations.at(formationIndex.at({kind,choice}));
}
}
