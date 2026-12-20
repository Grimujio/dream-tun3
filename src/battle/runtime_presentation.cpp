#include "tt/battle/battle.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void BattleRuntime::finishAction(unsigned actor) {
    auto& unit = state.units[actor];
    if(performing) {
        settleActionChainRecovery(actor);
        // A derived action leaves the actor's ATB and queued command intact.
        performing.reset();
        pendingSkill.reset();
        pendingItem.reset();
        active.reset();
        applyAtbRewards();
        return;
    }
    if(std::holds_alternative<BattleSwitch>(active->action)) {
        state.clock.complete(actor);
        ++actionsCompleted;
        active.reset();
        pendingSkill.reset();
        pendingItem.reset();
        return;
    }
    settleActionChainRecovery(actor);
    if(std::holds_alternative<BattleSkill>(active->action)) combat_traits::expireTacticMarks(state, actor);
    std::vector<uint16_t> endTraits;
    const auto restored = combat_traits::actionEnd(state, rules.definitions(), random, actor, elapsed, actingSerial,
                                                   derivedActions, &endTraits);
    if(!unit.ally)
        for(const auto tid : endTraits) recordSettlementEvent(EnemyTraitTriggerEvent{ actor, tid });
    if(restored) change({ actor, restored, CombatChange::HealHp });
    if(!unit.outOfFight() && unit.ailment.advance(AilmentTiming::ActionFinished, unit.ally)) {
        const bool boss = !unit.ally && (rules.enemy(unit.enemyId).role == rules::EnemyRole::Boss ||
                                         rules.enemy(unit.enemyId).role == rules::EnemyRole::StorySpecial);
        const uint64_t poisonLoss = std::max<uint64_t>(20, boss ? combat_arithmetic::mulDiv(unit.maxHp, 15, 1000)
                                                                : combat_arithmetic::percent(unit.maxHp, 3));
        change({ actor, poisonLoss, CombatChange::DamageHp });
    }
    state.clock.complete(actor);
    if(!unit.ally && unit.active) {
        const auto& definition = rules.enemy(unit.enemyId);
        const unsigned level = definition.actionResetLevel();
        const auto row = levelBandIndex(rules.definitions().enemyRecoveryLevels, level);
        unsigned roll = random.enemyRecoveryIndex(10);
        unsigned bound = rules.definitions().recoveryRows.at(row).at(roll) + 1;
        state.clock.meters[actor] = uint8_t(random.enemyRecoveryIndex(bound));
    }
    applyAtbRewards();
    combat_traits::advanceTraitSeals(state, actor, actingSerial);
    ++actionsCompleted;
    active.reset();
    pendingSkill.reset();
    pendingItem.reset();
}
void BattleRuntime::checkOutcome() {
    if(phase != BattlePhase::Running) return;
    if(living(true).empty()) {
        beginOutcome(BattlePhase::Defeat);
        return;
    }
    if(living(false).empty()) { beginOutcome(BattlePhase::Victory); }
}
void BattleRuntime::recordSettlementEvent(BattleSettlementEvent event) {
    if(const auto* enemyTrait = std::get_if<EnemyTraitTriggerEvent>(&event)) {
        if(const auto* def = rules.definitions().trait(enemyTrait->traitId); def && !def->name.empty()) {
            diagnose("trait " + def->name + " on " + slotName(enemyTrait->combatant));
            view.showEnemyTraitNotice(def->name, 22);
        }
    }
    if(settlementEventLog.size() == 256) settlementEventLog.erase(settlementEventLog.begin());
    settlementEventLog.push_back(std::move(event));
}
std::string BattleRuntime::slotName(unsigned slot) const {
    if(slot >= state.units.size()) return "none";
    const auto& unit = state.units[slot];
    if(!unit.ally) return "E" + std::to_string(slot - 4) + "#" + std::to_string(unit.enemyId);
    return "P" + std::to_string(slot) + "#" + std::to_string(state.party[slot].id);
}
void BattleRuntime::diagnose(std::string line) {
    line = "t=" + std::to_string(elapsed) + ' ' + line;
    if(diagnostic.size() == 1024) diagnostic.erase(diagnostic.begin());
    diagnostic.push_back(std::move(line));
}
void BattleRuntime::requestAudio(PlaybackRequest request) {
    if(audioRequests.size() == 256) audioRequests.erase(audioRequests.begin());
    audioRequests.push_back(request);
}
void BattleRuntime::enterActionStage(BattleActionStage stage) {
    currentActionStage = stage;
    actionFrames = 0;
}
void BattleRuntime::startPresentation(unsigned actor) {
    lastAttackTarget = 8;
    actingSerial = performing && performing->sourceSerial ? performing->sourceSerial : ++actionSerial;
    if(!performing) actionChain = { true, actor, actingSerial, 0 };
    actionModifiers = {};
    const auto& action = active->action;
    {
        std::string line = "action " + slotName(actor) + ' ';
        if(const auto* attack = std::get_if<BattleAttack>(&action))
            line += attack->target ? "attack ->" + slotName(*attack->target) : std::string("attack");
        else if(const auto* cast = std::get_if<BattleSkill>(&action))
            line += (cast->kind == BattleSkillKind::Tactic ? "tactic " : "special ") + std::to_string(cast->id) +
                    " ->" + slotName(cast->target.value_or(8));
        else if(const auto* item = std::get_if<BattleItem>(&action))
            line += "item ->" + slotName(item->target);
        else if(std::holds_alternative<BattleGuard>(action))
            line += "guard";
        else if(std::holds_alternative<BattleEscape>(action))
            line += "escape";
        else if(std::holds_alternative<BattleWait>(action))
            line += "wait";
        else
            line += "switch";
        if(performing) line += " (follow-up)";
        diagnose(std::move(line));
    }
    if(actor < 4 && !std::holds_alternative<BattleAttack>(action)) switchedInDirectAttack[actor] = false;
    if(std::holds_alternative<BattleAttack>(action))
        enterActionStage(BattleActionStage::AttackWindup);
    else if(std::holds_alternative<BattleEscape>(action))
        enterActionStage(BattleActionStage::EscapeWindup);
    else if(std::holds_alternative<BattleSwitch>(action))
        enterActionStage(BattleActionStage::SwitchOut);
    else if(std::holds_alternative<BattleSkill>(action) || std::holds_alternative<BattleItem>(action))
        enterActionStage(BattleActionStage::CastWindup);
    else
        enterActionStage(BattleActionStage::Wait);
}
void BattleRuntime::completePresentation(unsigned actor) {
    if(phase == BattlePhase::Running) view.clearNotice();
    finishAction(actor);
    checkOutcome();
    enterActionStage(BattleActionStage::Idle);
}
void BattleRuntime::stepPresentation(unsigned actor) {
    const auto& unit = state.units[actor];
    if(unit.actionInterrupted()) {
        if(actor < 4) switchedInDirectAttack[actor] = false;
        // Cancel the derived actions that the interrupted action caused.
        derivedActions.erase(
            std::remove_if(derivedActions.begin(), derivedActions.end(),
                           [&](const DerivedAction& strike) { return strike.sourceSerial == actingSerial; }),
            derivedActions.end());
        releaseItem(active->action);
        view.cancelMotion(actor, unit.ally);
        view.clearNotice();
        if(!reached(BattleCue::EffectsComplete)) return;
        if(!unit.outOfFight()) view.pose(state, actor, "idle");
        completePresentation(actor);
        return;
    }
    switch(currentActionStage) {
    case BattleActionStage::AttackWindup:
    case BattleActionStage::AttackNotice:
    case BattleActionStage::Leap:
    case BattleActionStage::StartSwing:
    case BattleActionStage::SwingSound:
    case BattleActionStage::SwingHit:
    case BattleActionStage::SwingEnd:
    case BattleActionStage::EnemyStrike: stepAttack(actor); return;
    case BattleActionStage::CastWindup:
    case BattleActionStage::CastNotice:
    case BattleActionStage::CastApproach:
    case BattleActionStage::CastImpact:
    case BattleActionStage::EnemyCast: stepCast(actor); return;
    case BattleActionStage::Recoil:
    case BattleActionStage::Retreat:
    case BattleActionStage::Effects:
    case BattleActionStage::CastEffects: stepActionRecovery(actor); return;
    case BattleActionStage::EscapeWindup:
    case BattleActionStage::EscapeNotice:
    case BattleActionStage::EscapeRoll:
    case BattleActionStage::PartyDeparture:
    case BattleActionStage::EnemyDepartureNotice:
    case BattleActionStage::EnemyDeparture:
    case BattleActionStage::EscapeRecoil:
    case BattleActionStage::EscapeFailed: stepEscape(actor); return;
    case BattleActionStage::SwitchOut:
    case BattleActionStage::SwitchIn: stepSwitch(actor); return;
    case BattleActionStage::Wait:
        if(++actionFrames == 10) {
            execute(actor);
            if(phase == BattlePhase::Running)
                enterActionStage(BattleActionStage::Effects);
            else
                completePresentation(actor);
        }
        return;
    case BattleActionStage::Idle: throw std::logic_error("An active battle action has no presentation");
    }
}
bool BattleRuntime::performSwitch(unsigned actor, unsigned incomingId) {
    if(actor >= state.clock.allyCount) return false;
    const auto found = std::find_if(reserveParty.begin(), reserveParty.end(),
                                    [&](const Character& member) { return member.id == incomingId && member.hp > 0; });
    if(found == reserveParty.end()) return false;
    const Character outgoing = state.participantRecord(actor);
    const Character incoming = *found;
    *found = outgoing;
    state.party[actor] = incoming;
    auto& unit = state.units[actor];
    unit.hp = incoming.hp;
    unit.maxHp = incoming.maxHp;
    unit.mp = incoming.mp;
    unit.ailment.clear();
    unit.guarding = false;
    unit.attackBoost = unit.attackWeaken = unit.defenseBoost = unit.defenseWeaken = unit.haste = unit.slow = 0;
    combat_traits::expireTacticMarks(state, actor);
    state.traitsFor(actor) = CombatantTraits{};
    if(const auto traitEntry = rules.definitions().characterTraits.find(incoming.id);
       traitEntry != rules.definitions().characterTraits.end()) {
        for(const auto& binding : traitEntry->second)
            if(incoming.level >= binding.minLevel) state.traitsFor(actor).bind(binding.id);
    }
    state.clock.rates[actor] = rules.atbRate(&state.party[actor], unit);
    menuMemory[actor] = {};
    view.prepareSwitchIn(state, actor);
    return true;
}
void BattleRuntime::stepSwitch(unsigned actor) {
    if(currentActionStage == BattleActionStage::SwitchOut) {
        if(playback().advanceMotion(BattleMotion::SwitchOut, state, actor) != BattleMotionProgress::Complete) return;
        const auto incoming = std::get<BattleSwitch>(active->action).incoming;
        if(performSwitch(actor, incoming)) {
            enterActionStage(BattleActionStage::SwitchIn);
        } else {
            view.cancelMotion(actor, true);
            completePresentation(actor);
        }
        return;
    }
    if(currentActionStage == BattleActionStage::SwitchIn) {
        if(playback().advanceMotion(BattleMotion::SwitchIn, state, actor) != BattleMotionProgress::Complete) return;
        const auto sw = std::get<BattleSwitch>(active->action);
        active->action = BattleAttack{ sw.target };
        prepareAttack(actor);
        if(lastAttackTarget >= state.units.size()) {
            completePresentation(actor);
            return;
        }
        switchedInDirectAttack[actor] = true;
        if(scratch.hit && scratch.critical) {
            view.criticalNotice(false);
            enterActionStage(BattleActionStage::AttackNotice);
        } else {
            startAttackMotion(actor);
        }
        return;
    }
    throw std::logic_error("Invalid switch presentation stage");
}
void BattleRuntime::startAttackMotion(unsigned actor) {
    if(state.units[actor].ally) {
        if(actor < 4 && switchedInDirectAttack[actor]) {
            switchedInDirectAttack[actor] = false;
            enterActionStage(BattleActionStage::StartSwing);
            return;
        }
        const bool isOpening = performing && performing->origin == StrikeOrigin::Opening;
        const unsigned weaponTier = actionModifiers.chargedSniperShot ? CombatantTraits::maxSharpArrowStacks
                                                                      : unsigned(state.traitsFor(actor).sharpArrows());
        view.beginAttackLeap(state, actor, isOpening, lastAttackTarget, weaponTier);
    } else if(attackGuarded && lastAttackTarget < state.units.size()) {
        view.beginGuardLeap(state, lastAttackTarget, attackOriginalTarget);
    }
    enterActionStage(state.units[actor].ally ? BattleActionStage::Leap : BattleActionStage::EnemyStrike);
    stepAttackMotion(actor);
}
void BattleRuntime::stepAttackMotion(unsigned actor) {
    const auto motion = currentActionStage == BattleActionStage::Leap ? BattleMotion::Leap : BattleMotion::EnemyStrike;
    if(playback().advanceMotion(motion, state, actor) != BattleMotionProgress::Complete) return;
    if(motion == BattleMotion::Leap) {
        enterActionStage(BattleActionStage::StartSwing);
        return;
    }
    requestAudio(view.attackSound(state, actor));
    applyAttackImpact(actor);
    enterActionStage(BattleActionStage::Effects);
}
void BattleRuntime::stepAttack(unsigned actor) {
    switch(currentActionStage) {
    case BattleActionStage::AttackWindup:
        if(++actionFrames == 10) {
            prepareAttack(actor);
            if(scratch.hit && scratch.critical) {
                view.criticalNotice(!state.units[actor].ally);
                enterActionStage(BattleActionStage::AttackNotice);
            } else
                startAttackMotion(actor);
        }
        return;
    case BattleActionStage::AttackNotice:
        if(++actionFrames == 32) {
            view.clearNotice();
            startAttackMotion(actor);
        }
        return;
    case BattleActionStage::Leap:
    case BattleActionStage::EnemyStrike: stepAttackMotion(actor); return;
    case BattleActionStage::StartSwing: {
        const bool combo =
            performing && performing->origin == StrikeOrigin::FollowUp && view.hasComboClip(state, actor);
        view.pose(state, actor, combo ? "combo" : "attack");
        if(!performing && attackWillDetonate) view.beginTraitAttack(state, actor, true);
        enterActionStage(BattleActionStage::SwingSound);
        return;
    }
    case BattleActionStage::SwingSound:
        if(reached(BattleCue::AttackSound, actor)) {
            requestAudio(view.attackSound(state, actor));
            enterActionStage(BattleActionStage::SwingHit);
        }
        return;
    case BattleActionStage::SwingHit: {
        const auto contact = playback().feedback(BattleCue::AttackContact, state, actor);
        if(contact != BattleFeedback::Pending) {
            if(attackRetriedAfterMiss && !playingRetryArrow && view.hasRetryClip(state, actor)) {
                view.hurt(state, lastAttackTarget, false);
                view.popup(state, lastAttackTarget, 0, 5);
                playingRetryArrow = true;
                scratch = retriedScratch;
                view.pose(state, actor, "retry");
                enterActionStage(BattleActionStage::SwingSound);
                return;
            }
            const bool finishClip =
                contact == BattleFeedback::FollowThrough || (performing && performing->isQimouFollowUp);
            applyAttackImpact(actor);
            if(!finishClip && hasQueuedFollowUp(actor, false)) {
                continueFollowUpInPlace(actor);
                return;
            }
            if(!finishClip && !state.units[actor].outOfFight()) view.pose(state, actor, "idle");
            enterActionStage(finishClip ? BattleActionStage::SwingEnd : BattleActionStage::Recoil);
        }
        return;
    }
    case BattleActionStage::SwingEnd: {
        const auto clip = playback().feedback(BattleCue::AttackClipComplete, state, actor);
        if(clip == BattleFeedback::Pending) return;
        if(clip != BattleFeedback::Interrupted && hasQueuedFollowUp(actor, false)) {
            continueFollowUpInPlace(actor);
            return;
        }
        if(clip != BattleFeedback::Interrupted) view.pose(state, actor, "idle");
        enterActionStage(BattleActionStage::Recoil);
        return;
    }
    default: throw std::logic_error("Invalid attack presentation stage");
    }
}
void BattleRuntime::stepCast(unsigned actor) {
    const auto& unit = state.units[actor];
    switch(currentActionStage) {
    case BattleActionStage::CastWindup:
        if(++actionFrames == 10) {
            const auto& action = active->action;
            if(const auto* item = std::get_if<BattleItem>(&action))
                view.castNotice(item->reservation.item, true, false);
            else
                view.castNotice(std::get<BattleSkill>(action).id, false, !unit.ally);
            enterActionStage(BattleActionStage::CastNotice);
        }
        return;
    case BattleActionStage::CastNotice:
        if(++actionFrames == 32) {
            view.clearNotice();
            if(unit.ally) {
                enterActionStage(BattleActionStage::CastApproach);
            } else {
                view.markEnemyCaster(actor);
                enterActionStage(BattleActionStage::EnemyCast);
            }
        }
        return;
    case BattleActionStage::CastApproach:
        if(actionFrames++ == 0) {
            view.pose(state, actor, "cast_walk");
            return;
        }
        if(playback().advanceMotion(BattleMotion::CastApproach, state, actor) == BattleMotionProgress::Complete) {
            if(!std::holds_alternative<BattleItem>(active->action) || !view.beginItemCast(state, actor))
                view.pose(state, actor, "cast");
            enterActionStage(BattleActionStage::CastImpact);
        }
        return;
    case BattleActionStage::CastImpact:
        if(!reached(BattleCue::EffectsComplete)) return;
        execute(actor);
        if(phase == BattlePhase::Running)
            enterActionStage(BattleActionStage::CastEffects);
        else {
            view.pose(state, actor, "idle");
            view.resetCastPosition(actor);
            completePresentation(actor);
        }
        return;
    case BattleActionStage::EnemyCast:
        if(playback().advanceMotion(BattleMotion::EnemyCast, state, actor) == BattleMotionProgress::Complete) {
            execute(actor);
            if(phase == BattlePhase::Running)
                enterActionStage(BattleActionStage::Effects);
            else
                completePresentation(actor);
        }
        return;
    default: throw std::logic_error("Invalid cast presentation stage");
    }
}
void BattleRuntime::stepActionRecovery(unsigned actor) {
    if(currentActionStage == BattleActionStage::Recoil) {
        if(lastAttackTarget < 8 && !reached(BattleCue::RecoilComplete, lastAttackTarget)) return;
        if(hasQueuedFollowUp(actor, false) && derivedActions.front().isQimouFollowUp) {
            if(reached(BattleCue::EffectsComplete)) continueFollowUpInPlace(actor);
            return;
        }
        if(state.units[actor].outOfFight() || !view.isAtAttackPosition(actor)) {
            view.cancelMotion(actor, true);
            enterActionStage(BattleActionStage::Effects);
        } else {
            view.pose(state, actor, "retreat");
            enterActionStage(BattleActionStage::Retreat);
        }
        return;
    }
    if(currentActionStage == BattleActionStage::Retreat) {
        if(playback().advanceMotion(BattleMotion::Retreat, state, actor) == BattleMotionProgress::Complete) {
            view.pose(state, actor, "idle");
            enterActionStage(BattleActionStage::Effects);
        }
        return;
    }
    if(!reached(BattleCue::EffectsComplete)) return;
    resolvePendingItem(actor);
    resolvePendingSkill();
    if(!reached(BattleCue::EffectsComplete)) return;
    if(currentActionStage == BattleActionStage::Effects) {
        completePresentation(actor);
        return;
    }
    if(phase != BattlePhase::Running) {
        view.pose(state, actor, "idle");
        view.cancelMotion(actor, true);
        completePresentation(actor);
        return;
    }
    if(hasQueuedFollowUp(actor, true)) {
        continueFollowUpInPlace(actor);
        return;
    }
    view.pose(state, actor, "retreat");
    enterActionStage(BattleActionStage::Retreat);
}
bool BattleRuntime::hasQueuedFollowUp(unsigned actor, bool cast) const {
    const auto& unit = state.units[actor];
    if(performing || derivedActions.empty() || !unit.ally || unit.actionInterrupted()) return false;
    const auto& strike = derivedActions.front();
    if(strike.actor != actor || strike.sourceSerial != actingSerial || strike.tactic.has_value() != cast ||
       strike.origin != StrikeOrigin::FollowUp)
        return false;
    if(!cast && !strike.isQimouFollowUp && (!view.hasComboClip(state, actor) || !view.isAtAttackPosition(actor)))
        return false;
    auto policy = cast ? rules.skillTargetPolicy(*strike.tactic) : TargetPolicy{};
    if(!cast && unit.ailment.has(CombatStatus::Confusion)) policy.side = TargetSide::Ally;
    if(strike.targetPolicy == StrikeTargetPolicy::RequireOriginal)
        return strike.target && policy.accepts(state, actor, *strike.target);
    if(strike.targetPolicy == StrikeTargetPolicy::ReplaceOriginal)
        return selectTarget(actor, policy, strike.target).has_value();
    return !policy.candidates(state, actor).empty();
}
void BattleRuntime::continueFollowUpInPlace(unsigned actor) {
    completePresentation(actor);
    if(phase == BattlePhase::Running && startDerivedAction(true)) return;
    view.cancelMotion(actor, true);
    if(phase == BattlePhase::Running) {
        if(!state.units[actor].outOfFight()) view.pose(state, actor, "idle");
        settleActionChainRecovery(actor);
    }
}
bool BattleRuntime::startDerivedAction(bool inPlace) {
    do {
        if(derivedActions.empty()) return false;
        const DerivedAction strike = derivedActions.front();
        derivedActions.erase(derivedActions.begin());
        auto& actorUnit = state.units[strike.actor];
        if(actorUnit.unavailable() || (inPlace && actorUnit.actionInterrupted())) continue;
        TargetPolicy policy = strike.tactic ? rules.skillTargetPolicy(*strike.tactic) : TargetPolicy{};
        if(!strike.tactic && actorUnit.ailment.has(CombatStatus::Confusion)) policy.side = TargetSide::Ally;
        auto target = strike.target;
        if(strike.targetPolicy == StrikeTargetPolicy::RequireOriginal) {
            if(!target || !policy.accepts(state, strike.actor, *target)) continue;
        } else if(strike.targetPolicy == StrikeTargetPolicy::ReplaceOriginal) {
            target = selectTarget(strike.actor, policy, target);
            if(!target) continue;
        } else if(policy.candidates(state, strike.actor).empty())
            continue;
        active = BattleCommand{ strike.actor, BattleAttack{ target } };
        if(strike.tactic)
            active->action = BattleSkill{ strike.isSpecial ? BattleSkillKind::Special : BattleSkillKind::Tactic,
                                          *strike.tactic, target };
        performing = strike;
        if(inPlace && !strike.tactic) {
            diagnose("action " + slotName(strike.actor) + " attack ->" + slotName(target.value_or(8)) + " (follow-up)");
            lastAttackTarget = 8;
            actingSerial = strike.sourceSerial ? strike.sourceSerial : ++actionSerial;
            actionModifiers = {};
            prepareAttack(strike.actor);
            enterActionStage(BattleActionStage::StartSwing);
        } else if(inPlace) {
            diagnose("action " + slotName(strike.actor) + " tactic/special " + std::to_string(*strike.tactic) +
                     " (follow-up)");
            actingSerial = strike.sourceSerial ? strike.sourceSerial : ++actionSerial;
            actionModifiers = {};
            if(!view.beginFollowUpCast(state, strike.actor)) view.pose(state, strike.actor, "cast");
            enterActionStage(BattleActionStage::CastImpact);
        } else {
            startPresentation(strike.actor);
        }
        return true;
    } while(!inPlace);
    return false;
}
} // namespace tt
