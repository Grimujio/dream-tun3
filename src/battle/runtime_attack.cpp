#include "tt/battle/battle.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void BattleRuntime::prepareAttack(unsigned actor) {
    auto& unit = state.units[actor];
    const auto& attack = std::get<BattleAttack>(active->action);
    scratch = {};
    auto samples = random.attack();
    bool confused = unit.ailment.has(CombatStatus::Confusion);
    unsigned target;
    TargetPolicy attackTargets;
    if(confused) attackTargets.side = TargetSide::Ally;
    if(performing && attack.target && attackTargets.accepts(state, actor, *attack.target)) {
        target = *attack.target;
    } else if(unit.ally && !confused) {
        const auto selected = selectTarget(actor, attackTargets, attack.target);
        if(!selected) return;
        target = *selected;
        if(!performing) menuMemory[actor].targetSlot = target;
    } else {
        auto eligible = attackTargets.candidates(state, actor);
        if(eligible.empty()) return;
        if(!unit.ally && !confused) {
            auto preferred =
                combat_traits::preferredEnemyTargets(state, rules.definitions(), random, actor, elapsed, eligible);
            if(!preferred.empty()) eligible = std::move(preferred);
        }
        target = eligible[samples.targetIndex(unsigned(eligible.size()), confused)];
    }
    // Trait hook at the attack resolution stage: per-strike modifiers plus
    // guard substitution on the defender side, before any power is computed.
    DamageModifiers resolved = actionModifiers;
    std::optional<uint16_t> guardTrait;
    const unsigned substituted =
        combat_traits::resolveAttack(state, rules.definitions(), random, actor, target, elapsed, resolved, &guardTrait,
                                     !performing, combatantDefense(actor), combatantSpeed(actor));
    actionModifiers = resolved;
    attackOriginalTarget = target;
    attackGuarded = substituted != target;
    attackRetriedAfterMiss = playingRetryArrow = false;
    retriedScratch = {};
    attackWillDetonate = false;
    const auto& defender = state.units[substituted];
    const auto checkAttack = [&](CombatRandom::Attack attempt) {
        if(unit.ally)
            rules.partyPower(state.party[actor], unit, attempt, scratch, resolved.criticalChancePoints);
        else {
            const auto level = defender.ally ? state.party[substituted].level : rules.enemy(defender.enemyId).level;
            rules.enemyPower(unit, level, attempt, scratch, resolved.criticalChancePoints);
        }
        if(scratch.hit) {
            if(resolved.flatAttackBonus) scratch.power = checkedAdd(scratch.power, resolved.flatAttackBonus);
            if(performing && performing->flatPowerBonus)
                scratch.power = checkedAdd(scratch.power, performing->flatPowerBonus);
        }
    };
    checkAttack(samples);
    if(!scratch.hit && combat_traits::retryAttack(state, rules.definitions(), random, actor, elapsed)) {
        attackRetriedAfterMiss = true;
        checkAttack(random.attackRetry());
        if(view.hasRetryClip(state, actor)) {
            retriedScratch = scratch;
            scratch.hit = false;
        }
    }
    if(!performing && scratch.hit && unit.ally != defender.ally)
        attackWillDetonate = combat_traits::willDetonateIntimidate(state, rules.definitions(), actor, substituted);
    lastAttackTarget = substituted;
}
void BattleRuntime::applyAttackImpact(unsigned actor) {
    if(lastAttackTarget >= state.units.size()) return;
    auto& unit = state.units[actor];
    TargetPolicy policy;
    const bool confused = unit.ailment.has(CombatStatus::Confusion);
    if(confused) policy.side = TargetSide::Ally;
    if(performing && performing->targetPolicy == StrikeTargetPolicy::RequireOriginal &&
       !policy.accepts(state, actor, lastAttackTarget))
        return;
    const auto selected = selectTarget(actor, policy, lastAttackTarget);
    if(!selected) {
        lastAttackTarget = unsigned(state.units.size());
        return;
    }
    const auto target = *selected;
    const bool guardedActual = attackGuarded && target == lastAttackTarget;
    lastAttackTarget = target;
    if(unit.ally && !confused && !performing) menuMemory[actor].targetSlot = target;
    auto& defender = state.units[target];
    const auto beforeHp = defender.hp;
    if(scratch.hit) {
        const bool wasSealed = state.traitsFor(target).sealed();
        const uint8_t intimidateBefore = state.traitsFor(target).intimidate();
        combat_traits::sealOnNormalHit(state, rules.definitions(), random, actor, target, elapsed, actingSerial);
        if(!performing)
            combat_traits::applyIntimidateOnNormalHit(state, rules.definitions(), random, actor, target, elapsed);
        // Apply newly triggered intimidate pierce / newly sealed speed-to-attack on this same hit.
        const uint8_t intimidateAfter = state.traitsFor(target).intimidate();
        if(intimidateAfter > intimidateBefore) {
            const unsigned deltaStacks = unsigned(intimidateAfter - intimidateBefore);
            for(const auto id : state.traitsFor(actor).bindings()) {
                if(state.traitsFor(actor).sealed()) break;
                const auto* def = rules.definitions().trait(id);
                if(!def) continue;
                for(const auto& eff : def->effectsFor(state.traitsFor(actor).usesBossEffects())) {
                    if(eff.event == TraitEvent::DamageDealt && eff.effect == TraitEffectKind::IntimidateDamage &&
                       eff.secondary > 0) {
                        actionModifiers.defensePiercePercent =
                            uint8_t(std::min<unsigned>(100u, unsigned(actionModifiers.defensePiercePercent) +
                                                                 unsigned(eff.secondary) * deltaStacks));
                    }
                }
            }
        }
        if(!wasSealed && state.traitsFor(target).sealed()) {
            const uint64_t spd = combatantSpeed(actor);
            for(const auto id : state.traitsFor(actor).bindings()) {
                if(state.traitsFor(actor).sealed()) break;
                const auto* def = rules.definitions().trait(id);
                if(!def) continue;
                for(const auto& eff : def->effectsFor(state.traitsFor(actor).usesBossEffects())) {
                    if(eff.event == TraitEvent::AttackResolving &&
                       eff.effect == TraitEffectKind::SpeedToAttackPercent && eff.secondary > 0) {
                        scratch.power =
                            checkedAdd(scratch.power, combat_arithmetic::percent(spd, unsigned(eff.primary)));
                    }
                }
            }
        }
        const DamageContext hit{
            actor,        target, performing ? DamageOrigin::DerivedAttack : DamageOrigin::NormalAttack,
            scratch.type, false,  performing ? std::nullopt : std::optional<unsigned>{ actingSerial }
        };
        DamageSettlementDetail primaryDetail{};
        resolvePhysicalDamage(hit, scratch, &primaryDetail);
        if(performing && performing->powerPercent != 100)
            scratch.damage =
                scratch.damage
                    ? std::max<uint64_t>(1, combat_arithmetic::percent(scratch.damage, performing->powerPercent))
                    : 0;
        for(const auto tid : primaryDetail.triggeredEnemyTraits)
            recordSettlementEvent(EnemyTraitTriggerEvent{ target, tid });
        view.attackImpact(state, actor, target);
        const bool splitPrimary = primaryDetail.traitSplit && view.hasDualPopupTrait(state, actor);
        change({ target, scratch.damage, CombatChange::DamageHp }, RecoverySource::None, actor, !splitPrimary);
        const auto lost = beforeHp - defender.hp;
        if(unit.ally != defender.ally && actionChain.active && actionChain.actor == actor &&
           actionChain.serial == actingSerial)
            actionChain.totalDirectDamage += lost;
        AttackSettlementEvent attackEvent{ actor,
                                           attackOriginalTarget,
                                           target,
                                           guardedActual,
                                           true,
                                           scratch.critical,
                                           attackRetriedAfterMiss,
                                           scratch.critical && (actionModifiers.criticalPiercePercent > 0 ||
                                                                actionModifiers.chargedSniperShot),
                                           primaryDetail.traitSplit ? std::min(lost, primaryDetail.baseAmount) : lost,
                                           0,
                                           0,
                                           false,
                                           false,
                                           false,
                                           {} };
        if(primaryDetail.traitSplit) attackEvent.traitBonusDamage = lost - attackEvent.baseDamage;
        if(splitPrimary)
            view.popup(state, target, attackEvent.baseDamage > 0 ? attackEvent.baseDamage : scratch.damage, 1);
        const bool survivedLethal = scratch.damage >= beforeHp && defender.hp;
        if(!performing && lost && unit.ally != defender.ally) {
            const auto bonus = combat_traits::finishNormalAttack(state, rules.definitions(), actor, scratch.baseDamage);
            if(bonus && !defender.outOfFight() && !survivedLethal) {
                bool followupWeakness = false;
                uint64_t followupLost = 0;
                applyElementalFollowUp(actor, target, bonus->element, bonus->baseDamage, &followupWeakness,
                                       &followupLost);
                if(followupLost) {
                    attackEvent.traitBonusDamage += followupLost;
                    attackEvent.traitBonusElement = bonus->element;
                    attackEvent.weaknessHit = attackEvent.weaknessHit || followupWeakness;
                }
            }
        }
        if(!performing && !defender.outOfFight() && !survivedLethal && unit.ally != defender.ally) {
            uint64_t aftermathLost = 0;
            bool aftermathExecuted = false;
            resolveNormalAttackAftermath(hit, scratch.rawAttack, &aftermathLost, &aftermathExecuted);
            attackEvent.traitBonusDamage += aftermathLost;
            attackEvent.executed = aftermathExecuted;
        }
        const auto reflection = !unit.ally && defender.ally
                                    ? combat_arithmetic::percent(
                                          lost, rules.equipmentEffect(state.party[target], EquipmentPassive::Reflect))
                                    : 0;
        // Reflection uses actual HP loss and enters settlement directly, so it cannot reflect again.
        if(reflection && unit.hp && !unit.outOfFight())
            change({ actor, reflection, CombatChange::DamageHp }, RecoverySource::None, target, true,
                   "equipment-reflect");
        // Trait hooks after the actual damage: lifesteal and follow-up strikes
        // on the attacker, counters and trait reflection on the defender.
        uint64_t traitReflected = 0;
        NormalAttackEffects effects;
        const auto origin = performing ? performing->origin : StrikeOrigin::ActiveAttack;
        if(!unit.outOfFight()) {
            effects =
                combat_traits::attackLanded(state, rules.definitions(), random, actor, target, lost, origin, elapsed,
                                            actingSerial, scratch.critical, actionModifiers.chargedSniperShot);
            if(!unit.ally)
                for(const auto tid : effects.triggeredTraits)
                    recordSettlementEvent(EnemyTraitTriggerEvent{ actor, tid });
        }
        if(effects.attemptPoison) {
            auto rolls = random.statuses();
            if(rules.tryAilment(state, actor, target, SkillOperation::Poison, rolls) == AilmentAttempt::Applied &&
               !unit.ally && effects.poisonTraitId)
                recordSettlementEvent(EnemyTraitTriggerEvent{ actor, effects.poisonTraitId });
        }
        if(!defender.outOfFight()) {
            std::vector<uint16_t> counterTraits;
            combat_traits::attackReceived(state, rules.definitions(), random, target, actor, lost, origin, elapsed,
                                          actingSerial, traitReflected, effects.actions, &counterTraits);
            if(!defender.ally)
                for(const auto tid : counterTraits) recordSettlementEvent(EnemyTraitTriggerEvent{ target, tid });
            if(unit.ally != defender.ally && lost > 0)
                combat_traits::directDamageCounter(state, rules.definitions(), random, target, actor, lost, elapsed,
                                                   actingSerial, effects.actions);
        }
        if(traitReflected && unit.hp && !unit.outOfFight()) {
            if(guardedActual && !defender.outOfFight() && view.hasActiveGuardLeap(target)) {
                pendingGuardCounter = PendingGuardCounter{ target, actor, traitReflected, std::nullopt };
                view.triggerGuardCounter(state, target);
            } else {
                change({ actor, traitReflected, CombatChange::DamageHp }, RecoverySource::None, target, true,
                       "trait-reflect");
            }
        }
        if(guardedActual && !defender.outOfFight() && !pendingGuardCounter && view.hasActiveGuardLeap(target) &&
           unit.hp && !unit.outOfFight()) {
            const auto counterIt =
                std::find_if(effects.actions.begin(), effects.actions.end(), [&](const DerivedAction& strike) {
                    return strike.actor == target && strike.origin == StrikeOrigin::Counter && !strike.tactic &&
                           strike.target == actor;
                });
            if(counterIt != effects.actions.end()) {
                pendingGuardCounter = PendingGuardCounter{ target, actor, 0, *counterIt };
                effects.actions.erase(counterIt);
                view.triggerGuardCounter(state, target);
            }
        }
        if(guardedActual && !defender.outOfFight()) combat_traits::onGuardSurvived(state, rules.definitions(), target);
        if(effects.lifesteal && unit.hp && !unit.outOfFight())
            change({ actor, effects.lifesteal, CombatChange::HealHp });
        for(const auto& splash : effects.splashes) {
            if(!TargetPolicy{}.accepts(state, actor, splash.target)) continue;
            attackEvent.splashTargets.push_back(splash.target);
            auto secondary = scratch;
            resolvePhysicalDamage({ actor, splash.target, DamageOrigin::Splash, scratch.type }, secondary);
            secondary.damage =
                secondary.damage
                    ? std::max<uint64_t>(1, combat_arithmetic::percent(secondary.damage, splash.powerPercent))
                    : 0;
            view.splashImpact(state, actor, splash.target);
            change({ splash.target, secondary.damage, CombatChange::DamageHp }, RecoverySource::None, actor);
        }
        attackEvent.targetDefeated = defender.outOfFight();
        view.attackTraitAftermath(state, actor, target, attackEvent.traitBonusElement, attackEvent.traitBonusDamage,
                                  attackEvent.executed, attackEvent.weaknessHit, attackEvent.criticalPierceTriggered);
        recordSettlementEvent(std::move(attackEvent));
        for(const auto& strike : effects.actions) derivedActions.push_back(strike);
    } else {
        recordSettlementEvent(AttackSettlementEvent{ actor, attackOriginalTarget, target, guardedActual, false, false,
                                                     attackRetriedAfterMiss });
        view.hurt(state, target, false);
        view.popup(state, target, 0, 5);
    }
    if(!performing && !unit.unavailable()) {
        TargetPolicy policy{};
        if(unit.ailment.has(CombatStatus::Confusion)) policy.side = TargetSide::Ally;
        const bool hasEligible = selectTarget(actor, policy, target).has_value();
        queueQimouFollowUp(actor, std::nullopt, false, target, hasEligible);
    }
}
void BattleRuntime::resolveGuardCounterStrike(unsigned guardSlot, unsigned targetSlot, const DerivedAction& strike,
                                              bool presentVisual) {
    if(guardSlot >= state.units.size() || targetSlot >= state.units.size()) return;
    auto& guardian = state.units[guardSlot];
    auto& enemy = state.units[targetSlot];
    if(guardian.outOfFight() || !enemy.hp || enemy.outOfFight()) return;
    TargetPolicy policy;
    if(!policy.accepts(state, guardSlot, targetSlot)) return;

    DamageModifiers resolved{};
    combat_traits::resolveAttack(state, rules.definitions(), random, guardSlot, targetSlot, elapsed, resolved, nullptr,
                                 false, combatantDefense(guardSlot), combatantSpeed(guardSlot));
    AttackScratch counterScratch{};
    auto samples = random.attack();
    if(guardian.ally)
        rules.partyPower(state.party[guardSlot], guardian, samples, counterScratch, resolved.criticalChancePoints);
    else
        rules.enemyPower(guardian, rules.enemy(enemy.enemyId).level, samples, counterScratch,
                         resolved.criticalChancePoints);
    if(counterScratch.hit) {
        if(resolved.flatAttackBonus) counterScratch.power = checkedAdd(counterScratch.power, resolved.flatAttackBonus);
        if(strike.flatPowerBonus) counterScratch.power = checkedAdd(counterScratch.power, strike.flatPowerBonus);
        const DamageContext hit{ guardSlot,           targetSlot, DamageOrigin::DerivedAttack,
                                 counterScratch.type, false,      std::nullopt };
        DamageSettlementDetail detail{};
        auto savedModifiers = actionModifiers;
        actionModifiers = resolved;
        resolvePhysicalDamage(hit, counterScratch, &detail);
        actionModifiers = savedModifiers;
        if(strike.powerPercent != 100 && counterScratch.damage)
            counterScratch.damage =
                std::max<uint64_t>(1, combat_arithmetic::percent(counterScratch.damage, strike.powerPercent));
        for(const auto tid : detail.triggeredEnemyTraits)
            recordSettlementEvent(EnemyTraitTriggerEvent{ targetSlot, tid });
        if(presentVisual) {
            requestAudio(view.attackSound(state, guardSlot));
            view.attackImpact(state, guardSlot, targetSlot);
        }
        const auto beforeHp = enemy.hp;
        change({ targetSlot, counterScratch.damage, CombatChange::DamageHp }, RecoverySource::None, guardSlot);
        const auto lost = beforeHp - enemy.hp;
        AttackSettlementEvent attackEvent{ guardSlot,
                                           targetSlot,
                                           targetSlot,
                                           false,
                                           true,
                                           counterScratch.critical,
                                           false,
                                           counterScratch.critical && resolved.criticalPiercePercent > 0,
                                           detail.traitSplit ? std::min(lost, detail.baseAmount) : lost,
                                           detail.traitSplit ? (lost - std::min(lost, detail.baseAmount)) : 0,
                                           0,
                                           false,
                                           false,
                                           enemy.outOfFight(),
                                           {} };
        recordSettlementEvent(std::move(attackEvent));
    } else {
        if(presentVisual) {
            requestAudio(view.attackSound(state, guardSlot));
            view.hurt(state, targetSlot, false);
            view.popup(state, targetSlot, 0, 5);
        }
        recordSettlementEvent(AttackSettlementEvent{ guardSlot, targetSlot, targetSlot, false, false, false, false });
    }
    checkOutcome();
}
void BattleRuntime::resolvePhysicalDamage(const DamageContext& hit, AttackScratch& attack,
                                          DamageSettlementDetail* detail) {
    auto modifiers = actionModifiers;
    auto& defender = state.units[hit.defender];
    modifiers.physicalDefensePercent =
        combat_traits::physicalDefenseBonus(state, rules.definitions(), random, hit.defender, elapsed);
    rules.damage(defender, defender.ally ? &state.party[hit.defender] : nullptr, random.attack(), attack, 0, modifiers);
    attack.damage =
        combat_traits::settleDamage(state, rules.definitions(), random, hit, elapsed, attack.damage, detail);
}
void BattleRuntime::applyElementalFollowUp(unsigned attacker, unsigned defender, unsigned element, uint64_t amount,
                                           bool* weaknessOut, uint64_t* lostOut) {
    if(!amount || state.units[defender].outOfFight()) return;
    const auto& caster = state.units[attacker];
    const auto& target = state.units[defender];
    const auto* character = target.ally ? &state.party[defender] : nullptr;
    const bool weakness = rules.spellAffinity(element, caster, target, character) == 2;
    if(weaknessOut) *weaknessOut = weakness;
    const DamageContext hit{ attacker, defender, DamageOrigin::ElementalFollowup, element, weakness };
    amount = rules.elementalDamage(element, caster, target, character, amount);
    amount = combat_traits::settleDamage(state, rules.definitions(), random, hit, elapsed, amount);
    const auto before = target.hp;
    change({ defender, amount, CombatChange::DamageHp }, RecoverySource::None, attacker,
           !view.hasDualPopupTrait(state, attacker));
    if(lostOut) *lostOut = before - state.units[defender].hp;
}
void BattleRuntime::resolveNormalAttackAftermath(const DamageContext& hit, uint64_t totalStrength,
                                                 uint64_t* bonusLostOut, bool* executedOut) {
    auto& target = state.units[hit.defender];
    const auto& catalog = rules.definitions();
    const bool showAftermathPopup = !view.hasDualPopupTrait(state, hit.attacker);
    uint64_t totalBonusLost = 0;
    const auto extra = combat_traits::bonusAfterNormalAttack(state, catalog, random, hit.attacker, hit.defender,
                                                             totalStrength, elapsed);
    if(extra) {
        const DamageContext bonus{ hit.attacker, hit.defender, DamageOrigin::AdditionalPhysical };
        const auto amount = combat_traits::settleDamage(state, catalog, random, bonus, elapsed, extra);
        const auto before = target.hp;
        change({ hit.defender, amount, CombatChange::DamageHp }, RecoverySource::None, hit.attacker,
               showAftermathPopup);
        totalBonusLost += before - target.hp;
        if(target.outOfFight() || amount >= before) {
            if(bonusLostOut) *bonusLostOut = totalBonusLost;
            return;
        }
    }
    if(combat_traits::executeAfterNormalAttack(state, catalog, random, hit.attacker, hit.defender, totalStrength,
                                               elapsed)) {
        const auto before = target.hp;
        change({ hit.defender, target.hp, CombatChange::DamageHp }, RecoverySource::None, hit.attacker,
               showAftermathPopup);
        totalBonusLost += before - target.hp;
        if(executedOut) *executedOut = true;
    }
    if(bonusLostOut) *bonusLostOut = totalBonusLost;
}
uint64_t BattleRuntime::combatantDefense(unsigned combatant) const {
    const auto& unit = state.units[combatant];
    return unit.ally ? rules.totalDefense(state.party[combatant]) : rules.enemy(unit.enemyId).defense;
}
uint64_t BattleRuntime::combatantSpeed(unsigned combatant) const {
    const auto& unit = state.units[combatant];
    return unit.ally ? combat_arithmetic::adjusted(state.party[combatant].speed,
                                                   rules.equipmentStats(state.party[combatant]).speed)
                     : rules.enemy(unit.enemyId).speed;
}
void BattleRuntime::applyAtbRewards() {
    for(unsigned combatant = 0; combatant < state.units.size(); ++combatant) {
        const auto points = pendingAtbRewards[combatant];
        if(state.units[combatant].unavailable()) continue;
        if(points) state.clock.adjustMeter(combatant, int(points));
    }
    pendingAtbRewards = {};
}
void BattleRuntime::settleActionChainRecovery(unsigned actor) {
    if(!actionChain.active || actionChain.actor != actor || actionChain.serial != actingSerial) return;
    const bool hasPendingInChain =
        std::any_of(derivedActions.begin(), derivedActions.end(),
                    [&](const DerivedAction& s) { return s.actor == actor && s.sourceSerial == actionChain.serial; });
    if(hasPendingInChain) return;
    const uint64_t totalDamage = actionChain.totalDirectDamage;
    actionChain = {};
    if(!totalDamage || state.units[actor].unavailable()) return;
    const auto rec =
        combat_traits::actionChainRecovery(state, rules.definitions(), random, actor, totalDamage, elapsed);
    if(rec.healHp || rec.healMp)
        diagnose("chain-recovery " + slotName(actor) + " damage=" + std::to_string(totalDamage) +
                 " healHp=" + std::to_string(rec.healHp) + " healMp=" + std::to_string(rec.healMp));
    if(rec.healHp) change({ actor, rec.healHp, CombatChange::HealHp });
    if(rec.healMp) change({ actor, rec.healMp, CombatChange::HealMp });
}
} // namespace tt
