#include "tt/rules/combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
unsigned levelBand(uint64_t level){
    return unsigned(std::min<uint64_t>(level,99)/10);
}
unsigned effectChancePercent(const EffectChanceFormula& f,unsigned attackBand,unsigned defenseBand,unsigned penalty){
    const int raw=int(f.basePercent)+(int(attackBand)-int(defenseBand))*int(f.bandStepPercent)-int(penalty)*int(f.penaltyStepPercent);
    return unsigned(std::clamp(raw,int(f.minPercent),int(f.maxPercent)));
}
bool effectHits(const OriginalCombatCatalog& catalog,unsigned attackBand,unsigned defenseBand,unsigned penalty,unsigned rollPercent){
    return rollPercent<effectChancePercent(catalog.effectChance,attackBand,defenseBand,penalty);
}
}
bool OriginalCombatRules::escapeRoll(uint64_t level, uint64_t opponent, uint8_t penalty, CombatRandom& random) const {
    return effectHits(*catalog,levelBand(level),levelBand(opponent),penalty,random.effectChancePercent());
}
SpellResolution OriginalCombatRules::resolveSkill(CombatSetup& state, unsigned casterSlot, unsigned skill,
                                                  const std::vector<unsigned>& targets, CombatRandom& random,
                                                  bool fromItem, unsigned powerPercent,
                                                  std::optional<uint64_t> itemPower) const {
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
    auto wears=[&](unsigned slot,unsigned id){if(!state.units[slot].ally)return false;const auto& c=character(slot);return c.equipment[4]==id||c.equipment[5]==id;};
    if(operation==SkillOperation::Heal||operation==SkillOperation::ElementalDamage){
        std::vector<CombatUnit> units;std::vector<CharacterCombatData> characters;
        for(auto slot:targets){units.push_back(state.units[slot]);if(state.units[slot].ally)characters.push_back(character(slot));}
        auto amounts=spellAmounts(skill,caster,caster.ally?&character(casterSlot):nullptr,units,characters,fromItem,
                                  powerPercent,itemPower);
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
            if(!*count)*count=3;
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
            if(!unit.ally)throw std::runtime_error("Original revival only resolves party records");
            unit.revive();state.clock.resume(slot);
            const auto maximum=character(slot).maxHp;
            const auto amount=std::max<uint64_t>(1,definition.fullRevival?maximum:maximum/2);
            result.changes.push_back({slot,amount,CombatChange::HealHp});
        }
        return result;
    }
    if(operation==SkillOperation::DrainHealth||operation==SkillOperation::DrainMana){
        if(targets.size()!=1)throw std::runtime_error("Drain spell requires one target");
        unsigned slot=targets[0];const auto& target=state.units[slot];
        uint64_t amount=operation==SkillOperation::DrainHealth?target.hp:target.mp;
        if((!target.ally&&amount>999)||!escapeRoll(casterLevel(),targetLevel(slot),0,random)){result.misses.push_back(slot);return result;}
        amount=combat_arithmetic::percent(amount,30);
        if(operation==SkillOperation::DrainHealth&&target.ally&&!caster.ally)amount=equipmentDamage(character(slot),target.hp,amount,true);
        result.changes.push_back({casterSlot,amount,operation==SkillOperation::DrainHealth?CombatChange::HealHp:CombatChange::HealMp});
        result.changes.push_back({slot,amount,operation==SkillOperation::DrainHealth?CombatChange::DamageHp:CombatChange::DamageMp});
        return result;
    }
    if(operation==SkillOperation::Assassinate){
        for(auto slot:targets){const auto& target=state.units[slot];
            if(target.ally&&equipmentImmune(character(slot),operation))continue;
            if((target.ally&&wears(slot,347))||(!target.ally&&target.hp>999)){result.misses.push_back(slot);continue;}
            // Against enemies, the authored source behavior selects the
            // chance column by enemy ID band. Target level selects the row.
            const unsigned attackBand=target.ally?levelBand(casterLevel()):target.enemyId/10;
            const unsigned roll=random.effectChancePercent();
            if(!effectHits(*catalog,attackBand,levelBand(targetLevel(slot)),7,roll)){result.misses.push_back(slot);continue;}
            result.changes.push_back({slot,target.hp,CombatChange::DamageHp});
        }
        return result;
    }
    auto rolls=random.statuses();
    for(const auto target:targets)
        if(tryAilment(state,casterSlot,target,operation,rolls)==AilmentAttempt::Missed)
            result.misses.push_back(target);
    return result;
}

AilmentAttempt OriginalCombatRules::tryAilment(CombatSetup& state,unsigned caster,unsigned target,SkillOperation operation,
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
    const auto wears=[&](unsigned id){
        return defender&&(defender->equipment[4]==id||defender->equipment[5]==id);
    };
    const auto level=[&](unsigned combatant){
        const auto& actor=state.units.at(combatant);
        return actor.ally?state.party.at(combatant).level:enemy(actor.enemyId).level;
    };
    if(wears(349)||(status==CombatStatus::Sleep&&wears(352))||
       (status==CombatStatus::Confusion&&wears(351))||
       !effectHits(*catalog,levelBand(level(caster)),levelBand(level(target)),penalty,rolls.index(100)))
        return AilmentAttempt::Missed;
    unsigned baseTurns=3+rolls.index(18);
    if(status==CombatStatus::Sleep||status==CombatStatus::Silence)
        baseTurns=std::max(1u,baseTurns/2);
    const auto turns=combat_traits::shortenedAilmentDuration(state,*catalog,target,baseTurns);
    unit.ailment.apply(status,uint8_t(turns),uint16_t(catalog->statusFrames.at(unsigned(status))));
    if(unit.ailment.blocksChoice()){
        unit.guarding=false;
        if(state.clock.ready(target))state.clock.interrupt(target);
    }
    return AilmentAttempt::Applied;
}
}
