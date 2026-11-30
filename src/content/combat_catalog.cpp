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
SkillDefinition readSkill(const Json& row){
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
    skill.id=row.at("id");skill.mpCost=row.at("mp_cost");
    skill.visual=row.value("presentation_skill",skill.id);
    skill.operation=namedValue(row.at("operation"),operations);
    if(skill.operation==SkillOperation::Heal)skill.healingPower=row.at("power");
    if(skill.operation==SkillOperation::ElementalDamage){
        skill.offensivePower=row.at("power");skill.element=row.at("element");
    }
    if(skill.operation==SkillOperation::Modifier)skill.modifier=namedValue(row.at("modifier"),modifiers);
    const bool ally=skill.operation==SkillOperation::Heal||skill.operation==SkillOperation::Revive||
        skill.operation==SkillOperation::Cure||skill.operation==SkillOperation::Escape||
        skill.modifier==SkillModifier::AttackBoost||skill.modifier==SkillModifier::DefenseBoost||skill.modifier==SkillModifier::Haste;
    const bool group=row.at("all_targets");
    skill.targets={ally?TargetSide::Ally:TargetSide::Opponent,group?TargetShape::Group:TargetShape::Single,
        skill.operation==SkillOperation::Revive?TargetLife::Down:TargetLife::Living,
        ally||group?DepartedTarget::Reject:DepartedTarget::KeepSelected};
    if(row.contains("cured_status"))skill.curedStatus=row.at("cured_status").get<unsigned>();
    skill.fullRevival=row.value("full_revival",false);
    return skill;
}
EnemyDefinition readEnemy(const Json& row){
    static const std::map<std::string,unsigned> elements{
        {"none",0},{"ice",1},{"earth",2},{"thunder",3},{"wind",4},{"fire",5}
    };
    const auto& ai=row.at("ai");
    EnemyAiWeights weights{ai.at("attack"),ai.at("wait"),ai.at("escape"),ai.at("cast")};
    return {row.at("id"),row.at("hp"),row.at("mp"),row.at("attack"),row.at("defense"),
            row.at("intelligence"),row.at("speed"),row.at("level"),namedValue(row.at("element"),elements),
            row.at("hit_rate"),row.at("critical_rate"),row.at("gold_reward"),row.at("xp_reward"),
            weights,row.at("skills").get<std::vector<unsigned>>()};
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
    result.attack=row.at("attack");result.defense=row.at("defense");
    result.intelligence=row.at("intelligence");result.speed=row.at("speed");
    result.hitRate=row.at("hit_rate");result.criticalRate=row.at("critical_rate");
    result.element=row.at("element");result.periodReduction=row.at("period_reduction");
    if(row.contains("passive")){
        const auto& passive=row.at("passive");
        result.passive=namedValue(passive.at("id"),passives);result.rate=passive.at("percent");
    }
    return result;
}
std::optional<BattleItemDefinition> readBattleItem(const Json& row,const std::vector<SkillDefinition>& skills){
    if(!row.contains("use"))return std::nullopt;
    const auto& use=row.at("use");
    const auto& kind=use.at("kind").get_ref<const std::string&>();
    BattleItemDefinition item;
    if(kind=="restore"){
        if(!use.value("battle",false))return std::nullopt;
        const unsigned hp=use.value("hp",0u),mp=use.value("mp",0u);
        if(hp&&mp){item.operation=BattleItemOperation::HealBoth;item.amount=hp;}
        else if(hp){item.operation=BattleItemOperation::HealHealth;item.amount=hp;}
        else if(mp){item.operation=BattleItemOperation::HealMana;item.amount=mp;}
        else return std::nullopt;
        item.targets.side=TargetSide::Ally;
        item.targets.shape=use.at("all_targets").get<bool>()?TargetShape::Group:TargetShape::Single;
        return item;
    }
    if(kind=="skill"||kind=="revive_full"){
        item.operation=kind=="revive_full"?BattleItemOperation::ReviveFull:BattleItemOperation::Skill;
        item.skill=use.at("skill").get<unsigned>();
        item.targets=skills.at(item.skill).targets;
        return item;
    }
    return std::nullopt;
}
}
OriginalCombatCatalog::OriginalCombatCatalog(const Content& content):characters(OriginalCharacterCatalog::fromContent(content)){
    const ResourceBundle resources(content);
    resourceIdentity=resources.identity();
    const auto skillsDoc=resources.json("skills.json");
    if(skillsDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled skills schema");
    unsigned maxSkillId=0;
    for(const auto& row:skillsDoc.at("skills"))maxSkillId=std::max(maxSkillId,row.at("id").get<unsigned>());
    skills.resize(maxSkillId+1);
    for(unsigned i=0;i<=maxSkillId;++i)skills[i].id=i;
    for(const auto& row:skillsDoc.at("skills")){
        auto parsed=readSkill(row);
        skills.at(parsed.id)=std::move(parsed);
    }
    const auto enemiesDoc=resources.json("enemies.json");
    if(enemiesDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled enemies schema");
    for(const auto& row:enemiesDoc.at("enemies"))enemies.push_back(readEnemy(row));
    const auto itemsDoc=resources.json("items.json");
    if(itemsDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled items schema");
    for(const auto& row:itemsDoc.at("items")){
        const unsigned id=row.at("id").get<unsigned>();
        const auto& type=row.at("type").get_ref<const std::string&>();
        if(type=="medicine"||type=="tool"){
            if(auto battleItem=readBattleItem(row,skills))items.emplace(id,*battleItem);
        }else{
            equipment.emplace(id,readEquipment(row));
        }
    }
    const auto encountersDoc=resources.json("encounters.json");
    if(encountersDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled encounters schema");
    for(const auto& enc:encountersDoc.at("encounters")){
        const unsigned kind=enc.at("kind").get<unsigned>();
        battleMusic.push_back(readMusicId(enc.at("music")));
        escapeAllowed.push_back(enc.at("can_escape").get<bool>()?1u:0u);
        formationChoices.push_back(enc.at("choice_count").get<unsigned>());
        for(const auto& row:enc.at("formations")){
            EnemyFormation formation{kind,row.at("choice"),{}};
            for(const auto& member:row.at("members")){
                formation.members.push_back({member.at("enemy"),member.at("y"),member.at("x"),member.at("load_art").get<bool>()});
            }
            formationIndex.emplace(std::make_pair(formation.kind,formation.choice),formations.size());
            formations.push_back(std::move(formation));
        }
    }
    for(const auto& entry:encountersDoc.at("map_encounters").items())
        mapKinds.emplace(unsigned(std::stoul(entry.key())),entry.value().get<unsigned>());
    const auto rulesDoc=resources.json("combat_rules.json");
    if(rulesDoc.at("schema")!=1)throw std::runtime_error("Invalid compiled combat rules schema");
    using Row=std::vector<unsigned>;
    using Table=std::vector<Row>;
    const auto& acc=rulesDoc.at("accuracy");
    const auto& atb=rulesDoc.at("atb");
    accuracy={acc.at("party_level_hit_rates"),acc.at("enemy_level_hit_rates"),
        acc.at("level_thresholds"),atb.at("speed_thresholds"),atb.at("periods")};
    static const std::array<const char*,5> elemOrder{"ice","earth","thunder","wind","fire"};
    const auto& matchup=rulesDoc.at("element_matchup");
    elementalDefense.resize(5,Row(5,0));
    for(unsigned d=0;d<5;++d)
        for(unsigned a=0;a<5;++a)
            elementalDefense[d][a]=matchup.at(elemOrder[d]).at(elemOrder[a]).get<unsigned>();
    enemyRecoveryLevels=atb.at("enemy_reset_level_thresholds").get<Row>();
    recoveryRows=atb.at("enemy_reset_rows").get<Table>();
    const auto& rec=rulesDoc.at("recovery");
    recoveryLevels=rec.at("level_thresholds").get<Row>();
    recoveryDivisors=rec.at("divisors").get<Row>();
    const auto& ec=rulesDoc.at("effect_chance");
    effectChance={ec.at("base_percent"),ec.at("band_step_percent"),ec.at("penalty_step_percent"),
                  ec.at("min_percent"),ec.at("max_percent")};
    static const std::array<const char*,5> statusOrder{"sleep","blind","poison","confusion","silence"};
    const auto& sf=rulesDoc.at("status_frames");
    statusFrames.clear();
    for(const char* name:statusOrder)statusFrames.push_back(sf.at(name).get<unsigned>());
    const auto traitData=resources.json("battle_traits.json");
    if(traitData.at("schema")!=1)throw std::runtime_error("Invalid battle trait schema");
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
    static const std::map<std::string,TraitEffectKind> traitEffects{
        {"capped_defense_pierce",TraitEffectKind::CappedDefensePierce},
        {"critical_defense_pierce",TraitEffectKind::CriticalDefensePierce},
        {"hit_reroll",TraitEffectKind::HitReroll},
        {"critical_chance_points",TraitEffectKind::CriticalChancePoints},
        {"critical_damage_percent",TraitEffectKind::CriticalDamagePercent},
        {"lifesteal_percent",TraitEffectKind::LifestealPercent},
        {"reflect_percent",TraitEffectKind::ReflectPercent},
        {"free_strike",TraitEffectKind::FreeStrike},
        {"counter_strike",TraitEffectKind::CounterStrike},
        {"combo_strike",TraitEffectKind::ComboStrike},
        {"guard_substitute",TraitEffectKind::GuardSubstitute},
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
    if(traitData.contains("story_special_enemies"))
        throw std::runtime_error("Battle traits must classify enemies with enemy_categories");
    if(const auto categories=traitData.find("enemy_categories");categories!=traitData.end()){
        if(!categories->is_object()||categories->size()!=enemies.size())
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
        if(!binding.is_object()||binding.size()!=2)
            throw std::runtime_error("Character trait binding must be an object with id and min_level");
        const auto id=readTraitId(binding.at("id"));
        if(trait(id)->bossEffects)throw std::runtime_error("Character trait cannot have boss effects");
        const auto& level=binding.at("min_level");
        if(!level.is_number_unsigned()||level.get<uint64_t>()==0)
            throw std::runtime_error("Invalid character trait unlock level");
        return std::pair{id,CharacterTraitBinding{id,level.get<uint64_t>()}};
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
}
}
