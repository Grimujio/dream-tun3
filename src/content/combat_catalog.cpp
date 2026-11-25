#include "tt/rules/combat_catalog.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/core/resource_bundle.hpp"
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
    result.attack=row.at("attack");result.hitGroup=row.at("hit_group");result.criticalGroup=row.at("critical_group");
    result.weaponElement=row.at("weapon_element");result.spellElement=row.at("spell_element");result.halfElement=row.at("half_element");
    result.intelligence=row.at("intelligence");result.defense=row.at("defense");result.speed=row.at("speed");
    result.element=row.at("element");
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
    if(data.at("schema")!=3)throw std::runtime_error("Invalid compiled combat schema");
    resourceIdentity=resources.identity();
    const auto cureStatuses=data.at("cure_status_bits").get<std::vector<unsigned>>();
    for(const auto& row:data.at("skills"))skills.push_back(readSkill(row,cureStatuses));
    for(const auto& row:data.at("enemies"))enemies.push_back(readEnemy(row));
    for(const auto& entry:data.at("equipment").items())
        equipment.emplace(unsigned(std::stoul(entry.key())),readEquipment(entry.value()));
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
    for(const auto& music:data.at("battle_music"))battleMusic.push_back(readMusicId(music));
    escapeAllowed=data.at("smoke_escape_allowed").get<Row>();
    maxDefenseGap=data.at("max_low_damage_defense_gap");
    const auto traitData=resources.json("battle_traits.json");
    if(traitData.at("schema")!=1)throw std::runtime_error("Invalid battle trait schema");
    static const std::map<std::string,TraitEvent> traitEvents{
        {"battle_start",TraitEvent::BattleStart},{"action_start",TraitEvent::ActionStart},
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
    static const std::map<std::string,TraitEffectKind> traitEffects{
        {"attack_power_percent",TraitEffectKind::AttackPowerPercent},
        {"defense_pierce_percent",TraitEffectKind::DefensePiercePercent},
        {"capped_defense_pierce",TraitEffectKind::CappedDefensePierce},
        {"critical_defense_pierce",TraitEffectKind::CriticalDefensePierce},
        {"hit_reroll",TraitEffectKind::HitReroll},
        {"critical_chance_points",TraitEffectKind::CriticalChancePoints},
        {"critical_damage_percent",TraitEffectKind::CriticalDamagePercent},
        {"final_damage_percent",TraitEffectKind::FinalDamagePercent},
        {"element_enchant",TraitEffectKind::ElementEnchant},
        {"lifesteal_percent",TraitEffectKind::LifestealPercent},
        {"reflect_percent",TraitEffectKind::ReflectPercent},
        {"recovery_percent",TraitEffectKind::RecoveryPercent},
        {"free_strike",TraitEffectKind::FreeStrike},
        {"counter_strike",TraitEffectKind::CounterStrike},
        {"combo_strike",TraitEffectKind::ComboStrike},
        {"guard_substitute",TraitEffectKind::GuardSubstitute},
        {"kill_hurry",TraitEffectKind::KillHurry},
        {"physical_defense_percent",TraitEffectKind::PhysicalDefensePercent},
        {"damage_percent",TraitEffectKind::DamagePercent},
        {"owner_hp_at_most_damage",TraitEffectKind::OwnerHpAtMostDamage},
        {"owner_low_hp_damage",TraitEffectKind::OwnerLowHpDamage},
        {"owner_high_hp_damage",TraitEffectKind::OwnerHighHpDamage},
        {"target_low_hp_damage",TraitEffectKind::TargetLowHpDamage},
        {"target_ailment_damage",TraitEffectKind::TargetAilmentDamage},
        {"owner_hp_scaled_damage",TraitEffectKind::OwnerHpScaledDamage},
        {"target_atb_scaled_damage",TraitEffectKind::TargetAtbScaledDamage},
        {"formation_damage",TraitEffectKind::FormationDamage},
        {"elemental_damage",TraitEffectKind::ElementalDamage},
        {"survive_lethal_damage",TraitEffectKind::SurviveLethalDamage},
        {"splash_attack",TraitEffectKind::SplashAttack},
        {"lone_opponent_damage",TraitEffectKind::LoneOpponentDamage},
        {"remaining_hp_damage",TraitEffectKind::RemainingHpDamage},
        {"execute_low_hp_target",TraitEffectKind::ExecuteLowHpTarget},
        {"defense_attack_bonus",TraitEffectKind::DefenseAttackBonus},
        {"defense_reflection",TraitEffectKind::DefenseReflection},
        {"repeat_offensive_tactic",TraitEffectKind::RepeatOffensiveTactic},
        {"ally_health_recovery",TraitEffectKind::AllyHealthRecovery},
        {"tactic_health_recovery",TraitEffectKind::TacticHealthRecovery},
        {"item_recovery",TraitEffectKind::ItemRecovery},{"wound",TraitEffectKind::Wound},
        {"tactic_mp_reduction",TraitEffectKind::TacticMpReduction},
        {"team_active_damage",TraitEffectKind::TeamActiveDamage},
        {"heal_attack_boost",TraitEffectKind::HealAttackBoost},{"item_attack_power",TraitEffectKind::ItemAttackPower},
        {"weaken_next_tactic",TraitEffectKind::WeakenNextTactic},{"exchange_attack_element",TraitEffectKind::ExchangeAttackElement},
        {"initial_atb",TraitEffectKind::InitialAtb},{"drain_atb",TraitEffectKind::DrainAtb},
        {"refund_kill_atb",TraitEffectKind::RefundKillAtb},{"cleanse_on_action_end",TraitEffectKind::CleanseOnActionEnd},
        {"shorten_ailment",TraitEffectKind::ShortenAilment},{"regenerate_on_action_end",TraitEffectKind::RegenerateOnActionEnd},
        {"poison_on_hit",TraitEffectKind::PoisonOnHit},{"drain_special_gauge",TraitEffectKind::DrainSpecialGauge},
        {"prefer_low_hp_target",TraitEffectKind::PreferLowHpTarget},
        {"seal_combat_traits",TraitEffectKind::SealCombatTraits}};
    static const std::map<std::string,DamageFilter> damageFilters{
        {"any_direct",DamageFilter::AnyDirect},{"physical",DamageFilter::Physical},
        {"physical_or_tactic",DamageFilter::PhysicalOrTactic},{"tactic",DamageFilter::Tactic},
        {"normal_attack",DamageFilter::NormalAttack},{"elemental",DamageFilter::Elemental}};
    const auto readEffect=[&](const Json& row){
        TraitEffect definition;
        definition.event=namedValue(row.at("event"),traitEvents);
        const unsigned hpThreshold=row.value("owner_hp_below_percent",0u);
        definition.effect=namedValue(row.at("effect"),traitEffects);
        const int primary=row.value("primary",0),secondary=row.value("secondary",0);
        if(primary<-65535||primary>65535||secondary<-65535||secondary>65535)
            throw std::runtime_error("Battle trait effect parameters out of range");
        definition.primary=primary;
        definition.secondary=secondary;
        const bool damageEvent=definition.event==TraitEvent::DamageDealt||definition.event==TraitEvent::DamageTaken;
        if(row.contains("damage_filter")){
            if(!damageEvent)throw std::runtime_error("Damage filter is only valid on a damage event");
            definition.damageFilter=namedValue(row.at("damage_filter"),damageFilters);
        }
        if(damageEvent&&(primary<-100||primary>100||secondary<0||secondary>100))
            throw std::runtime_error("Damage trait percentage out of range");
        if((definition.effect==TraitEffectKind::PhysicalDefensePercent||
            definition.effect==TraitEffectKind::OwnerHpScaledDamage||definition.effect==TraitEffectKind::TargetAtbScaledDamage||
            definition.effect==TraitEffectKind::FormationDamage||definition.effect==TraitEffectKind::ElementalDamage)
           &&(primary<0||primary>100))throw std::runtime_error("Invalid damage or defense trait rate");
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
            if(definition.effect!=TraitEffectKind::ComboStrike||!row.at("replace_defeated_target").is_boolean())
                throw std::runtime_error("Replacement target option requires a combo strike");
            definition.replaceDefeatedTarget=row.at("replace_defeated_target");
        }
        const unsigned probability=row.value("probability",100u);
        if(row.contains("low_hp_guard_probability")){
            const auto& value=row.at("low_hp_guard_probability");
            if(definition.effect!=TraitEffectKind::GuardSubstitute||!value.is_number_unsigned()||
               value.get<uint64_t>()<1||value.get<uint64_t>()>100||primary<1||primary>100)
                throw std::runtime_error("Invalid low-HP guard chance or threshold");
            definition.lowHpGuardProbability=value.get<uint8_t>();
        }
        if(definition.effect==TraitEffectKind::GuardSubstitute&&(secondary<0||secondary>100))
            throw std::runtime_error("Invalid protector HP threshold");
        if(definition.effect==TraitEffectKind::SplashAttack&&(primary<1||primary>100||secondary<1||secondary>3))
            throw std::runtime_error("Invalid splash power or target count");
        if((definition.effect==TraitEffectKind::RemainingHpDamage||definition.effect==TraitEffectKind::ExecuteLowHpTarget)&&
           (primary<1||primary>100||secondary<1))
            throw std::runtime_error("Invalid remaining HP percentage or strength multiplier");
        if((definition.effect==TraitEffectKind::DefenseAttackBonus||definition.effect==TraitEffectKind::DefenseReflection||
            definition.effect==TraitEffectKind::RepeatOffensiveTactic)&&(primary<1||primary>100))
            throw std::runtime_error("Invalid defense or tactic power rate");
        const unsigned maxUses=row.value("max_uses",0u);
        if(definition.effect==TraitEffectKind::SurviveLethalDamage&&(primary<1||maxUses!=1))
            throw std::runtime_error("Lethal damage protection needs retained HP and exactly one use");
        const unsigned cooldown=row.value("cooldown_steps",0u);
        const int priority=row.value("priority",0);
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
           (primary<1||primary>100||(definition.effect==TraitEffectKind::ExchangeAttackElement&&(secondary<1||secondary>100))))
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
        if(maxUses>255)throw std::runtime_error("Battle trait max_uses out of range");
        if(cooldown>65535)throw std::runtime_error("Battle trait cooldown out of range");
        if(priority<-128||priority>127)throw std::runtime_error("Battle trait priority out of range");
        if(hpThreshold>100)throw std::runtime_error("Battle trait hp threshold out of range");
        definition.ownerHpBelowPercent=uint8_t(hpThreshold);
        definition.probability=uint8_t(probability);
        definition.maxUses=uint8_t(maxUses);
        definition.cooldownSteps=uint16_t(cooldown);
        definition.priority=int8_t(priority);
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
            case TraitEffectKind::CounterStrike:return definition.event==TraitEvent::AttackReceived;
            case TraitEffectKind::GuardSubstitute:return definition.event==TraitEvent::AttackResolving;
            case TraitEffectKind::KillHurry:
            case TraitEffectKind::RefundKillAtb:return definition.event==TraitEvent::EnemyDown;
            case TraitEffectKind::LifestealPercent:return definition.event==TraitEvent::AttackLanded;
            case TraitEffectKind::ReflectPercent:return definition.event==TraitEvent::AttackReceived;
            case TraitEffectKind::RecoveryPercent:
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
            case TraitEffectKind::RemainingHpDamage:
            case TraitEffectKind::DefenseAttackBonus:
            case TraitEffectKind::ExecuteLowHpTarget:return definition.event==TraitEvent::PrimaryAttackSettled;
            case TraitEffectKind::DefenseReflection:return definition.event==TraitEvent::DirectDamageReceived;
            case TraitEffectKind::RepeatOffensiveTactic:return definition.event==TraitEvent::OffensiveTacticLanded;
            case TraitEffectKind::DamagePercent:
            case TraitEffectKind::OwnerLowHpDamage:return damageEvent;
            case TraitEffectKind::FormationDamage:
            case TraitEffectKind::OwnerHighHpDamage:return definition.event==TraitEvent::DamageTaken;
            case TraitEffectKind::OwnerHpAtMostDamage:
            case TraitEffectKind::TargetLowHpDamage:
            case TraitEffectKind::TargetAilmentDamage:
            case TraitEffectKind::OwnerHpScaledDamage:
            case TraitEffectKind::TargetAtbScaledDamage:
            case TraitEffectKind::LoneOpponentDamage:
            case TraitEffectKind::ElementalDamage:return definition.event==TraitEvent::DamageDealt;
            case TraitEffectKind::CappedDefensePierce:
            case TraitEffectKind::CriticalDefensePierce:
            case TraitEffectKind::CriticalChancePoints:
            case TraitEffectKind::CriticalDamagePercent:return definition.event==TraitEvent::AttackResolving;
            case TraitEffectKind::AttackPowerPercent:
            case TraitEffectKind::DefensePiercePercent:
            case TraitEffectKind::FinalDamagePercent:
            case TraitEffectKind::ElementEnchant:
                return definition.event==TraitEvent::ActionStart||definition.event==TraitEvent::AttackResolving;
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
    for(const auto& row:traitData.at("traits")){
        const auto& id=row.at("id");
        if(!id.is_number_unsigned()||id.get<uint64_t>()>UINT16_MAX||id==0)
            throw std::runtime_error("Battle trait id out of range");
        TraitDefinition definition;
        definition.id=id.get<uint16_t>();
        if(trait(definition.id))throw std::runtime_error("Duplicate battle trait ID");
        definition.name=row.value("name",std::string());
        definition.description=row.value("description",std::string());
        const auto bossEffects=row.find("boss_effects");
        if(const auto effects=row.find("effects");effects!=row.end()){
            for(const auto& field:row.items())
                if(field.key()!="id"&&field.key()!="name"&&field.key()!="description"&&
                   field.key()!="effects"&&field.key()!="boss_effects")
                    throw std::runtime_error("Battle trait mixes grouped and top-level effect fields");
            definition.effects=readEffects(*effects);
            if(bossEffects!=row.end())definition.bossEffects=readEffects(*bossEffects);
            if(definition.effects.empty()&&(!definition.bossEffects||definition.bossEffects->empty()))
                throw std::runtime_error("Battle trait needs at least one effect");
        }else{
            if(bossEffects!=row.end())throw std::runtime_error("Boss effects require grouped effects");
            definition.effects.push_back(readEffect(row));
        }
        traits.push_back(std::move(definition));
    }
    auto readTraitBindings=[&](const Json& table,const char* label,unsigned capacity,auto& bindings,auto readBinding){
        using Bindings=typename std::decay_t<decltype(bindings)>::mapped_type;
        for(const auto& entry:table.items()){
            unsigned owner=0;
            try{
                size_t used=0;
                owner=unsigned(std::stoul(entry.key(),&used));
                if(used!=entry.key().size()||owner>65535)throw std::runtime_error("owner out of range");
            }
            catch(const std::exception&){throw std::runtime_error(std::string(label)+" trait binding owner is not numeric");}
            const auto& ids=entry.value();
            Bindings bound;
            if(!ids.is_array()||ids.empty()||ids.size()>capacity)
                throw std::runtime_error(std::string(label)+" trait binding exceeds its capacity or is empty");
            std::set<uint16_t> unique;
            for(const auto& value:ids){
                const auto [id,binding]=readBinding(value);
                if(!unique.insert(id).second)
                    throw std::runtime_error(std::string(label)+" has a duplicate trait binding");
                bound.push_back(binding);
            }
            if(!bindings.emplace(owner,bound).second)
                throw std::runtime_error(std::string(label)+" trait binding duplicates owner "+entry.key());
        }
    };
    auto readTraitId=[&](const Json& value){
        if(!value.is_number_unsigned()||value.get<uint64_t>()>UINT16_MAX||!trait(value.get<unsigned>()))
            throw std::runtime_error("Battle trait binding references an invalid trait ID");
        return value.get<uint16_t>();
    };
    if(const auto categories=traitData.find("enemy_categories");categories!=traitData.end()){
        if(!categories->is_object()||categories->size()!=enemies.size()||traitData.contains("story_special_enemies"))
            throw std::runtime_error("Enemy categories must classify every enemy ID");
        for(auto& definition:enemies){
            const auto& category=categories->at(std::to_string(definition.id));
            if(category=="boss")definition.category=EnemyCategory::Boss;
            else if(category=="story_special"){
                definition.category=EnemyCategory::StorySpecial;
                storySpecialEnemies.insert(definition.id);
            }else if(category!="normal")throw std::runtime_error("Unknown enemy category");
        }
    }
    readTraitBindings(traitData.at("characters"),"character",characterTraitCapacity,characterTraits,[&](const Json& binding){
        const auto id=readTraitId(binding.is_object()?binding.at("id"):binding);
        if(trait(id)->bossEffects)throw std::runtime_error("Character trait cannot have boss effects");
        CharacterTraitBinding entry{id};
        if(binding.is_object()){
            const auto& level=binding.at("min_level");
            if(binding.size()!=2||!level.is_number_unsigned()||level.get<uint64_t>()==0)
                throw std::runtime_error("Invalid character trait unlock level");
            entry.minLevel=level.get<uint64_t>();
        }
        return std::pair{id,entry};
    });
    for(const auto& binding:characterTraits)
        if(!characters.contains(binding.first))
            throw std::runtime_error("Character trait binding references unknown character "+std::to_string(binding.first));
    readTraitBindings(traitData.at("enemies"),"enemy",enemyTraitCapacity,enemyTraits,
                      [&](const Json& value){const auto id=readTraitId(value);return std::pair{id,id};});
    for(const auto& binding:enemyTraits){
        if(!binding.first||binding.first>enemies.size())
            throw std::runtime_error("Enemy trait binding references unknown enemy "+std::to_string(binding.first));
        const auto category=enemy(binding.first).category;
        if(category==EnemyCategory::StorySpecial)
            throw std::runtime_error("Story special enemy cannot have battle traits");
        for(const auto id:binding.second)
            if(trait(id)->effectsFor(category==EnemyCategory::Boss).empty())
                throw std::runtime_error("Enemy trait has no effects for the assigned category");
    }
    if(const auto protectedEnemies=traitData.find("story_special_enemies");protectedEnemies!=traitData.end()){
        if(!protectedEnemies->is_array())throw std::runtime_error("Story special enemies must be an array of IDs");
        for(const auto& id:*protectedEnemies){
            if(!id.is_number_unsigned()||!id.get<uint64_t>()||id.get<uint64_t>()>enemies.size()||
               !storySpecialEnemies.insert(id.get<unsigned>()).second)
                throw std::runtime_error("Unknown or duplicate story special enemy");
        }
    }
}
}
