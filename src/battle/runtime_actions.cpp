#include "tt/battle/battle.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void BattleRuntime::executeItem(unsigned actor, BattleItem& action) {
    if(!inventory || !action.reservation.token) throw std::runtime_error("Unreserved battle item");
    const unsigned item = action.reservation.item;
    inventory->spend(action.reservation);
    action.reservation = {};
    const auto& definition = *rules.battleItem(item);
    const auto operation = definition.operation;
    const auto policy = definition.targets;
    const auto selected = resolveTargets(actor, policy, action.target);
    if(selected.empty()) return;
    if(selected.front() != action.target && policy.shape == TargetShape::Single)
        menuMemory[actor].targetSlot = selected.front();
    if(operation == BattleItemOperation::HealHealth || operation == BattleItemOperation::HealMana ||
       operation == BattleItemOperation::HealBoth) {
        pendingItem = PendingItem{ item, selected };
        if(selected.size() == 1 && view.itemEffect(state, item, selected.front())) {
            for(auto sound : view.soundRequests) requestAudio(sound);
            view.soundRequests.clear();
            return;
        }
        resolvePendingItem(actor);
        return;
    }
    if(operation == BattleItemOperation::ReviveFull) {
        presentSkill(actor, definition.skill, selected, true, true);
        return;
    }
    if(operation == BattleItemOperation::Skill) { presentSkill(actor, definition.skill, selected, true); }
}
void BattleRuntime::resolvePendingItem(unsigned actor) {
    if(!pendingItem || !reached(BattleCue::SkillImpact)) return;
    auto pending = std::move(*pendingItem);
    pendingItem.reset();
    const auto& definition = *rules.battleItem(pending.identity);
    const auto operation = definition.operation;
    for(auto target : pending.targets) {
        if(state.units[target].outOfFight()) continue;
        // Recovery traits boost item healing; a full restore and the revive
        // path keep their original fixed amounts.
        const auto healedHp = definition.fullHp ? state.party[target].maxHp : definition.hp;
        const auto healedMp = definition.fullMp ? state.party[target].maxMp : definition.mp;
        if(operation != BattleItemOperation::HealMana)
            change({ target, healedHp, CombatChange::HealHp },
                   definition.fullHp ? RecoverySource::None : RecoverySource::Item, actor);
        if(operation != BattleItemOperation::HealHealth)
            change({ target, healedMp, CombatChange::HealMp },
                   definition.fullMp ? RecoverySource::None : RecoverySource::Item, actor);
    }
}
void BattleRuntime::presentSkill(unsigned actor, unsigned skill, const std::vector<unsigned>& selected, bool fromItem,
                                 bool fullRevive) {
    const unsigned visual = rules.skill(skill).visual;
    pendingSkill = PendingSkill{ actor, skill, selected, fromItem, fullRevive };
    if((!fromItem && view.summonedSkillEffect(state, visual, selected, actor)) ||
       view.skillEffect(state, visual, selected, actor)) {
        for(auto sound : view.soundRequests) requestAudio(sound);
        view.soundRequests.clear();
        return;
    }
    resolvePendingSkill();
}
void BattleRuntime::resolvePendingSkill() {
    if(!pendingSkill || !reached(BattleCue::SkillImpact)) return;
    auto pending = std::move(*pendingSkill);
    pendingSkill.reset();
    const auto policy = rules.skillTargetPolicy(pending.skill);
    pending.targets.erase(std::remove_if(pending.targets.begin(), pending.targets.end(),
                                         [&](unsigned target) {
                                             return !policy.accepts(state, pending.actor, target,
                                                                    TargetUse::Resolution);
                                         }),
                          pending.targets.end());
    if(pending.targets.empty()) return;
    std::vector<unsigned> deadTargets;
    for(auto target : pending.targets)
        if(state.units[target].ally && state.units[target].down()) deadTargets.push_back(target);
    if(pending.fullRevive) {
        for(auto target : deadTargets) {
            auto& unit = state.units[target];
            unit.revive();
            state.clock.resume(target);
            view.pose(state, target, "standing");
            change({ target, state.party[target].maxHp, CombatChange::HealHp });
            change({ target, state.party[target].maxMp, CombatChange::HealMp });
        }
        return;
    }
    const auto power = performing ? performing->powerPercent : 100;
    const uint64_t flatBonus = performing ? performing->flatPowerBonus : 0;
    const auto& skill = rules.skill(pending.skill);
    const auto& caster = state.units[pending.actor];
    std::optional<unsigned> tacticGuardian;
    if(!pending.fromItem && skill.operation == SkillOperation::ElementalDamage && policy.shape == TargetShape::Single &&
       pending.targets.size() == 1) {
        const unsigned original = pending.targets.front();
        const unsigned guarded = combat_traits::resolveSingleTacticGuard(state, rules.definitions(), random,
                                                                         pending.actor, original, elapsed);
        if(guarded != original) {
            pending.targets.front() = guarded;
            tacticGuardian = guarded;
        }
    }
    std::optional<uint64_t> itemPower;
    if(pending.fromItem && caster.ally && skill.operation == SkillOperation::ElementalDamage) {
        const auto& character = state.party[pending.actor];
        const auto intelligence =
            combat_arithmetic::adjusted(character.intelligence, rules.equipmentStats(character).intelligence);
        itemPower = combat_traits::itemAttackPower(state, rules.definitions(), random, pending.actor, elapsed,
                                                   skill.offensivePower, intelligence);
    }
    auto result = rules.resolveSkill(state, pending.actor, pending.skill, pending.targets, random, pending.fromItem,
                                     power, itemPower, flatBonus);
    std::optional<SpellResolution> baseResult;
    if(pending.fromItem && skill.operation == SkillOperation::ElementalDamage && itemPower &&
       *itemPower > skill.offensivePower)
        baseResult = rules.resolveSkill(state, pending.actor, pending.skill, pending.targets, random, pending.fromItem,
                                        power, std::nullopt);
    for(auto target : deadTargets)
        if(!state.units[target].outOfFight()) view.pose(state, target, "standing");
    const bool heal = skill.operation == SkillOperation::Heal;
    const auto* cast = std::get_if<BattleSkill>(&active->action);
    const auto origin = pending.fromItem                                 ? DamageOrigin::Item
                        : cast && cast->kind == BattleSkillKind::Special ? DamageOrigin::Special
                                                                         : DamageOrigin::Tactic;
    const auto recoverySource = pending.fromItem                  ? RecoverySource::Item
                                : origin == DamageOrigin::Special ? RecoverySource::Special
                                                                  : RecoverySource::Spell;
    std::optional<unsigned> damagedTarget;
    struct LandedTarget {
        unsigned combatant;
        bool canTakeFollowUp;
    };
    std::vector<LandedTarget> landedTargets;
    SkillSettlementEvent skillEvent{ pending.actor, pending.skill, pending.fromItem, skill.element, std::nullopt, {} };
    for(size_t idx = 0; idx < result.changes.size(); ++idx) {
        auto effect = result.changes[idx];
        const bool directDamage =
            skill.operation == SkillOperation::ElementalDamage && effect.kind == CombatChange::DamageHp;
        const auto before = state.units[effect.target].hp;
        DamageSettlementDetail dmgDetail{};
        bool weakness = false;
        if(directDamage) {
            const auto& defender = state.units[effect.target];
            const auto affinity = rules.spellAffinity(skill.element, state.units[pending.actor], defender,
                                                      defender.ally ? &state.party[effect.target] : nullptr);
            weakness = (affinity == 2);
            const DamageContext hit{
                pending.actor, effect.target, origin,
                skill.element, weakness,      performing ? std::nullopt : std::optional<unsigned>{ actingSerial }
            };
            const uint64_t shadowInitial =
                (baseResult && idx < baseResult->changes.size()) ? baseResult->changes[idx].amount : 0;
            effect.amount = combat_traits::settleDamage(state, rules.definitions(), random, hit, elapsed, effect.amount,
                                                        &dmgDetail, shadowInitial);
            for(const auto tid : dmgDetail.triggeredEnemyTraits)
                recordSettlementEvent(EnemyTraitTriggerEvent{ effect.target, tid });
        }
        const bool splitSkill = directDamage && dmgDetail.traitSplit && view.hasDualPopupTrait(state, pending.actor);
        change(effect, heal ? recoverySource : RecoverySource::None, pending.actor, !splitSkill);
        if(directDamage) {
            const auto lost = before - state.units[effect.target].hp;
            if(state.units[pending.actor].ally != state.units[effect.target].ally && actionChain.active &&
               actionChain.actor == pending.actor && actionChain.serial == actingSerial)
                actionChain.totalDirectDamage += lost;
            const uint64_t basePart = dmgDetail.traitSplit ? std::min(lost, dmgDetail.baseAmount) : lost;
            const uint64_t bonusPart = lost - basePart;
            if(splitSkill) view.popup(state, effect.target, basePart > 0 ? basePart : effect.amount, 1);
            skillEvent.targets.push_back({ effect.target, basePart, bonusPart, weakness });
            if(lost && !damagedTarget) damagedTarget = effect.target;
            if(!state.units[effect.target].outOfFight()) {
                landedTargets.push_back({ effect.target, lost && effect.amount < before });
                if(tacticGuardian && *tacticGuardian == effect.target)
                    combat_traits::onGuardSurvived(state, rules.definitions(), effect.target);
                if(state.units[pending.actor].ally != state.units[effect.target].ally && lost > 0)
                    combat_traits::directDamageCounter(state, rules.definitions(), random, effect.target, pending.actor,
                                                       lost, elapsed, actingSerial, derivedActions);
            }
        }
    }
    if(damagedTarget && !performing && origin == DamageOrigin::Tactic && skill.element) {
        const auto bonus = combat_traits::finishElementalTactic(state, rules.definitions(), pending.actor,
                                                                skill.element, result.baseElementalDamage) /
                           pending.targets.size();
        if(bonus)
            for(const auto& target : landedTargets)
                if(target.canTakeFollowUp) {
                    bool followupWeakness = false;
                    uint64_t followupLost = 0;
                    applyElementalFollowUp(pending.actor, target.combatant, skill.element, bonus, &followupWeakness,
                                           &followupLost);
                    if(followupLost)
                        for(auto& row : skillEvent.targets)
                            if(row.target == target.combatant) {
                                row.traitBonusDamage += followupLost;
                                row.weaknessHit = row.weaknessHit || followupWeakness;
                                break;
                            }
                }
    }
    if(!performing && (origin == DamageOrigin::Tactic || origin == DamageOrigin::Item)) {
        const auto marked = std::find_if(landedTargets.begin(), landedTargets.end(), [&](const LandedTarget& target) {
            return !state.units[target.combatant].outOfFight();
        });
        if(marked != landedTargets.end() &&
           combat_traits::markOffensiveTarget(state, rules.definitions(), random, pending.actor, marked->combatant,
                                              elapsed))
            skillEvent.markedTarget = marked->combatant;
    }
    if(!skillEvent.targets.empty() || skillEvent.markedTarget) {
        for(const auto& row : skillEvent.targets)
            view.skillTraitAftermath(state, pending.actor, pending.fromItem, skill.element, skillEvent.markedTarget,
                                     row.target, row.traitBonusDamage, row.weaknessHit);
        if(skillEvent.targets.empty() && skillEvent.markedTarget)
            view.skillTraitAftermath(state, pending.actor, pending.fromItem, skill.element, skillEvent.markedTarget,
                                     *skillEvent.markedTarget, 0, false);
        recordSettlementEvent(std::move(skillEvent));
    }
    if(damagedTarget && !performing && origin == DamageOrigin::Tactic && !state.units[pending.actor].unavailable()) {
        uint16_t repeatTraitId = 0;
        combat_traits::repeatOffensiveTactic(state, rules.definitions(), random, pending.actor, pending.skill,
                                             policy.shape == TargetShape::Single ? damagedTarget : std::nullopt,
                                             elapsed, actingSerial, derivedActions, &repeatTraitId);
        if(repeatTraitId && !state.units[pending.actor].ally)
            recordSettlementEvent(EnemyTraitTriggerEvent{ pending.actor, repeatTraitId });
    }
    if(!performing && !pending.fromItem && (origin == DamageOrigin::Tactic || origin == DamageOrigin::Special) &&
       skill.operation != SkillOperation::Heal && skill.operation != SkillOperation::Revive &&
       !state.units[pending.actor].unavailable()) {
        const auto singleTarget = policy.shape == TargetShape::Single && !pending.targets.empty()
                                      ? std::optional<unsigned>{ pending.targets.front() }
                                      : std::nullopt;
        const bool hasEligible = policy.shape == TargetShape::Single
                                     ? selectTarget(pending.actor, policy, singleTarget).has_value()
                                     : !policy.candidates(state, pending.actor).empty();
        queueQimouFollowUp(pending.actor, pending.skill, origin == DamageOrigin::Special, singleTarget, hasEligible);
    }
    for(auto target : result.misses) view.popup(state, target, 0, 5);
    if(result.escaped) beginOutcome(BattlePhase::Escaped);
}
void BattleRuntime::queueQimouFollowUp(unsigned actor, std::optional<unsigned> skill, bool isSpecial,
                                       std::optional<unsigned> target, bool hasEligibleTarget) {
    const auto alreadyQueued = derivedActions.size();
    const auto cost = combat_traits::qimouFollowUp(state, rules.definitions(), random, actor, skill, isSpecial, target,
                                                   hasEligibleTarget, elapsed, actingSerial, derivedActions);
    if(derivedActions.size() != alreadyQueued) {
        // Continue the current action before playing queued reactions.
        std::rotate(derivedActions.begin(), derivedActions.begin() + alreadyQueued, derivedActions.end());
    }
    if(cost) {
        diagnose("qimou-cost " + slotName(actor) + " hp-" + std::to_string(cost) +
                 " hp=" + std::to_string(state.units[actor].hp));
        view.hpCostPopup(state, actor, cost);
    }
}
void BattleRuntime::change(const SpellEvent& event, RecoverySource source, unsigned sourceUnit, bool showPopup,
                           const char* cause) {
    SpellEvent applied = event;
    auto& unit = state.units.at(event.target);
    const auto beforeHp = unit.hp;
    std::optional<RecoveryContext> recovery;
    RecoveryBoostDetail recoveryDetail{};
    if((event.kind == CombatChange::HealHp || event.kind == CombatChange::HealMp) && source != RecoverySource::None &&
       sourceUnit < state.units.size()) {
        recovery =
            RecoveryContext{ sourceUnit, event.target, source,
                             event.kind == CombatChange::HealHp ? RecoveryResource::Health : RecoveryResource::Mana };
        combat_traits::recoveryBoost(state, rules.definitions(), random, *recovery, elapsed, applied.amount,
                                     &recoveryDetail);
    }
    uint16_t surviveTraitId = 0;
    if(applied.kind == CombatChange::DamageHp) {
        applied.amount = combat_traits::protectFromLethalDamage(state, rules.definitions(), random, applied.target,
                                                                elapsed, applied.amount, &surviveTraitId);
        if(surviveTraitId && !unit.ally)
            recordSettlementEvent(EnemyTraitTriggerEvent{ applied.target, surviveTraitId });
    }
    if(applied.kind == CombatChange::DamageHp) view.hurt(state, applied.target, true);
    bool wasDead = unit.down();
    bool dead = rules.settle(unit, unit.ally ? &state.party[applied.target] : nullptr, applied.amount, applied.kind);
    {
        static constexpr const char* kinds[] = { "heal-hp", "damage-hp", "heal-mp", "damage-mp" };
        std::string line = slotName(applied.target) + ' ' + kinds[unsigned(applied.kind)] + ' ' +
                           std::to_string(applied.amount) + " hp=" + std::to_string(unit.hp) +
                           " mp=" + std::to_string(unit.mp);
        if(sourceUnit < state.units.size()) line += " from=" + slotName(sourceUnit);
        // Damage that a unit takes from its own side is a confused self-attack.
        if(applied.kind == CombatChange::DamageHp && sourceUnit < state.units.size() &&
           state.units[sourceUnit].ally == unit.ally)
            line += " (self-side)";
        if(cause && *cause) line += std::string(" cause=") + cause;
        if(dead) line += " KO";
        diagnose(std::move(line));
    }
    if(recovery && applied.kind == CombatChange::HealHp) {
        const uint64_t actualRestored = unit.hp > beforeHp ? unit.hp - beforeHp : 0;
        const uint64_t baseAfterWound =
            recoveryDetail.woundReduction
                ? combat_arithmetic::reduced(recoveryDetail.baseBeforeTraits, recoveryDetail.woundReduction)
                : recoveryDetail.baseBeforeTraits;
        const uint64_t baseRestored =
            recoveryDetail.boostedByTrait ? std::min(actualRestored, baseAfterWound) : actualRestored;
        const uint64_t bonusRestored = actualRestored - baseRestored;
        if(showPopup)
            view.healPopup(state, sourceUnit, applied.target, applied.amount, baseRestored, bonusRestored,
                           recoveryDetail.boostedByTrait);
        recordSettlementEvent(
            HealingSettlementEvent{ sourceUnit, applied.target, source, baseRestored, bonusRestored });
    } else if(showPopup) {
        view.popup(state, applied.target, applied.amount, 1 + unsigned(applied.kind));
    }
    if(recovery && unit.hp > beforeHp)
        combat_traits::healthRecoveryCompleted(state, rules.definitions(), random, *recovery, elapsed,
                                               unit.hp - beforeHp);
    if(wasDead && !dead) view.pose(state, applied.target, "idle");
    if(!dead) return;
    state.traitsFor(applied.target).clearIntimidate();
    state.traitsFor(applied.target).clearSharpArrows();
    if(sourceUnit < state.units.size()) {
        const auto& attacker = state.units[sourceUnit];
        if(attacker.ally != unit.ally && !attacker.unavailable()) {
            std::vector<unsigned> spreadTargets;
            const auto points =
                combat_traits::enemyDown(state, rules.definitions(), random, sourceUnit, elapsed, &spreadTargets);
            for(const auto other : spreadTargets) view.triggerTargetFlash(other, 8, 0xffffff, 180);
            auto& pending = pendingAtbRewards[sourceUnit];
            pending = std::min<unsigned>(CombatClock::fullMeter, pending + points);
        }
    }
    view.ko(applied.target);
    state.clock.remove(applied.target);
    if(!unit.ally) {
        const auto& enemy = rules.enemy(unit.enemyId);
        goldReward = checkedAdd(goldReward, enemy.goldReward);
        xpReward = checkedAdd(xpReward, enemy.xpReward);
        unit.active = false;
    } else
        refundItem(applied.target);
}
void BattleRuntime::execute(unsigned actor) {
    auto& unit = state.units[actor];
    auto& action = active->action;
    if(unit.unavailable()) return;
    if(auto* item = std::get_if<BattleItem>(&action)) {
        executeItem(actor, *item);
        return;
    }
    if(std::holds_alternative<BattleGuard>(action)) {
        unit.guarding = true;
        view.pose(state, actor, "guard");
        return;
    }
    if(std::holds_alternative<BattleWait>(action)) return;
    if(const auto* cast = std::get_if<BattleSkill>(&action)) {
        const auto& skill = rules.skill(cast->id);
        const bool tactic = cast->kind == BattleSkillKind::Tactic;
        if(tactic && unit.ailment.has(CombatStatus::Silence)) return;
        const auto cost = performing ? 0u
                          : tactic   ? combat_traits::tacticMpCost(state, rules.definitions(), actor, skill.mpCost)
                                     : skill.mpCost;
        if(unit.mp < cost) return;
        const auto policy = rules.skillTargetPolicy(cast->id);
        const auto selected = resolveTargets(actor, policy, cast->target);
        if(selected.empty()) return;
        unit.mp -= cost;
        if(cast->kind == BattleSkillKind::Special) {
            auto& c = state.party[actor];
            c.recoveryQueue = c.recoveryCarry = c.recoveryMeter = 0;
        }
        if(!performing && cast->target && policy.shape == TargetShape::Single && *cast->target != selected.front())
            menuMemory[actor].targetSlot = selected.front();
        presentSkill(actor, cast->id, selected, false);
        return;
    }
}
} // namespace tt
