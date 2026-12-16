#include "tt/rules/combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
unsigned CombatantTraits::consumeAttackBoost(unsigned activeAction){
    if(attackBoost.appliedTo!=activeAction&&attackBoost.remainingAttacks){
        --attackBoost.remainingAttacks;
        attackBoost.appliedTo=activeAction;
    }
    return attackBoost.appliedTo==activeAction?attackBoost.percent:0;
}

void CombatantTraits::applySeal(bool sourceIsAlly,unsigned sourceAction,unsigned targetTurns){
    if(targetTurns&&canBeSealed())seal=Seal{sourceIsAlly,sourceAction,targetTurns};
}

void CombatantTraits::advanceSeal(bool ownAction,bool /*actorIsAlly*/,unsigned /*action*/){
    if(!seal){
        if(ownAction)waitingForRecoveryAction=false;
        return;
    }
    if(ownAction&&--seal->alliedActionsRemaining==0){
        seal.reset();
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
        case Effect::CappedDefensePierce:
        case Effect::CriticalDefensePierce:
        case Effect::CriticalChancePoints:
        case Effect::CriticalDamagePercent:
        case Effect::SharpArrowCritBonus:
        case Effect::DefenseToAttackPercent:
        case Effect::SpeedToAttackPercent:
        case Effect::ChargedSniperShot: return true;
        default:return false;
        }
    }
    return false;
}

std::vector<ReadyEffect> readyEffects(const CombatantTraits& traits,const CombatCatalog& catalog,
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
void forEachTriggerWithId(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                          unsigned slot,TraitEvent event,unsigned elapsed,EffectScope scope,
                          Apply apply,Qualifies qualifies={},Chance chance={},std::optional<unsigned> sourceAction={}){
    auto& traits=state.traitsFor(slot);
    for(const auto& ready:readyEffects(traits,catalog,event,scope)){
        const auto& definition=*ready.effect;
        if(!qualifies(definition))continue;
        auto& activation=traits.effectState(ready.traitId,event,definition.effect);
        if(sourceAction&&activation.lastSourceAction==sourceAction)continue;
        if(definition.maxUses&&activation.uses>=definition.maxUses)continue;
        // Cooldown counts from the first recorded activation, not from frame zero.
        if(definition.cooldownSteps && activation.uses &&
           elapsed - unsigned(activation.lastActivation) < definition.cooldownSteps)
            continue;
        const auto& unit=state.units[slot];
        if(definition.ownerHpBelowPercent){
            const uint64_t maximum=unit.ally?state.party[slot].maxHp:(unit.maxHp?unit.maxHp:catalog.enemy(unit.enemyId).hp);
            if(unit.hp>=combat_arithmetic::percent(maximum,definition.ownerHpBelowPercent))continue;
        }
        constexpr uint32_t hashStep=257;
        const auto rollKey=((uint32_t(ready.traitId)*hashStep+uint32_t(event))*hashStep+
                            uint32_t(definition.effect))*hashStep+slot;
        const auto probability=chance(definition);
        if(!probability||(probability<100&&random.traitChanceIndex(rollKey)>=probability))continue;
        if(activation.uses != UINT32_MAX) ++activation.uses;
        activation.lastActivation=elapsed;
        if(sourceAction)activation.lastSourceAction=sourceAction;
        apply(ready.traitId,definition);
    }
}
template<class Apply,class Qualifies=AllEffects,class Chance=DeclaredChance>
void forEachTrigger(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                    unsigned slot,TraitEvent event,unsigned elapsed,EffectScope scope,
                    Apply apply,Qualifies qualifies={},Chance chance={},std::optional<unsigned> sourceAction={}){
    forEachTriggerWithId(state,catalog,random,slot,event,elapsed,scope,
        [&](uint16_t,const TraitEffect& definition){apply(definition);},
        std::move(qualifies),std::move(chance),sourceAction);
}

void addAttackModifier(DamageModifiers& modifiers,const TraitEffect& definition){
    switch(definition.effect){
    case Effect::CappedDefensePierce:
        modifiers.cappedPiercePercent=uint8_t(definition.primary);
        modifiers.pierceAttackCapPercent=uint8_t(definition.secondary);
        break;
    case Effect::CriticalDefensePierce:
        modifiers.defensePiercePercent =
            uint8_t(std::clamp<int64_t>(modifiers.defensePiercePercent + definition.primary, 0, 100));
        modifiers.criticalPiercePercent = uint8_t(
            std::clamp<int64_t>(modifiers.criticalPiercePercent + definition.secondary - definition.primary, 0, 100));
        break;
    case Effect::CriticalChancePoints:
        modifiers.criticalChancePoints =
            uint8_t(std::min<int64_t>(100, modifiers.criticalChancePoints + definition.primary));
        break;
    case Effect::CriticalDamagePercent:modifiers.criticalDamagePercent+=definition.primary;break;
    default:break;
    }
}

uint64_t maxHp(const CombatSetup& state,const CombatCatalog& catalog,unsigned combatant){
    const auto& unit=state.units[combatant];
    return unit.ally?state.party[combatant].maxHp:(unit.maxHp?unit.maxHp:catalog.enemy(unit.enemyId).hp);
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

bool damageCondition(const CombatSetup& state,const CombatCatalog& catalog,unsigned holder,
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
    case Effect::IntimidateDamage: return state.traitsFor(hit.defender).intimidate() > 0;
    case Effect::SealedTargetDamage: return state.traitsFor(hit.defender).sealed();
    case Effect::MissingHpDamage: return owner.hp < maxHp(state, catalog, holder);
    case Effect::AtbDrainResistance:
    case Effect::SealDurationCap: return false;
    case Effect::ElementalDamage:return matchesDamage(DamageFilter::Elemental,hit);
    case Effect::LoneOpponentDamage:
        return hit.origin!=DamageOrigin::Splash&&TargetPolicy{}.accepts(state,hit.attacker,hit.defender)&&
               TargetPolicy{}.candidates(state,hit.attacker).size()==1;
    default:return true;
    }
}

uint64_t scaleHit(const CombatSetup& state, const CombatCatalog& catalog, unsigned holder, const DamageContext& hit,
                  const TraitEffect& effect, uint64_t amount) {
    using namespace combat_arithmetic;
    switch(effect.effect){
    case Effect::IntimidateDamage:
        return scaled(amount, int(effect.primary * state.traitsFor(hit.defender).intimidate()));
    case Effect::MissingHpDamage: {
        const auto maximum = maxHp(state, catalog, holder);
        const auto missing = maximum > state.units[holder].hp ? maximum - state.units[holder].hp : 0;
        const auto bonus =
            std::min<uint64_t>(uint64_t(effect.secondary), mulDiv(missing, uint64_t(effect.primary), maximum));
        return scaled(amount, int(bonus));
    }
    case Effect::TargetAtbScaledDamage:{
        const unsigned full=CombatClock::fullMeter;
        const auto meter=state.clock.meters[hit.defender];
        return checkedAdd(amount,ratioPercent(amount,unsigned(effect.primary),full-std::min(full,unsigned(meter)),full));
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

void battleStart(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned elapsed,
                 unsigned serial, std::vector<DerivedAction>& strikes,
                 std::vector<std::pair<unsigned, unsigned>>* openingIntimidations) {
    for(unsigned slot = 0; slot < state.units.size(); ++slot) {
        const auto& unit = state.units[slot];
        if(!unit.active || unit.outOfFight()) continue;
        forEachTrigger(state, catalog, random, slot, TraitEvent::BattleStart, elapsed, EffectScope::Any,
                       [&](const TraitEffect& definition) {
                           if(definition.effect == Effect::FreeStrike)
                               strikes.push_back({ StrikeOrigin::Opening, slot, std::nullopt,
                                                   StrikeTargetPolicy::ChooseTarget, 100, serial, std::nullopt });
                           else if(definition.effect == Effect::ApplyIntimidate) {
                               const auto eligible = TargetPolicy{}.candidates(state, slot);
                               if(!eligible.empty()) {
                                   const unsigned pick =
                                       eligible.size() == 1
                                           ? 0
                                           : random.traitChanceIndex(slot * 257u + elapsed) % unsigned(eligible.size());
                                   state.traitsFor(eligible[pick])
                                       .applyIntimidate(uint8_t(definition.primary), uint8_t(definition.secondary));
                                   if(openingIntimidations) openingIntimidations->emplace_back(slot, eligible[pick]);
                               }
                           }
                       });
    }
}

unsigned resolveAttack(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned attacker,
                       unsigned defender, unsigned elapsed, DamageModifiers& modifiers,
                       std::optional<uint16_t>* guardTraitOut, bool activeAttack, uint64_t attackerDefense,
                       uint64_t attackerSpeed) {
    // 1. Resolve guard substitution first so target-dependent attack modifiers inspect the actual defender.
    unsigned result = defender;
    const auto& initialTarget = state.units[defender];
    if(initialTarget.ally != state.units[attacker].ally) {
        const unsigned first = initialTarget.ally ? 0u : 4u;
        for(unsigned i = 0; i < 4; ++i) {
            const unsigned slot = first + i;
            if(slot == attacker || slot == defender) continue;
            const auto& unit = state.units[slot];
            if(!unit.active || unit.unavailable()) continue;
            bool substituted = false;
            forEachTriggerWithId(
                state, catalog, random, slot, TraitEvent::AttackResolving, elapsed, EffectScope::Guard,
                [&](uint16_t traitId, const TraitEffect& definition) {
                    if(definition.effect == Effect::GuardSubstitute) {
                        substituted = true;
                        if(guardTraitOut) *guardTraitOut = traitId;
                    }
                },
                [&](const TraitEffect& effect) {
                    return !substituted && unit.hp > combat_arithmetic::percent(maxHp(state, catalog, slot),
                                                                                unsigned(effect.secondary));
                },
                [&](const TraitEffect& effect) {
                    if(effect.lowHpGuardProbability &&
                       initialTarget.hp <=
                           combat_arithmetic::percent(maxHp(state, catalog, defender), unsigned(effect.primary)))
                        return unsigned(*effect.lowHpGuardProbability);
                    return unsigned(effect.probability);
                });
            if(substituted) {
                result = slot;
                break;
            }
        }
    }

    // 2. Resolve attacker per-strike modifiers against the final defender.
    const uint8_t sharpBefore = state.traitsFor(attacker).sharpArrows();
    const bool defenderSealed = state.traitsFor(result).sealed();
    std::optional<TraitEffect> chargedSniper;
    forEachTrigger(
        state, catalog, random, attacker, TraitEvent::AttackResolving, elapsed, EffectScope::Modifiers,
        [&](const TraitEffect& definition) {
            if(definition.effect == Effect::SharpArrowCritBonus) {
                const unsigned stacks = std::min<unsigned>(sharpBefore, unsigned(definition.secondary));
                modifiers.criticalChancePoints = uint8_t(std::min<int64_t>(
                    100, int64_t(modifiers.criticalChancePoints) + int64_t(stacks) * definition.primary));
                return;
            }
            if(definition.effect == Effect::DefenseToAttackPercent) {
                modifiers.flatAttackBonus =
                    checkedAdd(modifiers.flatAttackBonus,
                               combat_arithmetic::percent(attackerDefense, unsigned(definition.primary)));
                return;
            }
            if(definition.effect == Effect::SpeedToAttackPercent) {
                modifiers.flatAttackBonus = checkedAdd(
                    modifiers.flatAttackBonus, combat_arithmetic::percent(attackerSpeed, unsigned(definition.primary)));
                return;
            }
            if(definition.effect == Effect::ChargedSniperShot) {
                chargedSniper = definition;
                return;
            }
            addAttackModifier(modifiers, definition);
        },
        [&](const TraitEffect& effect) {
            if(effect.effect == Effect::ChargedSniperShot)
                return activeAttack && sharpBefore >= CombatantTraits::maxSharpArrowStacks;
            if(effect.effect == Effect::SpeedToAttackPercent) return effect.secondary ? defenderSealed : activeAttack;
            return true;
        });
    if(chargedSniper) {
        state.traitsFor(attacker).clearSharpArrows();
        modifiers.chargedSniperShot = true;
        modifiers.criticalChancePoints = 100;
        modifiers.defensePiercePercent = uint8_t(
            std::clamp<int64_t>(std::max<int64_t>(modifiers.defensePiercePercent, chargedSniper->primary), 0, 100));
        modifiers.criticalPiercePercent = 0;
        modifiers.criticalDamagePercent += int32_t(chargedSniper->secondary);
    }
    // Intimidate defense pierce (e.g. Zhang Fei Da He: 10% per stack).
    const unsigned intimidateStacks = state.traitsFor(result).intimidate();
    if(intimidateStacks) {
        for(const auto& ready :
            readyEffects(state.traitsFor(attacker), catalog, TraitEvent::DamageDealt, EffectScope::Any)) {
            if(ready.effect->effect == Effect::IntimidateDamage && ready.effect->secondary > 0) {
                const unsigned extra = unsigned(ready.effect->secondary) * intimidateStacks;
                modifiers.defensePiercePercent =
                    uint8_t(std::min<unsigned>(100u, unsigned(modifiers.defensePiercePercent) + extra));
            }
        }
    }
    return result;
}

unsigned resolveSingleTacticGuard(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                  unsigned caster, unsigned defender, unsigned elapsed,
                                  std::optional<uint16_t>* guardTraitOut) {
    const auto& target = state.units[defender];
    if(target.ally == state.units[caster].ally) return defender;
    const unsigned first = target.ally ? 0u : 4u;
    for(unsigned i = 0; i < 4; ++i) {
        const unsigned slot = first + i;
        if(slot == caster || slot == defender) continue;
        const auto& unit = state.units[slot];
        if(!unit.active || unit.unavailable()) continue;
        bool substituted = false;
        forEachTriggerWithId(
            state, catalog, random, slot, TraitEvent::AttackResolving, elapsed, EffectScope::Guard,
            [&](uint16_t traitId, const TraitEffect& definition) {
                if(definition.effect == Effect::GuardSubstitute) {
                    substituted = true;
                    if(guardTraitOut) *guardTraitOut = traitId;
                }
            },
            [&](const TraitEffect& effect) {
                return !substituted && effect.guardSingleTactic &&
                       unit.hp > combat_arithmetic::percent(maxHp(state, catalog, slot), unsigned(effect.secondary));
            },
            [&](const TraitEffect& effect) {
                if(effect.lowHpGuardProbability &&
                   target.hp <= combat_arithmetic::percent(maxHp(state, catalog, defender), unsigned(effect.primary)))
                    return unsigned(*effect.lowHpGuardProbability);
                return unsigned(effect.probability);
            });
        if(substituted) return slot;
    }
    return defender;
}

void onGuardSurvived(CombatSetup& state, const CombatCatalog& catalog, unsigned guardian) {
    const auto& unit = state.units[guardian];
    if(!unit.active || unit.outOfFight()) return;
    for(const auto& ready :
        readyEffects(state.traitsFor(guardian), catalog, TraitEvent::AttackResolving, EffectScope::Guard)) {
        if(ready.effect->effect != Effect::GuardSubstitute) continue;
        if(ready.effect->guardAtbReward) state.clock.adjustMeter(guardian, ready.effect->guardAtbReward);
        if(ready.effect->guardAttackBoost)
            state.traitsFor(guardian).setZhongyongAttackBoost(ready.effect->guardAttackBoost);
    }
}

unsigned adjustAtbDrain(const CombatSetup& state, const CombatCatalog& catalog, unsigned target, unsigned points) {
    if(!points) return 0;
    unsigned resist = 0;
    for(const auto& ready : readyEffects(state.traitsFor(target), catalog, TraitEvent::DamageTaken, EffectScope::Any)) {
        if(ready.effect->effect == Effect::AtbDrainResistance)
            resist = std::min(100u, resist + unsigned(ready.effect->primary));
    }
    return resist ? unsigned(combat_arithmetic::reduced(points, resist)) : points;
}

bool retryAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed){
    bool retry=false;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::AttackMissed,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect==Effect::HitReroll)retry=true;
    });
    return retry;
}

void sealOnNormalHit(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                     unsigned attacker,unsigned defender,unsigned elapsed,unsigned action){
    const auto& source=state.units[attacker];
    const auto& target=state.units[defender];
    if(source.ally==target.ally||!target.active||target.unavailable()||
       (!target.ally&&catalog.storySpecialEnemies.count(target.enemyId)))return;
    auto& traits=state.traitsFor(defender);
    if(!traits.canBeSealed())return;
    unsigned durationCap = 0;
    for(const auto& ready : readyEffects(traits, catalog, TraitEvent::DamageTaken, EffectScope::Any)) {
        if(ready.effect->effect == Effect::SealDurationCap) {
            const unsigned cap = unsigned(ready.effect->primary);
            durationCap = durationCap ? std::min(durationCap, cap) : cap;
        }
    }
    forEachTrigger(
        state, catalog, random, attacker, TraitEvent::NormalAttackHit, elapsed, EffectScope::Any,
        [&](const TraitEffect& effect) {
            unsigned turns = unsigned(effect.primary);
            if(durationCap) turns = std::min(turns, durationCap);
            traits.applySeal(source.ally, action, turns);
        },
        [&](const TraitEffect& effect) { return effect.effect == Effect::SealCombatTraits && traits.canBeSealed(); });
}

void applyIntimidateOnNormalHit(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                unsigned attacker, unsigned defender, unsigned elapsed) {
    const auto& source = state.units[attacker];
    const auto& target = state.units[defender];
    if(source.ally == target.ally || !target.active || target.unavailable()) return;
    forEachTrigger(
        state, catalog, random, attacker, TraitEvent::NormalAttackHit, elapsed, EffectScope::Any,
        [&](const TraitEffect& effect) {
            state.traitsFor(defender).applyIntimidate(uint8_t(effect.primary), uint8_t(effect.secondary));
        },
        [](const TraitEffect& effect) { return effect.effect == Effect::ApplyIntimidate; });
}

void advanceTraitSeals(CombatSetup& state,unsigned actor,unsigned action){
    const bool actorIsAlly=state.units[actor].ally;
    for(unsigned combatant=0;combatant<state.units.size();++combatant)
        state.traitsFor(combatant).advanceSeal(combatant==actor,actorIsAlly,action);
}

unsigned physicalDefenseBonus(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed){
    unsigned percent=0;
    forEachTrigger(state,catalog,random,defender,TraitEvent::PhysicalDefense,elapsed,EffectScope::Any,
                   [&](const TraitEffect& effect){percent+=unsigned(effect.primary);});
    return percent;
}

uint64_t settleDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount,
                      DamageSettlementDetail* detail,uint64_t shadowInitialAmount){
    uint64_t shadowBase=shadowInitialAmount?shadowInitialAmount:amount;
    if(amount&&hit.activeAction&&state.units[hit.attacker].ally!=state.units[hit.defender].ally){
        const bool ally=state.units[hit.attacker].ally;
        unsigned bonus=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto& member=state.units[combatant];
            if(combatant==hit.attacker||member.ally!=ally||!member.active||member.outOfFight())continue;
            for(const auto& ready:readyEffects(state.traitsFor(combatant),catalog,TraitEvent::AllyActiveAttack,EffectScope::Any))
                bonus+=unsigned(ready.effect->primary);
        }
        bonus += state.traitsFor(hit.attacker).consumeAttackBoost(*hit.activeAction);
        if(hit.origin == DamageOrigin::NormalAttack)
            bonus += state.traitsFor(hit.attacker).consumeZhongyongAttackBoost();
        amount = checkedAdd(amount, combat_arithmetic::percent(amount, bonus));
        shadowBase = checkedAdd(shadowBase, combat_arithmetic::percent(shadowBase, bonus));
    }
    const auto apply = [&](unsigned holder, TraitEvent event) {
        forEachTriggerWithId(
            state, catalog, random, holder, event, elapsed, EffectScope::Any,
            [&](uint16_t traitId, const TraitEffect& effect) {
                amount = scaleHit(state, catalog, holder, hit, effect, amount);
                if(effect.effect != Effect::TargetAtbScaledDamage)
                    shadowBase = scaleHit(state, catalog, holder, hit, effect, shadowBase);
                if(detail&&event==TraitEvent::DamageTaken&&!state.units[holder].ally&&
                   effect.effect==Effect::DamagePercent&&effect.maxUses==1)
                    detail->triggeredEnemyTraits.push_back(traitId);
            },
            [&](const TraitEffect& effect) { return amount && damageCondition(state, catalog, holder, hit, effect); });
    };
    if(hit.origin!=DamageOrigin::AdditionalPhysical)apply(hit.attacker,TraitEvent::DamageDealt);
    if(hit.origin==DamageOrigin::Tactic&&hit.activeAction){
        unsigned reduction=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto mark=state.traitsFor(combatant).tacticMark();
            if(mark&&mark->target==hit.attacker)reduction=std::max(reduction,mark->reduction);
        }
        amount=combat_arithmetic::reduced(amount,reduction);
        shadowBase=combat_arithmetic::reduced(shadowBase,reduction);
    }
    apply(hit.defender,TraitEvent::DamageTaken);
    if(amount){
        unsigned vulnerability=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto mark=state.traitsFor(combatant).tacticMark();
            if(mark&&mark->target==hit.defender){
                vulnerability=std::max(vulnerability,mark->damageTakenPercent);
                state.traitsFor(combatant).consumeTacticMarkHit(hit.defender);
            }
        }
        if(vulnerability){
            amount=checkedAdd(amount,combat_arithmetic::percent(amount,vulnerability));
            shadowBase=checkedAdd(shadowBase,combat_arithmetic::percent(shadowBase,vulnerability));
        }
    }
    if(detail){
        detail->finalAmount=amount;
        if(shadowBase<amount){
            detail->traitSplit=true;
            detail->baseAmount=shadowBase;
            detail->traitBonusAmount=amount-shadowBase;
        }else{
            detail->traitSplit=false;
            detail->baseAmount=amount;
            detail->traitBonusAmount=0;
        }
    }
    return amount;
}

uint64_t protectFromLethalDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                 unsigned defender,unsigned elapsed,uint64_t amount,uint16_t* triggeredTraitOut){
    const auto& unit=state.units[defender];
    if(unit.outOfFight()||!unit.hp||amount<unit.hp)return amount;
    forEachTriggerWithId(
        state, catalog, random, defender, TraitEvent::LethalDamage, elapsed, EffectScope::Any,
        [&](uint16_t traitId, const TraitEffect& effect) {
            amount = unit.hp - std::min(unit.hp, uint64_t(effect.primary));
            if(triggeredTraitOut)*triggeredTraitOut=traitId;
        },
        [&](const TraitEffect&) { return amount >= unit.hp; });
    return amount;
}

bool willDetonateIntimidate(const CombatSetup& state, const CombatCatalog& catalog, unsigned attacker,
                            unsigned defender) {
    const auto& source = state.units[attacker];
    const auto& target = state.units[defender];
    if(source.ally == target.ally || !target.active || target.unavailable()) return false;
    bool hasDetonate = false;
    for(const auto& ready :
        readyEffects(state.traitsFor(attacker), catalog, TraitEvent::PrimaryAttackSettled, EffectScope::Any)) {
        if(ready.effect->effect == Effect::IntimidateDetonate) {
            hasDetonate = true;
            break;
        }
    }
    if(!hasDetonate) return false;
    unsigned projected = state.traitsFor(defender).intimidate();
    for(const auto& ready :
        readyEffects(state.traitsFor(attacker), catalog, TraitEvent::NormalAttackHit, EffectScope::Any)) {
        if(ready.effect->effect == Effect::ApplyIntimidate)
            projected =
                std::min<unsigned>(CombatantTraits::maxIntimidateStacks, projected + unsigned(ready.effect->primary));
    }
    return projected >= CombatantTraits::maxIntimidateStacks;
}

uint64_t bonusAfterNormalAttack(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                unsigned attacker, unsigned defender, uint64_t totalStrength, unsigned elapsed) {
    uint64_t damage = 0;
    const auto remaining = state.units[defender].hp;
    forEachTrigger(
        state, catalog, random, attacker, TraitEvent::PrimaryAttackSettled, elapsed, EffectScope::Any,
        [&](const TraitEffect& effect) {
            if(effect.effect == Effect::IntimidateDetonate) {
                state.traitsFor(defender).clearIntimidate();
                const auto amount = combat_arithmetic::percent(remaining, unsigned(effect.primary));
                const auto cap = combat_arithmetic::percent(totalStrength, unsigned(effect.secondary));
                damage = checkedAdd(damage, std::min(amount, cap));
            }
        },
        [&](const TraitEffect& effect) {
            return effect.effect == Effect::IntimidateDetonate && remaining > 0 &&
                   state.traitsFor(defender).intimidate() >= CombatantTraits::maxIntimidateStacks;
        });
    return damage;
}

bool executeAfterNormalAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned defender,uint64_t totalStrength,unsigned elapsed){
    const auto& target=state.units[defender];
    if(target.ally || target.outOfFight() || !target.hp || catalog.storySpecialEnemies.count(target.enemyId))
        return false;
    const bool isBoss = catalog.enemy(target.enemyId).category == EnemyCategory::Boss;
    bool execute=false;
    forEachTrigger(
        state, catalog, random, attacker, TraitEvent::PrimaryAttackSettled, elapsed, EffectScope::Any,
        [&](const TraitEffect&) { execute = true; },
        [&](const TraitEffect& effect) {
            if(effect.effect != Effect::ExecuteThreshold || execute) return false;
            const auto maximum = maxHp(state, catalog, defender);
            if(!isBoss) return target.hp <= combat_arithmetic::percent(maximum, unsigned(effect.primary));
            const auto byHp = combat_arithmetic::percent(maximum, unsigned(effect.secondary));
            const auto multiplier = uint64_t(effect.bossStrengthMultiplier);
            const auto strengthNeeded = target.hp / multiplier + (target.hp % multiplier != 0);
            return target.hp <= byHp && totalStrength >= strengthNeeded;
        });
    return execute;
}

void directDamageCounter(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned defender,
                         unsigned attacker, uint64_t lost, unsigned elapsed, unsigned serial,
                         std::vector<DerivedAction>& strikes) {
    if(!lost || state.units[defender].outOfFight() || state.units[attacker].outOfFight()) return;
    forEachTrigger(
        state, catalog, random, defender, TraitEvent::DirectDamageReceived, elapsed, EffectScope::Any,
        [&](const TraitEffect& definition) {
            strikes.push_back({ StrikeOrigin::Counter, defender, attacker, StrikeTargetPolicy::RequireOriginal,
                                definition.primary ? unsigned(definition.primary) : 100, serial, std::nullopt });
        },
        [](const TraitEffect& effect) { return effect.effect == Effect::CounterStrike; }, DeclaredChance{}, serial);
}

void repeatOffensiveTactic(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                           unsigned caster,unsigned tactic,std::optional<unsigned> target,unsigned elapsed,
                           unsigned sourceAction,std::vector<DerivedAction>& actions,uint16_t* triggeredTraitOut){
    forEachTriggerWithId(state,catalog,random,caster,TraitEvent::OffensiveTacticLanded,elapsed,EffectScope::Any,
        [&](uint16_t traitId,const TraitEffect& effect){
            actions.push_back({StrikeOrigin::FollowUp,caster,target,
                target?StrikeTargetPolicy::ReplaceOriginal:StrikeTargetPolicy::ChooseTarget,
                unsigned(effect.primary),sourceAction,tactic});
            if(triggeredTraitOut)*triggeredTraitOut=traitId;
        });
}

NormalAttackEffects attackLanded(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                 unsigned attacker, unsigned defender, uint64_t lost, StrikeOrigin origin,
                                 unsigned elapsed, unsigned serial, bool critical, bool chargedSniper) {
    NormalAttackEffects result;
    const auto& target = state.units[defender];
    const bool opponent = state.units[attacker].ally != target.ally && !target.unavailable();
    forEachTriggerWithId(
        state, catalog, random, attacker, TraitEvent::AttackLanded, elapsed, EffectScope::Any,
        [&](uint16_t traitId, const TraitEffect& definition) {
            switch(definition.effect) {
            case Effect::LifestealPercent:
                result.lifesteal = checkedAdd(result.lifesteal, combat_arithmetic::percent(lost, definition.primary));
                break;
            case Effect::Wound:
                state.traitsFor(defender).applyWound(uint8_t(definition.primary));
                result.triggeredTraits.push_back(traitId);
                break;
            case Effect::DrainAtb:
            case Effect::ChargedSniperDrainAtb: {
                const unsigned drain = adjustAtbDrain(state, catalog, defender, unsigned(definition.primary));
                if(drain) state.clock.adjustMeter(defender, -int(drain));
                result.triggeredTraits.push_back(traitId);
                break;
            }
            case Effect::GainSharpArrow:
                state.traitsFor(attacker).addSharpArrows(uint8_t(critical ? definition.secondary : definition.primary));
                break;
            case Effect::PoisonOnHit:
                result.attemptPoison = true;
                result.poisonTraitId = traitId;
                break;
            case Effect::DrainSpecialGauge: {
                auto& meter = state.party[defender].recoveryMeter;
                meter = uint8_t(std::max<int64_t>(0, int(meter) - definition.primary));
                result.triggeredTraits.push_back(traitId);
                break;
            }
            case Effect::ComboStrike:
                result.actions.push_back({ StrikeOrigin::FollowUp, attacker, defender,
                                           definition.replaceDefeatedTarget ? StrikeTargetPolicy::ReplaceOriginal
                                                                            : StrikeTargetPolicy::RequireOriginal,
                                           definition.primary ? unsigned(definition.primary) : 100, serial,
                                           std::nullopt });
                result.triggeredTraits.push_back(traitId);
                break;
            case Effect::SplashAttack: {
                auto remaining = unsigned(definition.secondary);
                for(const auto other : TargetPolicy{}.candidates(state, attacker)) {
                    if(other == defender) continue;
                    result.splashes.push_back({ other, unsigned(definition.primary) });
                    if(--remaining == 0) break;
                }
                break;
            }
            default: break;
            }
        },
        [&](const TraitEffect& effect) {
            if(effect.effect == Effect::LifestealPercent) return lost != 0;
            if(effect.effect == Effect::Wound) return lost && opponent;
            if(effect.effect == Effect::DrainAtb) return opponent && origin == StrikeOrigin::ActiveAttack;
            if(effect.effect == Effect::ChargedSniperDrainAtb)
                return opponent && origin == StrikeOrigin::ActiveAttack && chargedSniper;
            if(effect.effect == Effect::GainSharpArrow)
                return opponent && origin == StrikeOrigin::ActiveAttack && !chargedSniper;
            if(effect.effect == Effect::PoisonOnHit) return opponent && !target.ailment.present();
            if(effect.effect == Effect::DrainSpecialGauge)
                return lost && opponent && target.ally && state.party[defender].recoveryMeter;
            if(effect.effect == Effect::SplashAttack) {
                if(origin == StrikeOrigin::Counter || origin == StrikeOrigin::AfterAction ||
                   state.units[attacker].ally == state.units[defender].ally)
                    return false;
                const auto targets = TargetPolicy{}.candidates(state, attacker);
                return std::any_of(targets.begin(), targets.end(), [&](unsigned target) { return target != defender; });
            }
            return effect.effect != Effect::ComboStrike || origin == StrikeOrigin::ActiveAttack;
        });
    return result;
}

void attackReceived(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned defender,
                    unsigned attacker, uint64_t lost, StrikeOrigin origin, unsigned elapsed, unsigned serial,
                    uint64_t& reflected, std::vector<DerivedAction>& strikes,
                    std::vector<uint16_t>* triggeredTraitsOut) {
    forEachTriggerWithId(state,catalog,random,defender,TraitEvent::AttackReceived,elapsed,EffectScope::Any,[&](uint16_t traitId,const TraitEffect& definition){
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
            if(triggeredTraitsOut)triggeredTraitsOut->push_back(traitId);
            break;
        default:break;
        }
    },[&](const TraitEffect& effect){
        if(effect.effect==Effect::ReflectPercent)return lost!=0;
        return effect.effect!=Effect::CounterStrike||origin==StrikeOrigin::ActiveAttack;
    });
}

void recoveryBoost(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   const RecoveryContext& recovery,unsigned elapsed,uint64_t& amount,RecoveryBoostDetail* detail){
    if(!amount||recovery.source==RecoverySource::None){
        if(detail)*detail={amount,amount,0,false};
        return;
    }
    constexpr unsigned allyLowHpRecoveryThresholdPercent=50;
    const uint64_t baseBeforeTraits=amount;
    bool boosted=false;
    const auto& target=state.units[recovery.target];
    const bool health=recovery.resource==RecoveryResource::Health;
    const auto maximum=health?maxHp(state,catalog,recovery.target):0;
    const bool healable=health&&!target.outOfFight()&&target.hp<maximum;
    forEachTrigger(state,catalog,random,recovery.caster,TraitEvent::HealCast,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            unsigned rate=unsigned(effect.primary);
            if(effect.effect==Effect::AllyHealthRecovery&&
               target.hp<=combat_arithmetic::percent(maximum,allyLowHpRecoveryThresholdPercent))
                rate=unsigned(effect.secondary);
            amount=checkedAdd(amount,combat_arithmetic::percent(amount,rate));
            boosted=true;
        },[&](const TraitEffect& effect){
            switch(effect.effect){
            case Effect::AllyHealthRecovery:
                return healable&&recovery.caster!=recovery.target&&state.units[recovery.caster].ally==target.ally;
            case Effect::TacticHealthRecovery:return healable&&recovery.source==RecoverySource::Spell;
            case Effect::ItemRecovery:return recovery.source==RecoverySource::Item;
            default:return false;
            }
        });
    const uint8_t wound=healable?state.traitsFor(recovery.target).woundReduction():0;
    if(healable)amount=combat_arithmetic::reduced(amount,wound);
    if(detail)*detail={amount,baseBeforeTraits,wound,boosted};
}

void healthRecoveryCompleted(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                             const RecoveryContext& recovery,unsigned elapsed,uint64_t restored){
    if(!restored||recovery.source==RecoverySource::None||recovery.resource!=RecoveryResource::Health)return;
    auto& target=state.traitsFor(recovery.target);
    target.clearWound();
    if(recovery.caster==recovery.target||state.units[recovery.caster].ally!=state.units[recovery.target].ally)return;
    forEachTrigger(state,catalog,random,recovery.caster,TraitEvent::EffectiveAllyTreatment,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            target.applyAttackBoost(unsigned(effect.primary),unsigned(effect.secondary));
        });
}

unsigned tacticMpCost(const CombatSetup& state,const CombatCatalog& catalog,unsigned caster,unsigned cost){
    for(const auto& ready:readyEffects(state.traitsFor(caster),catalog,TraitEvent::TacticCost,EffectScope::Any))
        cost=unsigned(combat_arithmetic::reduced(cost,unsigned(ready.effect->primary)));
    return cost;
}

uint64_t itemAttackPower(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned elapsed,uint64_t base,uint64_t intelligence){
    auto power=base;
    forEachTrigger(state,catalog,random,caster,TraitEvent::AttackItemPower,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            power=checkedAdd(power,combat_arithmetic::percent(base,unsigned(effect.primary)));
            power=checkedAdd(power,combat_arithmetic::percent(intelligence,unsigned(effect.secondary)));
        });
    return power;
}

bool markOffensiveTarget(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned target,unsigned elapsed){
    if(state.units[caster].ally==state.units[target].ally||state.units[target].outOfFight())return false;
    bool marked=false;
    forEachTrigger(state,catalog,random,caster,TraitEvent::OffensiveActionHit,elapsed,EffectScope::Any,
        [&](const TraitEffect& effect){
            state.traitsFor(caster).markOpponent(target,unsigned(effect.primary),unsigned(effect.secondary));
            marked=true;
        });
    return marked;
}

void expireTacticMarks(CombatSetup& state,unsigned actor){
    for(unsigned combatant=0;combatant<state.units.size();++combatant)
        state.traitsFor(combatant).clearTacticMarkFor(actor);
}

uint64_t finishElementalTactic(CombatSetup& state,const CombatCatalog& catalog,unsigned caster,
                              unsigned element,uint64_t baseDamage){
    if(!element||!baseDamage)return 0;
    auto& traits=state.traitsFor(caster);
    const auto effects=readyEffects(traits,catalog,TraitEvent::ActionMemory,EffectScope::Any);
    if(effects.empty())return 0;
    const auto bonus=combat_arithmetic::percent(traits.takeStoredNormalDamage(),unsigned(effects.front().effect->secondary));
    traits.storeTactic(ElementalAttackMemory{element,baseDamage});
    return bonus;
}

std::optional<ElementalAttackMemory> finishNormalAttack(CombatSetup& state,const CombatCatalog& catalog,
                                                       unsigned attacker,uint64_t baseDamage){
    if(!baseDamage)return std::nullopt;
    auto& traits=state.traitsFor(attacker);
    const auto effects=readyEffects(traits,catalog,TraitEvent::ActionMemory,EffectScope::Any);
    if(effects.empty())return std::nullopt;
    auto bonus=traits.takeStoredTactic();
    if(bonus)bonus->baseDamage=combat_arithmetic::percent(bonus->baseDamage,unsigned(effects.front().effect->primary));
    traits.storeNormalDamage(baseDamage);
    return bonus;
}

unsigned enemyDown(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned killer,
                   unsigned elapsed, std::vector<unsigned>* intimidatedTargets) {
    unsigned points = 0;
    forEachTrigger(state, catalog, random, killer, TraitEvent::EnemyDown, elapsed, EffectScope::Any,
                   [&](const TraitEffect& definition) {
                       if(definition.effect == Effect::RefundKillAtb)
                           points += unsigned(definition.primary);
                       else if(definition.effect == Effect::ApplyIntimidate) {
                           for(const auto other : TargetPolicy{}.candidates(state, killer)) {
                               state.traitsFor(other).applyIntimidate(uint8_t(definition.primary),
                                                                      uint8_t(definition.secondary));
                               if(intimidatedTargets) intimidatedTargets->push_back(other);
                           }
                       }
                   });
    return points;
}

uint64_t actionEnd(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   unsigned actor,unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes,
                   std::vector<uint16_t>* triggeredTraitsOut){
    auto& unit=state.units[actor];
    if(unit.actionInterrupted())return 0;
    uint64_t restored=0;
    forEachTriggerWithId(state,catalog,random,actor,TraitEvent::ActionEnd,elapsed,EffectScope::Any,[&](uint16_t traitId,const TraitEffect& definition){
        switch(definition.effect){
        case Effect::CleanseOnActionEnd:
            unit.ailment.clear();
            if(triggeredTraitsOut)triggeredTraitsOut->push_back(traitId);
            break;
        case Effect::RegenerateOnActionEnd:
            restored=checkedAdd(restored,combat_arithmetic::percent(maxHp(state,catalog,actor),unsigned(definition.primary)));
            if(triggeredTraitsOut)triggeredTraitsOut->push_back(traitId);
            break;
        case Effect::FreeStrike:
            strikes.push_back({StrikeOrigin::AfterAction,actor,std::nullopt,StrikeTargetPolicy::ChooseTarget,100,serial,std::nullopt});
            break;
        default:break;
        }
    },[&](const TraitEffect& effect){
        if(effect.effect==Effect::ActionChainRecovery||effect.effect==Effect::QimouFollowUp)return false;
        if(effect.effect==Effect::CleanseOnActionEnd)return unit.ailment.present();
        if(effect.effect==Effect::RegenerateOnActionEnd)return unit.hp<maxHp(state,catalog,actor);
        return true;
    });
    if(!restored)return 0;
    const auto maximum=maxHp(state,catalog,actor);
    return std::min(restored,maximum-std::min(unit.hp,maximum));
}

uint64_t qimouFollowUp(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                       unsigned actor,std::optional<unsigned> skill,bool isSpecial,
                       std::optional<unsigned> target,bool hasEligibleTarget,unsigned elapsed,
                       unsigned serial,std::vector<DerivedAction>& strikes){
    auto& unit=state.units[actor];
    if(unit.actionInterrupted() || unit.unavailable() || !unit.hp || !hasEligibleTarget) return 0;
    const uint64_t maximum = maxHp(state, catalog, actor);
    uint64_t hpCost=0;
    bool triggered = false;
    forEachTrigger(
        state, catalog, random, actor, TraitEvent::ActionEnd, elapsed, EffectScope::Any,
        [&](const TraitEffect& definition) {
            if(definition.effect != Effect::QimouFollowUp || triggered) return;
            const bool freeCost = definition.freeCostHpPercent > 0 &&
                                  unit.hp <= combat_arithmetic::percent(maximum, definition.freeCostHpPercent);
            if(!freeCost && unit.hp <= 1) return;
            uint64_t basisHp = 0;
            if(freeCost) {
                basisHp = combat_arithmetic::percent(maximum, unsigned(definition.primary));
            } else {
                const auto rawCost =
                    std::max<uint64_t>(1, combat_arithmetic::percent(unit.hp, unsigned(definition.primary)));
                hpCost = std::min(rawCost, unit.hp - 1);
                unit.hp -= hpCost;
                basisHp = hpCost;
            }
            const uint64_t flatBonus =
                definition.secondary ? combat_arithmetic::percent(basisHp, unsigned(definition.secondary)) : 0;
            const auto policy = target ? (definition.replaceDefeatedTarget ? StrikeTargetPolicy::ReplaceOriginal
                                                                           : StrikeTargetPolicy::RequireOriginal)
                                       : StrikeTargetPolicy::ChooseTarget;
            strikes.push_back(
                { StrikeOrigin::FollowUp, actor, target, policy, 100, serial, skill, isSpecial, true, flatBonus });
            triggered = true;
        },
        [&](const TraitEffect& effect) {
            if(effect.effect != Effect::QimouFollowUp) return false;
            const bool freeCost = effect.freeCostHpPercent > 0 &&
                                  unit.hp <= combat_arithmetic::percent(maximum, effect.freeCostHpPercent);
            return freeCost || unit.hp > 1;
        });
    return hpCost;
}

ActionChainRecoveryResult actionChainRecovery(CombatSetup& state,const CombatCatalog& catalog,
                                              CombatRandom& random,unsigned actor,uint64_t totalDirectDamage,
                                              unsigned elapsed){
    ActionChainRecoveryResult result{};
    auto& unit=state.units[actor];
    if(!totalDirectDamage||unit.unavailable())return result;
    const uint64_t maxH=maxHp(state,catalog,actor);
    const uint64_t maxM=unit.ally?state.party[actor].maxMp:unit.mp;
    forEachTrigger(state,catalog,random,actor,TraitEvent::ActionEnd,elapsed,EffectScope::Any,[&](const TraitEffect& definition){
        if(definition.effect!=Effect::ActionChainRecovery)return;
        bool recoverMp=false;
        if(definition.resourceMode==ChainRecoveryResourceMode::MpOnly){
            recoverMp=true;
        }else if(definition.resourceMode==ChainRecoveryResourceMode::HpFirstThenMp){
            recoverMp=unit.hp>=maxH;
        }
        const uint64_t selectedMax=recoverMp?maxM:maxH;
        const uint64_t current=recoverMp?unit.mp:unit.hp;
        const uint64_t missing=selectedMax>current?selectedMax-current:0;
        if(!missing)return;
        const unsigned rate =
            (recoverMp && definition.secondary) ? unsigned(definition.secondary) : unsigned(definition.primary);
        const auto recovery = combat_arithmetic::percent(totalDirectDamage, rate);
        const auto actual = std::min(recovery, missing);
        if(!actual)return;
        if(recoverMp)result.healMp=checkedAdd(result.healMp,actual);
        else result.healHp=checkedAdd(result.healHp,actual);
    },[&](const TraitEffect& effect){
        return effect.effect==Effect::ActionChainRecovery;
    });
    return result;
}

void adjustOpeningAtb(CombatSetup& state,const CombatCatalog& catalog){
    for(unsigned combatant=0;combatant<state.units.size();++combatant){
        const auto& unit=state.units[combatant];
        if(!unit.active||!unit.hp)continue;
        for(const auto& ready:readyEffects(state.traitsFor(combatant),catalog,TraitEvent::OpeningAtb,EffectScope::Any))
            state.clock.adjustMeter(combatant,ready.effect->primary);
    }
}

unsigned shortenedAilmentDuration(const CombatSetup& state,const CombatCatalog& catalog,
                                  unsigned defender,unsigned turns){
    for(const auto& ready:readyEffects(state.traitsFor(defender),catalog,TraitEvent::AilmentDuration,EffectScope::Any))
        turns=unsigned(combat_arithmetic::percent(turns,100-unsigned(ready.effect->primary)));
    return std::max(1u,turns);
}

std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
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
