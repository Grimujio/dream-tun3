#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace combat_traits {
namespace {
using Effect=TraitEffectKind;

struct ReadyTrait {const TraitDefinition* definition=nullptr;TraitSlotState* slot=nullptr;};

// Attack-resolving traits are side scoped: modifier traits belong to the
// attacker and guard substitution to a defender-side bystander.
enum class EffectScope : uint8_t {Any,Modifiers,Guard};
bool inScope(const TraitDefinition& definition,EffectScope scope){
    switch(scope){
    case EffectScope::Any:return true;
    case EffectScope::Guard:return definition.effect==Effect::GuardSubstitute;
    case EffectScope::Modifiers:
        return definition.effect==Effect::AttackPowerPercent||definition.effect==Effect::DefensePiercePercent||
               definition.effect==Effect::FinalDamagePercent||definition.effect==Effect::ElementEnchant;
    }
    return false;
}

// The unit's configured traits in settlement order: descending priority, ties
// keep the configuration slot order.
std::vector<ReadyTrait> readyTraits(CombatSetup& state,unsigned slot,const OriginalCombatCatalog& catalog){
    std::vector<ReadyTrait> result;
    for(unsigned i=0;i<state.unitTraits[slot].size();++i){
        const unsigned id=state.unitTraits[slot][i];
        if(!id)continue;
        const auto* definition=catalog.trait(id);
        if(!definition)throw std::runtime_error("Bound battle trait is missing from the catalog: "+std::to_string(id));
        result.push_back({definition,&state.traitState[slot].slots[i]});
    }
    std::stable_sort(result.begin(),result.end(),[](const ReadyTrait& a,const ReadyTrait& b){
        return a.definition->priority>b.definition->priority;
    });
    return result;
}

// Evaluates every trait of the unit that is ready for the event and hands the
// definition to the effect applier. Condition checks run before any random
// draw, so units without configured traits never consume randomness.
template<class Apply>
void forEachTrigger(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned slot,TraitEvent event,unsigned elapsed,unsigned depth,EffectScope scope,
                    Apply apply){
    if(!state.unitTraits[slot][0]&&!state.unitTraits[slot][1])return;
    for(const auto& ready:readyTraits(state,slot,catalog)){
        const auto& definition=*ready.definition;
        if(definition.event!=event)continue;
        if(!inScope(definition,scope))continue;
        // Element enchantment only qualifies when this battle has recorded an
        // offensive spell; otherwise the activation is not spent and no chance
        // is rolled.
        if(definition.effect==Effect::ElementEnchant){
            const auto& memory=state.traitState[slot].spellMemory;
            if(!memory.hits||!memory.element)continue;
        }
        // Derived actions never enqueue further strikes; this is a trigger
        // condition, so limited traits and chance rolls stay untouched.
        if(depth&&(definition.effect==Effect::ComboStrike||definition.effect==Effect::CounterStrike||
                   (definition.effect==Effect::FreeStrike&&definition.event==TraitEvent::ActionEnd)))continue;
        if(definition.maxUses&&ready.slot->uses>=definition.maxUses)continue;
        // Cooldown counts from the first recorded activation, not from frame zero.
        if(definition.cooldownSteps&&ready.slot->uses&&elapsed<ready.slot->lastActivation+definition.cooldownSteps)continue;
        const auto& unit=state.units[slot];
        if(definition.ownerHpBelowPercent){
            const uint64_t maximum=unit.ally?state.party[slot].maxHp:catalog.enemy(unit.enemyId).hp;
            if(unit.hp>=combat_arithmetic::percent(maximum,definition.ownerHpBelowPercent))continue;
        }
        if(definition.probability<100&&random.traitChanceIndex()>=definition.probability)continue;
        ready.slot->uses++;
        ready.slot->lastActivation=elapsed;
        apply(definition);
    }
}
}

void recordSpell(CombatSetup& state,unsigned caster,const SkillDefinition& skill,const SpellResolution& result){
    if(skill.operation!=SkillOperation::ElementalDamage)return;
    auto& memory=state.traitState.at(caster).spellMemory;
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
        forEachTrigger(state,catalog,random,slot,TraitEvent::BattleStart,elapsed,0,EffectScope::Any,[&](const TraitDefinition& definition){
            if(definition.effect==Effect::FreeStrike)
                strikes.push_back({DerivedStrike::Origin::Free,slot,0,0,serial});
        });
    }
}

DamageModifiers actionStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                            unsigned actor,unsigned elapsed){
    DamageModifiers modifiers;
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionStart,elapsed,0,EffectScope::Any,[&](const TraitDefinition& definition){
        switch(definition.effect){
        case Effect::AttackPowerPercent:modifiers.powerPercent=modifiers.powerPercent+definition.primary;break;
        case Effect::DefensePiercePercent:
            modifiers.defensePiercePercent=uint8_t(std::min(100,modifiers.defensePiercePercent+definition.primary));break;
        case Effect::FinalDamagePercent:modifiers.finalPercent=modifiers.finalPercent+definition.primary;break;
        case Effect::ElementEnchant:{
            const auto& memory=state.traitState[actor].spellMemory;
            if(memory.hits&&memory.element){
                modifiers.bonusElement=uint8_t(memory.element);
                modifiers.bonusElementPercent=definition.primary;
            }
            break;
        }
        default:break;
        }
    });
    return modifiers;
}

unsigned resolveAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                       unsigned attacker,unsigned defender,unsigned elapsed,DamageModifiers& modifiers){
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackResolving,elapsed,0,EffectScope::Modifiers,[&](const TraitDefinition& definition){
        switch(definition.effect){
        case Effect::AttackPowerPercent:modifiers.powerPercent=modifiers.powerPercent+definition.primary;break;
        case Effect::DefensePiercePercent:
            modifiers.defensePiercePercent=uint8_t(std::min(100,modifiers.defensePiercePercent+definition.primary));break;
        case Effect::FinalDamagePercent:modifiers.finalPercent=modifiers.finalPercent+definition.primary;break;
        case Effect::ElementEnchant:{
            const auto& memory=state.traitState[attacker].spellMemory;
            if(memory.hits&&memory.element){
                modifiers.bonusElement=uint8_t(memory.element);
                modifiers.bonusElementPercent=definition.primary;
            }
            break;
        }
        default:break;
        }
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
        forEachTrigger(state,catalog,random,slot,TraitEvent::AttackResolving,elapsed,0,EffectScope::Guard,[&](const TraitDefinition& definition){
            if(definition.effect==Effect::GuardSubstitute)substituted=true;
        });
        if(substituted){result=slot;break;}
    }
    return result;
}

void attackLanded(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                  unsigned attacker,unsigned defender,uint64_t lost,unsigned depth,unsigned elapsed,unsigned serial,
                  uint64_t& lifesteal,std::vector<DerivedStrike>& strikes){
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackLanded,elapsed,depth,EffectScope::Any,[&](const TraitDefinition& definition){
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
    forEachTrigger(state,catalog,random,defender,TraitEvent::AttackReceived,elapsed,depth,EffectScope::Any,[&](const TraitDefinition& definition){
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
    forEachTrigger(state,catalog,random,caster,TraitEvent::HealCast,elapsed,0,EffectScope::Any,[&](const TraitDefinition& definition){
        if(definition.effect==Effect::RecoveryPercent)amount=checkedAdd(amount,combat_arithmetic::percent(amount,definition.primary));
    });
}

bool enemyDown(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned killer,unsigned elapsed){
    bool hurry=false;
    forEachTrigger(state,catalog,random,killer,TraitEvent::EnemyDown,elapsed,0,EffectScope::Any,[&](const TraitDefinition& definition){
        if(definition.effect==Effect::KillHurry)hurry=true;
    });
    return hurry;
}

void actionEnd(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned actor,unsigned depth,unsigned elapsed,unsigned serial,std::vector<DerivedStrike>& strikes){
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionEnd,elapsed,depth,EffectScope::Any,[&](const TraitDefinition& definition){
        if(definition.effect==Effect::FreeStrike)
            strikes.push_back({DerivedStrike::Origin::ActionEnd,actor,0,depth+1,serial});
    });
}
}
}
