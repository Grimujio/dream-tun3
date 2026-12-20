#include "tt/battle/battle.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace tt {
BattleRuntime::BattleRuntime(const Content& c, BattlePresentationDriver* driver)
    : rules(c.combatCatalog()), view(c), presentationOverride(driver) {}
void BattleRuntime::beginPrepared(CombatSetup candidate, CombatRandom clock) {
    if(!rules.definitions().encounter(candidate.kind).enabled)
        throw std::runtime_error("Disabled encounter ID: " + std::to_string(candidate.kind));
    view.begin(candidate);
    view.beginOpening();
    state = std::move(candidate);
    random = clock;
    queuedActions = {};
    active.reset();
    pendingSkill.reset();
    pendingItem.reset();
    scratch = {};
    goldReward = xpReward = 0;
    reserveParty.clear();
    elapsed = actionsCompleted = 0;
    phase = BattlePhase::Opening;
    outcome = BattlePhase::Inactive;
    inventory = nullptr;
    lootRewards.clear();
    audioRequests.clear();
    enterActionStage(BattleActionStage::Idle);
    lastAttackTarget = 8;
    attackOriginalTarget = 8;
    attackGuarded = attackRetriedAfterMiss = playingRetryArrow = false;
    retriedScratch = {};
    attackWillDetonate = false;
    switchedInDirectAttack = {};
    pendingGuardCounter.reset();
    settlementEventLog.clear();
    diagnostic.clear();
    std::string roster = "battle start";
    for(unsigned slot = 0; slot < state.units.size(); ++slot) {
        const auto& unit = state.units[slot];
        if(!unit.active) continue;
        roster += ' ' + slotName(slot) + '=' + std::to_string(unit.hp) + '/' + std::to_string(unit.maxHp) + " mp" +
                  std::to_string(unit.mp);
    }
    diagnostic.push_back(roster);
    derivedActions.clear();
    performing.reset();
    actionSerial = actingSerial = 0;
    actionModifiers = {};
    pendingAtbRewards = {};
    menuMemory = {};
    targetMenuInitialized = false;
    menuConfirmRepeat = 0;
    menuCursor = {};
    enemyCursor = {};
    menuPresentation = {};
    menuCommand.reset();
    for(unsigned i = 0; i < 4; ++i) initialEnemyHp[i] = state.units[i + 4].hp;
}
bool BattleRuntime::canTarget(unsigned actor, unsigned target, const TargetPolicy& policy) const {
    return policy.accepts(state, actor, target);
}
std::optional<unsigned> BattleRuntime::preferredTarget(unsigned actor, const TargetPolicy& policy) const {
    return selectTarget(actor, policy, menuMemory.at(actor).targetSlot);
}
std::optional<unsigned> BattleRuntime::selectTarget(unsigned actor, const TargetPolicy& policy,
                                                    std::optional<unsigned> remembered) const {
    if(remembered && policy.accepts(state, actor, *remembered)) return remembered;
    if(policy.side == TargetSide::Ally && policy.accepts(state, actor, actor)) return actor;
    const auto eligible = policy.candidates(state, actor);
    if(eligible.empty()) return std::nullopt;
    if(state.units[eligible.front()].ally) return eligible.front();
    return *std::min_element(eligible.begin(), eligible.end(),
                             [&](unsigned a, unsigned b) { return initialEnemyHp[a - 4] < initialEnemyHp[b - 4]; });
}
bool BattleRuntime::moveTarget(unsigned actor, unsigned& target, const TargetPolicy& policy,
                               InputActions pressed) const {
    const bool partySide = state.units.at(actor).ally == (policy.side == TargetSide::Ally);
    const unsigned first = partySide ? 0 : 4;
    unsigned seat = target >= first && target < first + 4 ? target - first : 0;
    const bool forward = partySide ? pressed.any(InputAction::South | InputAction::East)
                                   : !pressed.any(InputAction::North | InputAction::West);
    for(unsigned i = 0; i < 4; ++i) {
        seat = (seat + (forward ? 1 : 3)) % 4;
        const unsigned candidate = first + seat;
        if(policy.accepts(state, actor, candidate)) {
            const bool changed = target != candidate;
            target = candidate;
            return changed;
        }
    }
    return false;
}
std::vector<unsigned> BattleRuntime::resolveTargets(unsigned actor, const TargetPolicy& policy,
                                                    std::optional<unsigned> selected) {
    if(policy.shape == TargetShape::Group) return policy.candidates(state, actor);
    if(!selected) {
        const auto eligible = policy.candidates(state, actor);
        if(eligible.empty()) return {};
        return { eligible[random.spellTarget(unsigned(eligible.size()))] };
    }
    if(policy.accepts(state, actor, *selected, TargetUse::Resolution)) return { *selected };
    if(policy.side == TargetSide::Opponent) {
        if(const auto replacement = selectTarget(actor, policy, std::nullopt)) return { *replacement };
    }
    return {};
}
std::vector<unsigned> BattleRuntime::living(bool allies) const {
    std::vector<unsigned> result;
    unsigned start = allies ? 0 : 4, count = allies ? state.clock.allyCount : state.clock.enemyCount;
    for(unsigned slot = start; slot < start + count; ++slot)
        if(state.units[slot].active && !state.units[slot].unavailable()) result.push_back(slot);
    return result;
}
std::vector<unsigned> BattleRuntime::readyAllies() const {
    std::vector<unsigned> result;
    if(phase != BattlePhase::Running) return result;
    for(unsigned i = 0; i < state.clock.allyCount; ++i)
        if(state.clock.ready(i) && !state.clock.queued(i)) result.push_back(i);
    std::stable_sort(result.begin(), result.end(),
                     [&](unsigned a, unsigned b) { return state.clock.readyRanks[a] < state.clock.readyRanks[b]; });
    return result;
}
bool BattleRuntime::canChooseCommand(unsigned actor) const {
    return phase == BattlePhase::Running && actor < state.clock.allyCount && state.units[actor].canChoose() &&
           state.clock.ready(actor) && !state.clock.queued(actor);
}
std::optional<unsigned> BattleRuntime::skillCost(unsigned actor, BattleSkillKind kind, unsigned skill) const {
    if(!rules.definitions().hasSkill(skill)) return std::nullopt;
    const auto& definition = rules.skill(skill);
    if(definition.operation == SkillOperation::Unavailable) return std::nullopt;
    const auto& character = state.party[actor];
    const unsigned cost = kind == BattleSkillKind::Tactic
                              ? combat_traits::tacticMpCost(state, rules.definitions(), actor, definition.mpCost)
                              : definition.mpCost;
    if(cost > state.units[actor].mp) return std::nullopt;
    if(kind == BattleSkillKind::Special) {
        if(character.recoveryMeter < 33) return std::nullopt;
        const auto moves = rules.specialSkills(character);
        if(std::find(moves.begin(), moves.end(), skill) == moves.end()) return std::nullopt;
    } else if(state.units[actor].ailment.has(CombatStatus::Silence) ||
              std::find(character.tactics.begin(), character.tactics.end(), skill) == character.tactics.end())
        return std::nullopt;
    return cost;
}
std::optional<BattleItemChoice> BattleRuntime::itemChoice(unsigned actor, InventoryEntryReference entry) const {
    if(!canChooseCommand(actor) || !inventory || hasPendingItemReservation(actor)) return std::nullopt;
    const auto selected = inventory->entry(entry);
    if(!selected || selected->empty() || !selected->quantity) return std::nullopt;
    const auto* definition = rules.battleItem(selected->item);
    if(!definition || definition->operation == BattleItemOperation::Unavailable) return std::nullopt;
    const auto policy = definition->targets;
    if(policy.candidates(state, actor).empty()) return std::nullopt;
    return BattleItemChoice{ entry, selected->item, selected->quantity, policy };
}
bool BattleRuntime::isReserveClaimed(unsigned characterId, unsigned ignoreActor) const {
    const auto claims = [characterId](const BattleAction& action) {
        const auto* sw = std::get_if<BattleSwitch>(&action);
        return sw && sw->incoming == characterId;
    };
    if((menuCommand && menuCommand->actor != ignoreActor && claims(menuCommand->action)) ||
       (active && active->actor != ignoreActor && claims(active->action)))
        return true;
    for(unsigned slot = 0; slot < state.clock.allyCount; ++slot) {
        if(slot != ignoreActor && state.clock.queued(slot) && claims(queuedActions[slot])) return true;
    }
    return false;
}
BattleCommandOptions BattleRuntime::availableCommands(unsigned actor) const {
    BattleCommandOptions options;
    if(!canChooseCommand(actor)) return options;
    const auto& character = state.party[actor];
    for(auto id : character.tactics)
        if(const auto cost = skillCost(actor, BattleSkillKind::Tactic, id);
           cost && !rules.skillTargetPolicy(id).candidates(state, actor).empty())
            options.tactics.push_back({ id, *cost });
    if(character.recoveryMeter >= 33)
        for(auto id : rules.specialSkills(character))
            if(skillCost(actor, BattleSkillKind::Special, id) &&
               !rules.skillTargetPolicy(id).candidates(state, actor).empty())
                options.special.push_back({ id, 0 });
    if(inventory)
        for(const auto& entry : inventory->entries())
            if(!entry.empty())
                if(const auto item = itemChoice(actor, inventory->referenceAt(entry.slot)))
                    options.items.push_back(*item);
    for(const auto& member : reserveParty)
        if(member.id && member.hp > 0 && !isReserveClaimed(member.id, actor))
            options.reserves.push_back({ member.id, member.hp, member.maxHp, member.level });
    options.enabled = { !TargetPolicy{}.candidates(state, actor).empty(),
                        !options.tactics.empty(),
                        !options.special.empty(),
                        !options.items.empty(),
                        true,
                        rules.canEscape(state.kind),
                        !options.reserves.empty() };
    return options;
}
bool BattleRuntime::command(const BattleCommand& cmd, bool deferUntilMenuCloses) {
    if(!canChooseCommand(cmd.actor) || (menuCommand && menuCommand->actor == cmd.actor) ||
       std::holds_alternative<BattleWait>(cmd.action) || std::holds_alternative<BattleItem>(cmd.action))
        return false;
    if(std::holds_alternative<BattleEscape>(cmd.action) && !rules.canEscape(state.kind)) return false;
    if(const auto* sw = std::get_if<BattleSwitch>(&cmd.action)) {
        if(!sw->incoming || isReserveClaimed(sw->incoming, cmd.actor)) return false;
        if(sw->target && !canTarget(cmd.actor, *sw->target, TargetPolicy{})) return false;
        const auto found = std::find_if(reserveParty.begin(), reserveParty.end(), [&](const Character& member) {
            return member.id == sw->incoming && member.hp > 0;
        });
        if(found == reserveParty.end()) return false;
    }
    if(const auto* attack = std::get_if<BattleAttack>(&cmd.action);
       attack && (!attack->target || !canTarget(cmd.actor, *attack->target, TargetPolicy{})))
        return false;
    if(const auto* skill = std::get_if<BattleSkill>(&cmd.action);
       skill && (!skill->target || !skillCost(cmd.actor, skill->kind, skill->id) ||
                 !canTarget(cmd.actor, *skill->target, rules.skillTargetPolicy(skill->id))))
        return false;
    if(deferUntilMenuCloses) {
        if(menuCommand) return false;
        menuCommand = cmd;
        return true;
    }
    return queueAlly(cmd);
}
bool BattleRuntime::queueAlly(const BattleCommand& cmd) {
    if(!state.clock.queueAlly(cmd.actor, cmd.action, queuedActions)) return false;
    if(!std::holds_alternative<BattleGuard>(cmd.action)) state.units[cmd.actor].guarding = false;
    return true;
}
bool BattleRuntime::commandItem(unsigned actor, unsigned target, InventoryEntryReference entry,
                                bool deferUntilMenuCloses) {
    const auto selected = itemChoice(actor, entry);
    if(!selected || !canTarget(actor, target, selected->targets)) return false;
    if(deferUntilMenuCloses && menuCommand) return false;
    const auto reservation = inventory->reserve(selected->entry.slot);
    if(!reservation) throw std::runtime_error("Validated battle item could not be reserved");
    BattleCommand cmd{ actor, BattleItem{ target, *reservation } };
    if(deferUntilMenuCloses) {
        menuCommand = cmd;
        return true;
    }
    if(queueAlly(cmd)) return true;
    releaseItem(cmd.action);
    return false;
}
void BattleRuntime::finishMenuCommand() {
    if(!menuCommand) return;
    auto cmd = *menuCommand;
    menuCommand.reset();
    const auto* skill = std::get_if<BattleSkill>(&cmd.action);
    if(!canChooseCommand(cmd.actor) || (skill && !skillCost(cmd.actor, skill->kind, skill->id)) || !queueAlly(cmd))
        releaseItem(cmd.action);
}
bool BattleRuntime::hasPendingItemReservation(unsigned actor) const {
    const auto* queued = std::get_if<BattleItem>(&queuedActions.at(actor));
    if(queued && queued->reservation.token) return true;
    const auto* closing =
        menuCommand && menuCommand->actor == actor ? std::get_if<BattleItem>(&menuCommand->action) : nullptr;
    return closing && closing->reservation.token;
}
void BattleRuntime::releaseItem(BattleAction& action) {
    auto* item = std::get_if<BattleItem>(&action);
    if(!item || !item->reservation.token) return;
    if(!inventory) throw std::runtime_error("Missing reserved inventory");
    inventory->release(item->reservation);
    item->reservation = {};
}
void BattleRuntime::refundItem(unsigned actor) {
    releaseItem(queuedActions.at(actor));
    if(active && active->actor == actor) releaseItem(active->action);
    if(menuCommand && menuCommand->actor == actor) releaseItem(menuCommand->action);
}
void BattleRuntime::refundItems() {
    for(unsigned i = 0; i < 4; ++i) refundItem(i);
}
void BattleRuntime::step(InputActions pressed) {
    if(phase == BattlePhase::Inactive || phase == BattlePhase::Finished) return;
    try {
        ++elapsed;
        random.clockStep();
        if(phase == BattlePhase::Opening) {
            if(!view.stepOpening()) {
                phase = BattlePhase::Running;
                // Trait hook between the opening and regular scheduling; the
                // strikes present as real actions but never consume ATB.
                std::vector<std::pair<unsigned, unsigned>> openingIntimidations;
                combat_traits::battleStart(state, rules.definitions(), random, elapsed, 0, derivedActions,
                                           &openingIntimidations);
                for(const auto& [actorSlot, targetSlot] : openingIntimidations)
                    view.openingIntimidate(state, actorSlot, targetSlot);
            }
            return;
        }
        view.step(state, random.presentationPhase());
        for(auto sound : view.soundRequests) requestAudio(sound);
        view.soundRequests.clear();
        if(pendingGuardCounter) {
            const auto counter = *pendingGuardCounter;
            const bool hitNow = view.consumeGuardCounterHit(counter.guardSlot);
            const bool fallback =
                !view.hasActiveGuardLeap(counter.guardSlot) || state.units[counter.guardSlot].outOfFight();
            if(hitNow || fallback) {
                pendingGuardCounter.reset();
                if(counter.strike) {
                    if((hitNow || fallback) && !state.units[counter.guardSlot].outOfFight() &&
                       state.units[counter.targetSlot].hp && !state.units[counter.targetSlot].outOfFight()) {
                        resolveGuardCounterStrike(counter.guardSlot, counter.targetSlot, *counter.strike, hitNow);
                    }
                } else if(hitNow && state.units[counter.targetSlot].hp &&
                          !state.units[counter.targetSlot].outOfFight()) {
                    requestAudio(view.attackSound(state, counter.guardSlot));
                    view.attackImpact(state, counter.guardSlot, counter.targetSlot);
                    change({ counter.targetSlot, counter.amount, CombatChange::DamageHp }, RecoverySource::None,
                           counter.guardSlot, true, "trait-reflect");
                } else if(fallback && !state.units[counter.guardSlot].outOfFight() &&
                          state.units[counter.targetSlot].hp && !state.units[counter.targetSlot].outOfFight()) {
                    change({ counter.targetSlot, counter.amount, CombatChange::DamageHp }, RecoverySource::None,
                           counter.guardSlot, true, "trait-reflect");
                }
            }
        }
        if(phase != BattlePhase::Running) {
            stepOutcome(pressed);
            return;
        }
        for(unsigned i = 0; i < state.clock.allyCount; ++i)
            if(hasPendingItemReservation(i)) {
                const bool closingMenu = menuCommand && menuCommand->actor == i;
                if(!state.units[i].unavailable() && (state.clock.queued(i) || closingMenu)) continue;
                refundItem(i);
                if(state.units[i].unavailable())
                    state.clock.remove(i);
                else
                    state.clock.interrupt(i);
                if(closingMenu) menuCommand.reset();
            }
        state.clock.step(state.units, queuedActions);
        for(unsigned i = 0; i < state.clock.allyCount; ++i) {
            auto& c = state.party[i];
            if(c.recoveryMeter < 33 && c.recoveryQueue) {
                --c.recoveryQueue;
                ++c.recoveryMeter;
            }
        }
        rules.chooseEnemyAction(state, queuedActions, random,
                                performing ? std::optional<unsigned>(performing->actor) : std::nullopt);
        if(!active) {
            bool guardLeapActive = pendingGuardCounter.has_value();
            for(unsigned i = 0; i < state.clock.allyCount && !guardLeapActive; ++i)
                if(view.hasActiveGuardLeap(i)) guardLeapActive = true;
            if(!guardLeapActive && reached(BattleCue::EffectsComplete)) {
                checkOutcome();
                if(phase == BattlePhase::Running && !startDerivedAction()) {
                    if(const auto actor = state.clock.acquire()) {
                        active = BattleCommand{ *actor, std::exchange(queuedActions[*actor], BattleWait{}) };
                        startPresentation(*actor);
                    }
                }
            }
        } else
            stepPresentation(active->actor);
    } catch(const std::exception& e) {
        view.end();
        throw std::runtime_error("Battle step, formation " + std::to_string(state.kind) + ", frame " +
                                 std::to_string(elapsed) + ": " + e.what());
    }
}
} // namespace tt
