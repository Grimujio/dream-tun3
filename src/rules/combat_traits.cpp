#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void CombatantTraits::applySeal(bool sourceIsAlly,unsigned sourceAction,unsigned alliedActions){
    if(alliedActions&&canBeSealed())seal=Seal{sourceIsAlly,sourceAction,alliedActions};
}

void CombatantTraits::advanceSeal(bool ownAction,bool actorIsAlly,unsigned action){
    if(!seal){
        if(ownAction)waitingForRecoveryAction=false;
        return;
    }
    const bool otherAlliedAction=actorIsAlly==seal->sourceIsAlly&&action!=seal->sourceAction;
    if(ownAction||(otherAlliedAction&&--seal->alliedActionsRemaining==0)){
        seal.reset();
        waitingForRecoveryAction=true;
    }
}

namespace combat_traits {
namespace {
using Effect=TraitEffectKind;

struct ReadyEffect {uint16_t traitId;const TraitEffect* effect;};

// Attack-resolving traits are side scoped: modifier traits belong to the
// attacker and guard substitution to a defender-side bystander.
enum class EffectScope : uint8_t {Any,Modifiers,Guard};
bool inScope(const TraitEffect& definition,EffectScope scope){
    switch(scope){
    case EffectScope::Any:return true;
    case EffectScope::Guard:return definition.effect==Effect::GuardSubstitute;
    case EffectScope::Modifiers:
        switch(definition.effect){
        case Effect::AttackPowerPercent:
        case Effect::DefensePiercePercent:
        case Effect::CappedDefensePierce:
        case Effect::CriticalDefensePierce:
        case Effect::CriticalChancePoints:
        case Effect::CriticalDamagePercent:
        case Effect::FinalDamagePercent:
        case Effect::ElementEnchant:return true;
        default:return false;
        }
    }
    return false;
}

std::vector<ReadyEffect> readyEffects(const CombatantTraits& traits,const OriginalCombatCatalog& catalog,
                                     TraitEvent event,EffectScope scope){
    std::vector<ReadyEffect> result;
    if(traits.sealed())return result;
    for(const auto id:traits.bindings()){
        const auto* definition=catalog.trait(id);
        if(!definition)throw std::runtime_error("Bound battle trait is missing from the catalog: "+std::to_string(id));
        for(const auto& effect:definition->effectsFor(traits.usesBossEffects()))
            if(effect.event==event&&inScope(effect,scope))result.push_back({id,&effect});
    }
    std::stable_sort(result.begin(),result.end(),[](const ReadyEffect& a,const ReadyEffect& b){
        return a.effect->priority>b.effect->priority;
    });
    return result;
}

// Evaluates every trait of the unit that is ready for the event and hands the
// definition to the effect applier. Condition checks run before any random
// draw, so units without configured traits never consume randomness.
struct AllEffects {bool operator()(const TraitEffect&) const {return true;}};
struct DeclaredChance {unsigned operator()(const TraitEffect& effect) const {return effect.probability;}};
template<class Apply,class Qualifies=AllEffects,class Chance=DeclaredChance>
void forEachTrigger(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned slot,TraitEvent event,unsigned elapsed,EffectScope scope,
                    Apply apply,Qualifies qualifies={},Chance chance={},std::optional<unsigned> sourceAction={}){
    auto& traits=state.traitsFor(slot);
    for(const auto& ready:readyEffects(traits,catalog,event,scope)){
        const auto& definition=*ready.effect;
        if(!qualifies(definition))continue;
        // Element enchantment only qualifies when this battle has recorded an
        // offensive spell; otherwise the activation is not spent and no chance
        // is rolled.
        if(definition.effect==Effect::ElementEnchant){
            const auto& memory=traits.spellMemory;
            if(!memory.hits||!memory.element)continue;
        }
        auto& activation=traits.effectState(ready.traitId,event,definition.effect);
        if(sourceAction&&activation.lastSourceAction==sourceAction)continue;
        if(definition.maxUses&&activation.uses>=definition.maxUses)continue;
        // Cooldown counts from the first recorded activation, not from frame zero.
        if(definition.cooldownSteps&&activation.uses&&elapsed<activation.lastActivation+definition.cooldownSteps)continue;
        const auto& unit=state.units[slot];
        if(definition.ownerHpBelowPercent){
            const uint64_t maximum=unit.ally?state.party[slot].maxHp:catalog.enemy(unit.enemyId).hp;
            if(unit.hp>=combat_arithmetic::percent(maximum,definition.ownerHpBelowPercent))continue;
        }
        constexpr uint32_t hashStep=257;
        const auto rollKey=((uint32_t(ready.traitId)*hashStep+uint32_t(event))*hashStep+
                            uint32_t(definition.effect))*hashStep+slot;
        const auto probability=chance(definition);
        if(!probability||(probability<100&&random.traitChanceIndex(rollKey)>=probability))continue;
        activation.uses++;
        activation.lastActivation=elapsed;
        if(sourceAction)activation.lastSourceAction=sourceAction;
        apply(definition);
    }
}

void addAttackModifier(DamageModifiers& modifiers,const TraitEffect& definition,const CombatantTraits& state){
    switch(definition.effect){
    case Effect::AttackPowerPercent:modifiers.powerPercent+=definition.primary;break;
    case Effect::DefensePiercePercent:
        modifiers.defensePiercePercent=uint8_t(std::clamp(modifiers.defensePiercePercent+definition.primary,0,100));break;
    case Effect::CappedDefensePierce:
        modifiers.cappedPiercePercent=uint8_t(definition.primary);
        modifiers.pierceAttackCapPercent=uint8_t(definition.secondary);
        break;
    case Effect::CriticalDefensePierce:
        modifiers.defensePiercePercent=uint8_t(std::clamp(modifiers.defensePiercePercent+definition.primary,0,100));
        modifiers.criticalPiercePercent=uint8_t(std::clamp(modifiers.criticalPiercePercent+definition.secondary-definition.primary,0,100));
        break;
    case Effect::CriticalChancePoints:
        modifiers.criticalChancePoints=uint8_t(std::min(100,modifiers.criticalChancePoints+definition.primary));break;
    case Effect::CriticalDamagePercent:modifiers.criticalDamagePercent+=definition.primary;break;
    case Effect::FinalDamagePercent:modifiers.finalPercent+=definition.primary;break;
    case Effect::ElementEnchant:{
        const auto& memory=state.spellMemory;
        modifiers.bonusElement=uint8_t(memory.element);
        modifiers.bonusElementPercent=definition.primary;
        break;
    }
    default:break;
    }
}

uint64_t maxHp(const CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned combatant){
    const auto& unit=state.units[combatant];
    return unit.ally?state.party[combatant].maxHp:catalog.enemy(unit.enemyId).hp;
}

bool matchesDamage(DamageFilter filter,const DamageContext& hit){
    const bool physical=hit.origin==DamageOrigin::NormalAttack||hit.origin==DamageOrigin::DerivedAttack||
                        hit.origin==DamageOrigin::Splash||hit.origin==DamageOrigin::AdditionalPhysical;
    switch(filter){
    case DamageFilter::AnyDirect:return true;
    case DamageFilter::Physical:return physical;
    case DamageFilter::PhysicalOrTactic:return physical||hit.origin==DamageOrigin::Tactic;
    case DamageFilter::Tactic:return hit.origin==DamageOrigin::Tactic;
    case DamageFilter::NormalAttack:return hit.origin==DamageOrigin::NormalAttack;
    case DamageFilter::Elemental:
        return hit.element&&(hit.origin==DamageOrigin::Tactic||hit.origin==DamageOrigin::ElementalFollowup);
    }
    return false;
}

bool damageCondition(const CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned holder,
                     const DamageContext& hit,const TraitEffect& effect){
    if(!matchesDamage(effect.damageFilter,hit))return false;
    const auto& owner=state.units[holder];
    const auto threshold=[&](unsigned combatant){
        return combat_arithmetic::percent(maxHp(state,catalog,combatant),unsigned(effect.secondary));
    };
    switch(effect.effect){
    case Effect::OwnerHpAtMostDamage:return owner.hp<=threshold(holder);
    case Effect::OwnerHighHpDamage:return owner.hp>threshold(holder);
    case Effect::OwnerLowHpDamage:{
        const auto limit=threshold(holder);
        return owner.hp<limit||(owner.hp==limit&&(maxHp(state,catalog,holder)%100)*unsigned(effect.secondary)%100!=0);
    }
    case Effect::TargetLowHpDamage:return state.units[hit.defender].hp<=threshold(hit.defender);
    case Effect::TargetAilmentDamage:return state.units[hit.defender].ailment.present();
    case Effect::ElementalDamage:return matchesDamage(DamageFilter::Elemental,hit);
    case Effect::LoneOpponentDamage:
        return hit.origin!=DamageOrigin::Splash&&TargetPolicy{}.accepts(state,hit.attacker,hit.defender)&&
               TargetPolicy{}.candidates(state,hit.attacker).size()==1;
    default:return true;
    }
}

uint64_t scaleHit(const CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned holder,
                  const DamageContext& hit,const TraitEffect& effect,uint64_t amount){
    using namespace combat_arithmetic;
    switch(effect.effect){
    case Effect::OwnerHpScaledDamage:
        return checkedAdd(amount,ratioPercent(amount,unsigned(effect.primary),state.units[holder].hp,maxHp(state,catalog,holder)));
    case Effect::TargetAtbScaledDamage:{
        const auto meter=state.clock.meters[hit.defender];
        return checkedAdd(amount,ratioPercent(amount,unsigned(effect.primary),33u-std::min(33u,unsigned(meter)),33));
    }
    case Effect::FormationDamage:{
        unsigned companions=0;
        const bool side=state.units[holder].ally;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto& unit=state.units[combatant];
            if(combatant!=holder&&unit.ally==side&&unit.active&&!unit.outOfFight())++companions;
        }
        return reduced(amount,std::min(unsigned(effect.primary)*companions,unsigned(effect.secondary)));
    }
    case Effect::ElementalDamage:return scaled(amount,effect.primary+(hit.weakness?effect.secondary:0));
    default:return scaled(amount,effect.primary);
    }
}
}

void recordSpell(CombatSetup& state,unsigned caster,const SkillDefinition& skill,const SpellResolution& result){
    if(skill.operation!=SkillOperation::ElementalDamage)return;
    auto& memory=state.traitsFor(caster).spellMemory;
    memory.element=skill.element;
    memory.targets={};memory.damage={};memory.hits=0;
    for(const auto& event:result.changes)
        if(event.kind==CombatChange::DamageHp&&memory.hits<4){
            memory.targets[memory.hits]=uint8_t(event.target);
            memory.damage[memory.hits]=event.amount;
            ++memory.hits;
        }
}

void battleStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes){
    for(unsigned slot=0;slot<state.units.size();++slot){
        const auto& unit=state.units[slot];
        if(!unit.active||unit.outOfFight())continue;
        forEachTrigger(state,catalog,random,slot,TraitEvent::BattleStart,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
            if(definition.effect==Effect::FreeStrike)
                strikes.push_back({StrikeOrigin::Opening,slot,std::nullopt,StrikeTargetPolicy::ChooseTarget,100,serial,std::nullopt});
        });
    }
}

DamageModifiers actionStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                            unsigned actor,unsigned elapsed){
    DamageModifiers modifiers;
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionStart,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        addAttackModifier(modifiers,definition,state.traitsFor(actor));
    });
    return modifiers;
}

unsigned resolveAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                       unsigned attacker,unsigned defender,unsigned elapsed,DamageModifiers& modifiers){
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackResolving,elapsed,EffectScope::Modifiers,[&](const TraitEffect& definition){
        addAttackModifier(modifiers,definition,state.traitsFor(attacker));
    });
    unsigned result=defender;
    const auto& target=state.units[defender];
    if(target.ally==state.units[attacker].ally)return result;
    const unsigned first=target.ally?0u:4u;
    for(unsigned i=0;i<4;++i){
        const unsigned slot=first+i;
        if(slot==attacker||slot==defender)continue;
        const auto& unit=state.units[slot];
        if(!unit.active||unit.unavailable())continue;
        bool substituted=false;
        // Guard selection considers only guard traits: neighboring attack
        // modifiers must not be consumed by somebody else's action.
        forEachTrigger(state,catalog,random,slot,TraitEvent::AttackResolving,elapsed,EffectScope::Guard,[&](const TraitEffect& definition){
            if(definition.effect==Effect::GuardSubstitute)substituted=true;
        },[&](const TraitEffect& effect){
            return !substituted&&unit.hp>combat_arithmetic::percent(maxHp(state,catalog,slot),unsigned(effect.secondary));
        },[&](const TraitEffect& effect){
            if(effect.lowHpGuardProbability&&
               target.hp<=combat_arithmetic::percent(maxHp(state,catalog,defender),unsigned(effect.primary)))
                return unsigned(*effect.lowHpGuardProbability);
            return unsigned(effect.probability);
        });
        if(substituted){result=slot;break;}
    }
    return result;
}

bool retryAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed){
    bool retry=false;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackMissed,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::HitReroll)retry=true;
    });
    return retry;
}

void sealOnNormalHit(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                     unsigned attacker,unsigned defender,unsigned elapsed,unsigned action){
    const auto& source=state.units[attacker];
    const auto& target=state.units[defender];
    if(source.ally==target.ally||!target.active||target.unavailable()||
       (!target.ally&&catalog.storySpecialEnemies.count(target.enemyId)))return;
    auto& traits=state.traitsFor(defender);
    if(!traits.canBeSealed())return;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::NormalAttackHit,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){traits.applySeal(source.ally,action,unsigned(effect.primary));},
        [&](const TraitEffect&){return traits.canBeSealed();});
}

void advanceTraitSeals(CombatSetup& state,unsigned actor,unsigned action){
    const bool actorIsAlly=state.units[actor].ally;
    for(unsigned combatant=0;combatant<state.units.size();++combatant)
        state.traitsFor(combatant).advanceSeal(combatant==actor,actorIsAlly,action);
}

unsigned physicalDefenseBonus(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed){
    unsigned percent=0;
    forEachTrigger(state,catalog,random,defender,TraitEvent::PhysicalDefense,elapsed,EffectScope::Any,
                   [&](const TraitEffect& effect){percent+=unsigned(effect.primary);});
    return percent;
}

uint64_t settleDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount){
    if(amount&&hit.activeAction&&state.units[hit.attacker].ally!=state.units[hit.defender].ally){
        const bool ally=state.units[hit.attacker].ally;
        unsigned bonus=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto& member=state.units[combatant];
            if(combatant==hit.attacker||member.ally!=ally||!member.active||member.outOfFight())continue;
            for(const auto& ready:readyEffects(state.traitsFor(combatant),catalog,TraitEvent::AllyActiveAttack,EffectScope::Any))
                bonus+=unsigned(ready.effect->primary);
        }
        auto& boost=state.traitsFor(hit.attacker).attackBoost;
        if(boost.appliedTo!=hit.activeAction&&boost.remainingAttacks){
            --boost.remainingAttacks;
            boost.appliedTo=hit.activeAction;
        }
        if(boost.appliedTo==hit.activeAction)bonus+=boost.percent;
        amount=checkedAdd(amount,combat_arithmetic::percent(amount,bonus));
    }
    const auto apply=[&](unsigned holder,TraitEvent event){
        forEachTrigger(state,catalog,random,holder,event,elapsed,EffectScope::Any,
            [&](const TraitEffect& effect){amount=scaleHit(state,catalog,holder,hit,effect,amount);},
            [&](const TraitEffect& effect){return amount&&damageCondition(state,catalog,holder,hit,effect);});
    };
    if(hit.origin!=DamageOrigin::AdditionalPhysical)apply(hit.attacker,TraitEvent::DamageDealt);
    if(hit.origin==DamageOrigin::Tactic&&hit.activeAction){
        unsigned reduction=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto& mark=state.traitsFor(combatant).markedOpponent;
            if(mark&&mark->target==hit.attacker)reduction=std::max(reduction,mark->reduction);
        }
        amount=combat_arithmetic::reduced(amount,reduction);
    }
    apply(hit.defender,TraitEvent::DamageTaken);
    return amount;
}

uint64_t protectFromLethalDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                 unsigned defender,unsigned elapsed,uint64_t amount){
    const auto& unit=state.units[defender];
    if(unit.outOfFight()||!unit.hp||amount<unit.hp)return amount;
    forEachTrigger(state,catalog,random,defender,TraitEvent::LethalDamage,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            amount=unit.hp-std::min<uint64_t>(unit.hp,unsigned(effect.primary));
        },[&](const TraitEffect&){return amount>=unit.hp;});
    return amount;
}

uint64_t bonusAfterNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                unsigned attacker,unsigned defender,uint64_t totalStrength,uint64_t totalDefense,unsigned elapsed){
    uint64_t damage=0;
    const auto remaining=state.units[defender].hp;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::PrimaryAttackSettled,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            if(effect.effect==Effect::DefenseAttackBonus){
                damage=checkedAdd(damage,combat_arithmetic::percent(totalDefense,unsigned(effect.primary)));
                return;
            }
            const auto amount=combat_arithmetic::percent(remaining,unsigned(effect.primary));
            const auto multiplier=unsigned(effect.secondary);
            const auto cap=totalStrength>amount/multiplier?amount:totalStrength*multiplier;
            damage=checkedAdd(damage,std::min(amount,cap));
        },[](const TraitEffect& effect){
            return effect.effect==Effect::RemainingHpDamage||effect.effect==Effect::DefenseAttackBonus;
        });
    return damage;
}

bool executeAfterNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned defender,uint64_t totalStrength,unsigned elapsed){
    const auto& target=state.units[defender];
    if(target.ally||target.outOfFight()||catalog.storySpecialEnemies.count(target.enemyId))return false;
    bool execute=false;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::PrimaryAttackSettled,elapsed,EffectScope::Any,
        [&](const TraitEffect&){execute=true;},[&](const TraitEffect& effect){
            if(effect.effect!=Effect::ExecuteLowHpTarget||execute)return false;
            const auto byHp=combat_arithmetic::percent(maxHp(state,catalog,defender),unsigned(effect.primary));
            const auto multiplier=unsigned(effect.secondary);
            const auto strengthNeeded=target.hp/multiplier+(target.hp%multiplier!=0);
            return target.hp&&target.hp<=byHp&&totalStrength>=strengthNeeded;
        });
    return execute;
}

uint64_t defenseReflection(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                           unsigned defender,uint64_t totalDefense,unsigned elapsed,unsigned sourceAction){
    uint64_t reflected=0;
    forEachTrigger(state,catalog,random,defender,TraitEvent::DirectDamageReceived,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            reflected=checkedAdd(reflected,combat_arithmetic::percent(totalDefense,unsigned(effect.primary)));
        },AllEffects{},DeclaredChance{},sourceAction);
    return reflected;
}

void repeatOffensiveTactic(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                           unsigned caster,unsigned tactic,std::optional<unsigned> target,unsigned elapsed,
                           unsigned sourceAction,std::vector<DerivedAction>& actions){
    forEachTrigger(state,catalog,random,caster,TraitEvent::OffensiveTacticLanded,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            actions.push_back({StrikeOrigin::FollowUp,caster,target,
                target?StrikeTargetPolicy::ReplaceOriginal:StrikeTargetPolicy::ChooseTarget,
                unsigned(effect.primary),sourceAction,tactic});
        });
}

NormalAttackEffects attackLanded(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                 unsigned attacker,unsigned defender,uint64_t lost,StrikeOrigin origin,
                                 unsigned elapsed,unsigned serial){
    NormalAttackEffects result;
    const auto& target=state.units[defender];
    const bool opponent=state.units[attacker].ally!=target.ally&&!target.unavailable();
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackLanded,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        switch(definition.effect){
        case Effect::LifestealPercent:
            result.lifesteal=checkedAdd(result.lifesteal,combat_arithmetic::percent(lost,definition.primary));break;
        case Effect::Wound:
            state.traitsFor(defender).nextHealthRecoveryReduction=uint8_t(definition.primary);
            break;
        case Effect::DrainAtb:state.clock.adjustMeter(defender,-definition.primary);break;
        case Effect::PoisonOnHit:result.attemptPoison=true;break;
        case Effect::DrainSpecialGauge:{
            auto& meter=state.party[defender].recoveryMeter;
            meter=uint8_t(std::max(0,int(meter)-definition.primary));
            break;
        }
        case Effect::ComboStrike:
            result.actions.push_back({StrikeOrigin::FollowUp,attacker,defender,
                definition.replaceDefeatedTarget?StrikeTargetPolicy::ReplaceOriginal:StrikeTargetPolicy::RequireOriginal,
                definition.primary?unsigned(definition.primary):100,serial,std::nullopt});
            break;
        case Effect::SplashAttack:{
            auto remaining=unsigned(definition.secondary);
            for(const auto other:TargetPolicy{}.candidates(state,attacker)){
                if(other==defender)continue;
                result.splashes.push_back({other,unsigned(definition.primary)});
                if(--remaining==0)break;
            }
            break;
        }
        default:break;
        }
    },[&](const TraitEffect& effect){
        if(effect.effect==Effect::LifestealPercent)return lost!=0;
        if(effect.effect==Effect::Wound)return lost&&opponent;
        if(effect.effect==Effect::DrainAtb)return opponent;
        if(effect.effect==Effect::PoisonOnHit)return opponent&&!target.ailment.present();
        if(effect.effect==Effect::DrainSpecialGauge)return lost&&opponent&&target.ally&&state.party[defender].recoveryMeter;
        if(effect.effect==Effect::SplashAttack){
            if(origin==StrikeOrigin::Counter||origin==StrikeOrigin::AfterAction||
               state.units[attacker].ally==state.units[defender].ally)return false;
            const auto targets=TargetPolicy{}.candidates(state,attacker);
            return std::any_of(targets.begin(),targets.end(),[&](unsigned target){return target!=defender;});
        }
        return effect.effect!=Effect::ComboStrike||origin==StrikeOrigin::ActiveAttack;
    });
    return result;
}

void attackReceived(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,StrikeOrigin origin,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedAction>& strikes){
    forEachTrigger(state,catalog,random,defender,TraitEvent::AttackReceived,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        switch(definition.effect){
        case Effect::ReflectPercent:{
            auto amount=combat_arithmetic::percent(lost,definition.primary);
            if(definition.secondary){
                const auto cap=combat_arithmetic::percent(maxHp(state,catalog,attacker),definition.secondary);
                amount=std::min(amount,cap);
            }
            reflected=checkedAdd(reflected,amount);
            break;
        }
        case Effect::CounterStrike:
            strikes.push_back({StrikeOrigin::Counter,defender,attacker,StrikeTargetPolicy::RequireOriginal,
                definition.primary?unsigned(definition.primary):100,serial,std::nullopt});
            break;
        default:break;
        }
    },[&](const TraitEffect& effect){
        if(effect.effect==Effect::ReflectPercent)return lost!=0;
        return effect.effect!=Effect::CounterStrike||origin==StrikeOrigin::ActiveAttack;
    });
}

void recoveryBoost(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   const RecoveryContext& recovery,unsigned elapsed,uint64_t& amount){
    if(!amount||recovery.source==RecoverySource::None)return;
    const auto& target=state.units[recovery.target];
    const bool health=recovery.resource==RecoveryResource::Health;
    const auto maximum=health?maxHp(state,catalog,recovery.target):0;
    const bool healable=health&&!target.outOfFight()&&target.hp<maximum;
    forEachTrigger(state,catalog,random,recovery.caster,TraitEvent::HealCast,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            unsigned rate=unsigned(effect.primary);
            if(effect.effect==Effect::AllyHealthRecovery&&target.hp<=combat_arithmetic::percent(maximum,50))
                rate=unsigned(effect.secondary);
            amount=checkedAdd(amount,combat_arithmetic::percent(amount,rate));
        },[&](const TraitEffect& effect){
            switch(effect.effect){
            case Effect::RecoveryPercent:return true;
            case Effect::AllyHealthRecovery:
                return healable&&recovery.caster!=recovery.target&&state.units[recovery.caster].ally==target.ally;
            case Effect::TacticHealthRecovery:return healable&&recovery.source==RecoverySource::Spell;
            case Effect::ItemRecovery:return recovery.source==RecoverySource::Item;
            default:return false;
            }
        });
    if(healable)amount=combat_arithmetic::reduced(amount,state.traitsFor(recovery.target).nextHealthRecoveryReduction);
}

void healthRecoveryCompleted(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                             const RecoveryContext& recovery,unsigned elapsed,uint64_t restored){
    if(!restored||recovery.source==RecoverySource::None||recovery.resource!=RecoveryResource::Health)return;
    auto& target=state.traitsFor(recovery.target);
    target.nextHealthRecoveryReduction=0;
    if(recovery.caster==recovery.target||state.units[recovery.caster].ally!=state.units[recovery.target].ally)return;
    forEachTrigger(state,catalog,random,recovery.caster,TraitEvent::EffectiveAllyTreatment,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            target.attackBoost={unsigned(effect.primary),unsigned(effect.secondary),std::nullopt};
        });
}

unsigned tacticMpCost(const CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned caster,unsigned cost){
    for(const auto& ready:readyEffects(state.traitsFor(caster),catalog,TraitEvent::TacticCost,EffectScope::Any))
        cost=unsigned(combat_arithmetic::reduced(cost,unsigned(ready.effect->primary)));
    return cost;
}

uint64_t itemAttackPower(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned elapsed,uint64_t base,uint64_t intelligence){
    auto power=base;
    forEachTrigger(state,catalog,random,caster,TraitEvent::AttackItemPower,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            power=checkedAdd(power,combat_arithmetic::percent(base,unsigned(effect.primary)));
            power=checkedAdd(power,combat_arithmetic::percent(intelligence,unsigned(effect.secondary)));
        });
    return power;
}

void markOffensiveTarget(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned target,unsigned elapsed){
    if(state.units[caster].ally==state.units[target].ally||state.units[target].outOfFight())return;
    forEachTrigger(state,catalog,random,caster,TraitEvent::OffensiveActionHit,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            state.traitsFor(caster).markedOpponent=CombatantTraits::TacticMark{target,unsigned(effect.primary)};
        });
}

void expireTacticMarks(CombatSetup& state,unsigned actor){
    for(unsigned combatant=0;combatant<state.units.size();++combatant){
        auto& mark=state.traitsFor(combatant).markedOpponent;
        if(mark&&mark->target==actor)mark.reset();
    }
}

uint64_t finishElementalTactic(CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned caster,
                              unsigned element,uint64_t baseDamage){
    if(!element||!baseDamage)return 0;
    auto& traits=state.traitsFor(caster);
    const auto effects=readyEffects(traits,catalog,TraitEvent::ActionMemory,EffectScope::Any);
    if(effects.empty())return 0;
    const auto bonus=combat_arithmetic::percent(traits.storedNormalDamage,unsigned(effects.front().effect->secondary));
    traits.storedNormalDamage=0;
    traits.storedTactic=ElementalAttackMemory{element,baseDamage};
    return bonus;
}

std::optional<ElementalAttackMemory> finishNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,
                                                       unsigned attacker,uint64_t baseDamage){
    if(!baseDamage)return std::nullopt;
    auto& traits=state.traitsFor(attacker);
    const auto effects=readyEffects(traits,catalog,TraitEvent::ActionMemory,EffectScope::Any);
    if(effects.empty())return std::nullopt;
    auto bonus=traits.storedTactic;
    if(bonus)bonus->baseDamage=combat_arithmetic::percent(bonus->baseDamage,unsigned(effects.front().effect->primary));
    traits.storedNormalDamage=baseDamage;
    traits.storedTactic.reset();
    return bonus;
}

AtbReward enemyDown(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned killer,unsigned elapsed){
    AtbReward reward;
    forEachTrigger(state,catalog,random,killer,TraitEvent::EnemyDown,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::KillHurry)reward.hurry=true;
        if(definition.effect==Effect::RefundKillAtb)reward.points+=unsigned(definition.primary);
    });
    return reward;
}

uint64_t actionEnd(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   unsigned actor,unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes){
    auto& unit=state.units[actor];
    if(unit.actionInterrupted())return 0;
    uint64_t restored=0;
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionEnd,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        switch(definition.effect){
        case Effect::CleanseOnActionEnd:unit.ailment.clear();break;
        case Effect::RegenerateOnActionEnd:
            restored=checkedAdd(restored,combat_arithmetic::percent(maxHp(state,catalog,actor),unsigned(definition.primary)));
            break;
        case Effect::FreeStrike:
            strikes.push_back({StrikeOrigin::AfterAction,actor,std::nullopt,StrikeTargetPolicy::ChooseTarget,100,serial,std::nullopt});
            break;
        default:break;
        }
    },[&](const TraitEffect& effect){
        if(effect.effect==Effect::CleanseOnActionEnd)return unit.ailment.present();
        if(effect.effect==Effect::RegenerateOnActionEnd)return unit.hp<maxHp(state,catalog,actor);
        return true;
    });
    if(!restored)return 0;
    const auto maximum=maxHp(state,catalog,actor);
    return std::min(restored,maximum-std::min(unit.hp,maximum));
}

void adjustOpeningAtb(CombatSetup& state,const OriginalCombatCatalog& catalog){
    for(unsigned combatant=0;combatant<state.units.size();++combatant){
        const auto& unit=state.units[combatant];
        if(!unit.active||!unit.hp)continue;
        for(const auto& ready:readyEffects(state.traitsFor(combatant),catalog,TraitEvent::OpeningAtb,EffectScope::Any))
            state.clock.adjustMeter(combatant,ready.effect->primary);
    }
}

unsigned shortenedAilmentDuration(const CombatSetup& state,const OriginalCombatCatalog& catalog,
                                  unsigned defender,unsigned turns){
    for(const auto& ready:readyEffects(state.traitsFor(defender),catalog,TraitEvent::AilmentDuration,EffectScope::Any))
        turns=unsigned(combat_arithmetic::percent(turns,100-unsigned(ready.effect->primary)));
    return std::max(1u,turns);
}

std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                            unsigned attacker,unsigned elapsed,const std::vector<unsigned>& eligible){
    std::vector<unsigned> preferred;
    std::vector<unsigned> matching;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::EnemyAttackTarget,elapsed,EffectScope::Any,
        [&](const TraitEffect&){preferred=std::move(matching);},[&](const TraitEffect& effect){
            if(!preferred.empty())return false;
            matching.clear();
            for(const auto target:eligible){
                const auto maximum=maxHp(state,catalog,target);
                const auto rate=unsigned(effect.primary);
                const auto limit=combat_arithmetic::percent(maximum,rate);
                const auto hp=state.units[target].hp;
                if(hp<limit||(hp==limit&&(maximum%100)*rate%100!=0))matching.push_back(target);
            }
            return !matching.empty();
        });
    return preferred;
}
}
}
