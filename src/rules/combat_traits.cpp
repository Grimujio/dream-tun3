#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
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
    for(const auto id:traits.bindings()){
        const auto* definition=catalog.trait(id);
        if(!definition)throw std::runtime_error("Bound battle trait is missing from the catalog: "+std::to_string(id));
        for(const auto& effect:definition->effects)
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
template<class Apply,class Qualifies=AllEffects>
void forEachTrigger(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned slot,TraitEvent event,unsigned elapsed,unsigned depth,EffectScope scope,
                    Apply apply,Qualifies qualifies={}){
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
        // Derived actions never enqueue further strikes; this is a trigger
        // condition, so limited traits and chance rolls stay untouched.
        if(depth&&(definition.effect==Effect::ComboStrike||definition.effect==Effect::CounterStrike||
                   (definition.effect==Effect::FreeStrike&&definition.event==TraitEvent::ActionEnd)))continue;
        auto& activation=traits.effectState(ready.traitId,event,definition.effect);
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
        if(definition.probability<100&&random.traitChanceIndex(rollKey)>=definition.probability)continue;
        activation.uses++;
        activation.lastActivation=elapsed;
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
    const bool physical=hit.origin==DamageOrigin::NormalAttack||hit.origin==DamageOrigin::DerivedAttack;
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
                 unsigned elapsed,unsigned serial,std::vector<DerivedStrike>& strikes){
    for(unsigned slot=0;slot<state.units.size();++slot){
        const auto& unit=state.units[slot];
        if(!unit.active||unit.outOfFight())continue;
        forEachTrigger(state,catalog,random,slot,TraitEvent::BattleStart,elapsed,0,EffectScope::Any,[&](const TraitEffect& definition){
            if(definition.effect==Effect::FreeStrike)
                strikes.push_back({DerivedStrike::Origin::Free,slot,0,0,serial});
        });
    }
}

DamageModifiers actionStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                            unsigned actor,unsigned elapsed){
    DamageModifiers modifiers;
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionStart,elapsed,0,EffectScope::Any,[&](const TraitEffect& definition){
        addAttackModifier(modifiers,definition,state.traitsFor(actor));
    });
    return modifiers;
}

unsigned resolveAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                       unsigned attacker,unsigned defender,unsigned elapsed,DamageModifiers& modifiers){
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackResolving,elapsed,0,EffectScope::Modifiers,[&](const TraitEffect& definition){
        addAttackModifier(modifiers,definition,state.traitsFor(attacker));
    });
    unsigned result=defender;
    const auto& target=state.units[defender];
    const unsigned first=target.ally?0u:4u;
    for(unsigned i=0;i<4;++i){
        const unsigned slot=first+i;
        if(slot==attacker||slot==defender)continue;
        const auto& unit=state.units[slot];
        if(!unit.active||unit.outOfFight())continue;
        bool substituted=false;
        // Guard selection considers only guard traits: neighboring attack
        // modifiers must not be consumed by somebody else's action.
        forEachTrigger(state,catalog,random,slot,TraitEvent::AttackResolving,elapsed,0,EffectScope::Guard,[&](const TraitEffect& definition){
            if(definition.effect==Effect::GuardSubstitute)substituted=true;
        });
        if(substituted){result=slot;break;}
    }
    return result;
}

bool retryAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed){
    bool retry=false;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackMissed,elapsed,0,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::HitReroll)retry=true;
    });
    return retry;
}

unsigned physicalDefenseBonus(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed){
    unsigned percent=0;
    forEachTrigger(state,catalog,random,defender,TraitEvent::PhysicalDefense,elapsed,0,EffectScope::Any,
                   [&](const TraitEffect& effect){percent+=unsigned(effect.primary);});
    return percent;
}

uint64_t settleDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount){
    const auto apply=[&](unsigned holder,TraitEvent event){
        forEachTrigger(state,catalog,random,holder,event,elapsed,0,EffectScope::Any,
            [&](const TraitEffect& effect){amount=scaleHit(state,catalog,holder,hit,effect,amount);},
            [&](const TraitEffect& effect){return amount&&damageCondition(state,catalog,holder,hit,effect);});
    };
    apply(hit.attacker,TraitEvent::DamageDealt);
    apply(hit.defender,TraitEvent::DamageTaken);
    return amount;
}

void attackLanded(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                  unsigned attacker,unsigned defender,uint64_t lost,unsigned depth,unsigned elapsed,unsigned serial,
                  uint64_t& lifesteal,std::vector<DerivedStrike>& strikes){
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackLanded,elapsed,depth,EffectScope::Any,[&](const TraitEffect& definition){
        switch(definition.effect){
        case Effect::LifestealPercent:lifesteal=checkedAdd(lifesteal,combat_arithmetic::percent(lost,definition.primary));break;
        case Effect::ComboStrike:
            strikes.push_back({DerivedStrike::Origin::Combo,attacker,defender,depth+1,serial});
            break;
        default:break;
        }
    });
}

void attackReceived(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,unsigned depth,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedStrike>& strikes){
    forEachTrigger(state,catalog,random,defender,TraitEvent::AttackReceived,elapsed,depth,EffectScope::Any,[&](const TraitEffect& definition){
        switch(definition.effect){
        case Effect::ReflectPercent:reflected=checkedAdd(reflected,combat_arithmetic::percent(lost,definition.primary));break;
        case Effect::CounterStrike:
            strikes.push_back({DerivedStrike::Origin::Counter,defender,attacker,depth+1,serial});
            break;
        default:break;
        }
    });
}

void recoveryBoost(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   unsigned caster,RecoverySource source,unsigned elapsed,uint64_t& amount){
    if(source==RecoverySource::None)return;
    forEachTrigger(state,catalog,random,caster,TraitEvent::HealCast,elapsed,0,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::RecoveryPercent)amount=checkedAdd(amount,combat_arithmetic::percent(amount,definition.primary));
    });
}

bool enemyDown(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned killer,unsigned elapsed){
    bool hurry=false;
    forEachTrigger(state,catalog,random,killer,TraitEvent::EnemyDown,elapsed,0,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::KillHurry)hurry=true;
    });
    return hurry;
}

void actionEnd(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned actor,unsigned depth,unsigned elapsed,unsigned serial,std::vector<DerivedStrike>& strikes){
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionEnd,elapsed,depth,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::FreeStrike)
            strikes.push_back({DerivedStrike::Origin::ActionEnd,actor,0,depth+1,serial});
    });
}
}
}
