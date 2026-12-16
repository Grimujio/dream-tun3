#include "tt/rules/combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
unsigned levelBand(const EffectChanceFormula& formula, uint64_t level) {
    return unsigned(std::min<uint64_t>(level / formula.levelsPerBand, formula.maxLevelBand));
}
unsigned effectChancePercent(const EffectChanceFormula& f,unsigned attackBand,unsigned defenseBand,unsigned penalty){
    const int raw=int(f.basePercent)+(int(attackBand)-int(defenseBand))*int(f.bandStepPercent)-int(penalty)*int(f.penaltyStepPercent);
    return unsigned(std::clamp(raw,int(f.minPercent),int(f.maxPercent)));
}
bool effectHits(const CombatCatalog& catalog,unsigned attackBand,unsigned defenseBand,unsigned penalty,unsigned rollPercent){
    return rollPercent<effectChancePercent(catalog.effectChance,attackBand,defenseBand,penalty);
}
}
bool CombatRules::escapeRoll(uint64_t level, uint64_t opponent, uint8_t penalty, CombatRandom& random) const {
    const auto& formula = catalog->effectChance;
    return effectHits(*catalog, levelBand(formula, level), levelBand(formula, opponent), penalty,
                      random.effectChancePercent());
}
SpellResolution CombatRules::resolveSkill(CombatSetup& state, unsigned casterSlot, unsigned skill,
                                          const std::vector<unsigned>& targets, CombatRandom& random, bool fromItem,
                                          unsigned powerPercent, std::optional<uint64_t> itemPower,
                                          uint64_t flatPowerBonus) const {
    if(casterSlot>=8||!state.units[casterSlot].active)throw std::runtime_error("Inactive spell caster");
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell targets");
    const auto policy=skillTargetPolicy(skill);
    if(policy.shape==TargetShape::Single&&targets.size()!=1)throw std::runtime_error("Single spell target required");
    for(auto slot:targets)
        if(!policy.accepts(state,casterSlot,slot,TargetUse::Resolution))throw std::runtime_error("Invalid spell target for policy");
    const auto& definition=this->skill(skill);const auto operation=definition.operation;
    auto& caster=state.units[casterSlot];SpellResolution result;
    auto character=[&](unsigned slot)->CharacterCombatData&{if(slot>=state.clock.allyCount)throw std::runtime_error("Spell character outside party");return state.party[slot];};
    auto casterLevel=[&](){return caster.ally?character(casterSlot).level:enemy(caster.enemyId).level;};
    auto targetLevel=[&](unsigned slot){const auto& unit=state.units[slot];return unit.ally?character(slot).level:enemy(unit.enemyId).level;};
    if(operation==SkillOperation::Heal||operation==SkillOperation::ElementalDamage){
        std::vector<CombatUnit> units;std::vector<CharacterCombatData> characters;
        for(auto slot:targets){units.push_back(state.units[slot]);if(state.units[slot].ally)characters.push_back(character(slot));}
        auto amounts = spellAmounts(skill, caster, caster.ally ? &character(casterSlot) : nullptr, units, characters,
                                    fromItem, powerPercent, itemPower, flatPowerBonus);
        if(operation==SkillOperation::ElementalDamage&&definition.element)result.baseElementalDamage=amounts.unsplit;
        for(unsigned i=0;i<targets.size();++i)if(amounts.perTarget[i])
            result.changes.push_back({targets[i],amounts.perTarget[i],
                operation==SkillOperation::Heal?CombatChange::HealHp:CombatChange::DamageHp});
        return result;
    }
    if(operation==SkillOperation::Inspect)return result; // Inspect only opens the enemy trait panel.
    if(operation==SkillOperation::Escape){
        result.escaped=canEscape(state.kind);
        if(!result.escaped)result.misses=targets;
        return result;
    }
    if(operation==SkillOperation::Modifier){
        const auto modifier=definition.modifier;
        for(auto slot:targets){auto& unit=state.units[slot];if(unit.outOfFight())continue;
            uint8_t* count=nullptr;
            if(modifier==SkillModifier::AttackBoost)count=&unit.attackBoost;else if(modifier==SkillModifier::AttackWeaken)count=&unit.attackWeaken;
            else if(modifier==SkillModifier::DefenseBoost)count=&unit.defenseBoost;else if(modifier==SkillModifier::DefenseWeaken)count=&unit.defenseWeaken;
            else if(modifier==SkillModifier::Haste)count=&unit.haste;else if(modifier==SkillModifier::Slow)count=&unit.slow;
            if(!count)throw std::runtime_error("Unknown timed statistic");
            *count = 3;
        }
        return result;
    }
    if(operation==SkillOperation::Cure){
        for(auto slot:targets){auto& ailment=state.units[slot].ailment;if(!ailment.present())continue;
            if(!definition.curedStatus||ailment.has(CombatStatus(*definition.curedStatus)))
                ailment.clear();
        }
        return result;
    }
    if(operation==SkillOperation::Revive){
        for(auto slot:targets){auto& unit=state.units[slot];if(!unit.down())continue;
            if(!unit.ally) throw std::runtime_error("Revival only resolves party records");
            unit.revive();state.clock.resume(slot);
            const auto maximum=character(slot).maxHp;
            const auto amount=std::max<uint64_t>(1,definition.fullRevival?maximum:maximum/2);
            result.changes.push_back({slot,amount,CombatChange::HealHp});
        }
        return result;
    }
    if(operation == SkillOperation::DrainHealth || operation == SkillOperation::DrainMana) {
        if(targets.size() != 1) throw std::runtime_error("Drain spell requires one target");
        unsigned slot = targets[0];
        const auto& target = state.units[slot];
        const bool drainHealth = operation == SkillOperation::DrainHealth;
        uint64_t amount = drainHealth ? target.hp : target.mp;
        bool blocked = false;
        if(!target.ally) {
            const auto& immunity = enemy(target.enemyId).effectImmunities;
            const auto& limits = catalog->enemyEffectLimits;
            const auto& limit = drainHealth ? limits.drainHealth : limits.drainMana;
            blocked =
                (drainHealth ? immunity.drainHealth : immunity.drainMana) || (drainHealth && limit && amount > *limit);
        }
        if(blocked || !escapeRoll(casterLevel(), targetLevel(slot), 0, random)) {
            result.misses.push_back(slot);
            return result;
        }
        amount = combat_arithmetic::percent(amount, 30);
        if(!drainHealth) amount = std::min<uint64_t>(amount, 60);
        if(operation == SkillOperation::DrainHealth && target.ally && !caster.ally)
            amount = equipmentDamage(character(slot), target.hp, amount, true);
        result.changes.push_back(
            { casterSlot, amount,
              operation == SkillOperation::DrainHealth ? CombatChange::HealHp : CombatChange::HealMp });
        result.changes.push_back(
            { slot, amount,
              operation == SkillOperation::DrainHealth ? CombatChange::DamageHp : CombatChange::DamageMp });
        return result;
    }
    if(operation == SkillOperation::Assassinate) {
        const auto& formula = catalog->effectChance;
        const auto& limits = catalog->enemyEffectLimits;
        const auto& limit = fromItem ? limits.itemAssassination : limits.assassination;
        for(auto slot : targets) {
            const auto& target = state.units[slot];
            if(target.ally && equipmentImmune(character(slot), operation)) continue;
            if(!target.ally) {
                const auto& immunity = enemy(target.enemyId).effectImmunities;
                if((fromItem ? immunity.itemAssassination : immunity.assassination) || (limit && target.hp > *limit)) {
                    result.misses.push_back(slot);
                    continue;
                }
            }
            // Enemy targets choose an authored attack band. Allied targets use the caster's level band.
            const unsigned attackBand =
                target.ally ? levelBand(formula, casterLevel()) : enemy(target.enemyId).effectBand;
            const unsigned roll = random.effectChancePercent();
            if(!effectHits(*catalog, attackBand, levelBand(formula, targetLevel(slot)), formula.assassinationPenalty,
                           roll)) {
                result.misses.push_back(slot);
                continue;
            }
            result.changes.push_back({ slot, target.hp, CombatChange::DamageHp });
        }
        return result;
    }
    auto rolls=random.statuses();
    for(const auto target:targets)
        if(tryAilment(state,casterSlot,target,operation,rolls)==AilmentAttempt::Missed)
            result.misses.push_back(target);
    return result;
}

AilmentAttempt CombatRules::tryAilment(CombatSetup& state,unsigned caster,unsigned target,SkillOperation operation,
                                              StatusSamples& rolls) const {
    auto& unit=state.units.at(target);
    if(!unit.active||unit.outOfFight()||unit.ailment.present())return AilmentAttempt::Blocked;
    const auto* defender=unit.ally?&state.party.at(target):nullptr;
    if(defender&&equipmentImmune(*defender,operation))return AilmentAttempt::Blocked;
    CombatStatus status=CombatStatus::None;
    unsigned penalty=0;
    if(operation==SkillOperation::Sleep){status=CombatStatus::Sleep;penalty=2;}
    else if(operation==SkillOperation::Blind){status=CombatStatus::Blind;penalty=1;}
    else if(operation==SkillOperation::Poison){status=CombatStatus::Poison;penalty=3;}
    else if(operation==SkillOperation::Confusion){status=CombatStatus::Confusion;penalty=5;}
    else if(operation==SkillOperation::Silence){status=CombatStatus::Silence;}
    else throw std::runtime_error("Skill operation does not apply a combat ailment");
    const auto level=[&](unsigned combatant){
        const auto& actor=state.units.at(combatant);
        return actor.ally?state.party.at(combatant).level:enemy(actor.enemyId).level;
    };
    const auto& formula = catalog->effectChance;
    if(!effectHits(*catalog, levelBand(formula, level(caster)), levelBand(formula, level(target)), penalty,
                   rolls.index(100)))
        return AilmentAttempt::Missed;
    unsigned baseTurns=3+rolls.index(18);
    if(status==CombatStatus::Sleep||status==CombatStatus::Silence)
        baseTurns=std::max(1u,baseTurns/2);
    const auto turns=combat_traits::shortenedAilmentDuration(state,*catalog,target,baseTurns);
    unit.ailment.apply(status, uint8_t(turns), catalog->statusFrames.at(unsigned(status)));
    if(unit.ailment.blocksChoice()){
        unit.guarding=false;
        if(state.clock.ready(target))state.clock.interrupt(target);
    }
    return AilmentAttempt::Applied;
}
}
