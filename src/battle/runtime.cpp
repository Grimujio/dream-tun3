#include "tt/battle/battle.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
BattleRuntime::BattleRuntime(const Content& c, BattlePresentationDriver* driver)
    : rules(c.combatCatalog()), view(c), presentationOverride(driver) {}
void BattleRuntime::beginPrepared(CombatSetup candidate, CombatRandom clock) {
    view.begin(candidate);
    view.beginOpening();
    state = std::move(candidate);
    random = clock;
    actions = {};
    active.reset();
    pendingSkill.reset();
    pendingItem.reset();
    scratch = {};
    goldReward = xpReward = 0;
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
    attackPreRolledBonus.reset();
    pendingGuardCounter.reset();
    settlementEventLog.clear();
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
    const auto& skills = rules.definitions().skills;
    if(!skill || skill >= skills.size()) return std::nullopt;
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
    if(!canChooseCommand(actor) || !inventory || hasReservedItem(actor)) return std::nullopt;
    const auto selected = inventory->entry(entry);
    if(!selected || selected->empty() || !selected->quantity) return std::nullopt;
    const auto* definition = rules.battleItem(selected->item);
    if(!definition || definition->operation == BattleItemOperation::Unavailable) return std::nullopt;
    const auto policy = definition->targets;
    if(policy.candidates(state, actor).empty()) return std::nullopt;
    return BattleItemChoice{ entry, selected->item, selected->quantity, policy };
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
    options.enabled = { !TargetPolicy{}.candidates(state, actor).empty(),
                        !options.tactics.empty(),
                        !options.special.empty(),
                        !options.items.empty(),
                        true,
                        rules.canEscape(state.kind) };
    return options;
}
bool BattleRuntime::command(const BattleCommand& cmd, bool deferUntilMenuCloses) {
    if(!canChooseCommand(cmd.actor) || (menuCommand && menuCommand->actor == cmd.actor) ||
       std::holds_alternative<BattleWait>(cmd.action) || std::holds_alternative<BattleItem>(cmd.action))
        return false;
    if(std::holds_alternative<BattleEscape>(cmd.action) && !rules.canEscape(state.kind)) return false;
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
    if(!state.clock.queueAlly(cmd.actor, cmd.action, actions)) return false;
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
bool BattleRuntime::hasReservedItem(unsigned actor) const {
    const auto* queued = std::get_if<BattleItem>(&actions.at(actor));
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
    releaseItem(actions.at(actor));
    if(menuCommand && menuCommand->actor == actor) releaseItem(menuCommand->action);
}
void BattleRuntime::refundItems() {
    for(unsigned i = 0; i < 4; ++i) refundItem(i);
}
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
    const auto amount = definition.amount;
    for(auto target : pending.targets) {
        if(state.units[target].outOfFight()) continue;
        // Recovery traits boost item healing; a full restore and the revive
        // path keep their original fixed amounts.
        const auto healedHp = definition.fullHp ? state.party[target].maxHp : amount;
        const auto healedMp = definition.fullMp ? state.party[target].maxMp : amount;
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
    const auto power = performing ? performing->action.powerPercent : 100;
    const auto& skill = rules.skill(pending.skill);
    const auto& caster = state.units[pending.actor];
    std::optional<uint64_t> itemPower;
    if(pending.fromItem && caster.ally && skill.operation == SkillOperation::ElementalDamage) {
        const auto& character = state.party[pending.actor];
        const auto intelligence =
            combat_arithmetic::adjusted(character.intelligence, rules.equipmentStats(character).intelligence);
        itemPower = combat_traits::itemAttackPower(state, rules.definitions(), random, pending.actor, elapsed,
                                                   skill.offensivePower, intelligence);
    }
    auto result = rules.resolveSkill(state, pending.actor, pending.skill, pending.targets, random, pending.fromItem,
                                     power, itemPower);
    std::optional<SpellResolution> baseResult;
    if(pending.fromItem && skill.operation == SkillOperation::ElementalDamage && itemPower &&
       *itemPower > skill.offensivePower)
        baseResult = rules.resolveSkill(state, pending.actor, pending.skill, pending.targets, random, pending.fromItem,
                                        power, std::nullopt);
    for(auto target : deadTargets)
        if(!state.units[target].outOfFight()) view.pose(state, target, "standing");
    const bool heal = skill.operation == SkillOperation::Heal;
    const auto* cast = std::get_if<BattleSkill>(&actions[pending.actor]);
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
            if(!state.units[effect.target].outOfFight())
                landedTargets.push_back({ effect.target, lost && effect.amount < before });
            applyDefenseReflection(pending.actor, effect.target, lost);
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
        combat_traits::qimouFollowUp(state, rules.definitions(), random, pending.actor, pending.skill,
                                     origin == DamageOrigin::Special, singleTarget, hasEligible, elapsed, actingSerial,
                                     derivedActions);
    }
    for(auto target : result.misses) view.popup(state, target, 0, 5);
    if(result.escaped) beginOutcome(BattlePhase::Escaped);
}
void BattleRuntime::change(const SpellEvent& event, RecoverySource source, unsigned sourceUnit, bool showPopup) {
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
    if(sourceUnit < state.units.size()) {
        const auto& attacker = state.units[sourceUnit];
        if(attacker.ally != unit.ally && !attacker.unavailable()) {
            const auto points = combat_traits::enemyDown(state, rules.definitions(), random, sourceUnit, elapsed);
            auto& pending = pendingAtbRewards[sourceUnit];
            pending = std::min<unsigned>(CombatClock::fullMeter, pending + points);
        }
    }
    view.ko(applied.target);
    state.clock.remove(applied.target);
    if(!unit.ally) {
        if(state.useFormationRewards) {
            const auto& reward = state.enemyRewards[applied.target - 4];
            goldReward += reward.gold;
            xpReward = checkedAdd(xpReward, reward.xp);
        } else {
            goldReward += rules.enemy(unit.enemyId).goldReward;
            xpReward = checkedAdd(xpReward, rules.enemy(unit.enemyId).xpReward);
        }
        unit.active = false;
    } else
        refundItem(applied.target);
}
void BattleRuntime::execute(unsigned actor) {
    auto& unit = state.units[actor];
    auto& action = actions[actor];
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
void BattleRuntime::prepareAttack(unsigned actor) {
    auto& unit = state.units[actor];
    const auto& attack = std::get<BattleAttack>(actions[actor]);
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
        combat_traits::resolveAttack(state, rules.definitions(), random, actor, target, elapsed, resolved, &guardTrait);
    actionModifiers = resolved;
    attackOriginalTarget = target;
    attackGuarded = substituted != target;
    attackRetriedAfterMiss = playingRetryArrow = false;
    retriedScratch = {};
    attackPreRolledBonus.reset();
    const auto& defender = state.units[substituted];
    const auto checkAttack = [&](CombatRandom::Attack attempt) {
        if(unit.ally)
            rules.partyPower(state.party[actor], unit, attempt, scratch, resolved.criticalChancePoints);
        else {
            const auto level = defender.ally ? state.party[substituted].level : rules.enemy(defender.enemyId).level;
            rules.enemyPower(unit, level, attempt, scratch, resolved.criticalChancePoints);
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
        attackPreRolledBonus =
            combat_traits::preRollRemainingHpDamage(state, rules.definitions(), random, actor, elapsed);
    lastAttackTarget = substituted;
}
void BattleRuntime::applyAttackImpact(unsigned actor) {
    if(lastAttackTarget >= state.units.size()) return;
    auto& unit = state.units[actor];
    TargetPolicy policy;
    const bool confused = unit.ailment.has(CombatStatus::Confusion);
    if(confused) policy.side = TargetSide::Ally;
    if(performing && performing->action.targetPolicy == StrikeTargetPolicy::RequireOriginal &&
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
        combat_traits::sealOnNormalHit(state, rules.definitions(), random, actor, target, elapsed, actingSerial);
        const DamageContext hit{
            actor,        target, performing ? DamageOrigin::DerivedAttack : DamageOrigin::NormalAttack,
            scratch.type, false,  performing ? std::nullopt : std::optional<unsigned>{ actingSerial }
        };
        DamageSettlementDetail primaryDetail{};
        resolvePhysicalDamage(hit, scratch, &primaryDetail);
        if(performing && performing->action.powerPercent != 100)
            scratch.damage =
                scratch.damage
                    ? std::max<uint64_t>(1, combat_arithmetic::percent(scratch.damage, performing->action.powerPercent))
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
                                           scratch.critical && actionModifiers.criticalPiercePercent > 0,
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
            change({ actor, reflection, CombatChange::DamageHp }, RecoverySource::None, target);
        // Trait hooks after the actual damage: lifesteal and follow-up strikes
        // on the attacker, counters and trait reflection on the defender.
        uint64_t traitReflected = 0;
        NormalAttackEffects effects;
        const auto origin = performing ? performing->action.origin : StrikeOrigin::ActiveAttack;
        if(!unit.outOfFight()) {
            effects = combat_traits::attackLanded(state, rules.definitions(), random, actor, target, lost, origin,
                                                  elapsed, actingSerial);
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
        }
        uint64_t guardCounterDamage = 0;
        if(traitReflected && unit.hp && !unit.outOfFight()) {
            if(guardedActual && !defender.outOfFight())
                guardCounterDamage += traitReflected;
            else
                change({ actor, traitReflected, CombatChange::DamageHp }, RecoverySource::None, target);
        }
        if(guardedActual && !defender.outOfFight()) {
            const auto& source = state.units[actor];
            if(lost && source.hp && !source.outOfFight() && !state.traitsFor(target).bindings().empty()) {
                const auto reflected = combat_traits::defenseReflection(
                    state, rules.definitions(), random, target, combatantDefense(target), elapsed, actingSerial);
                if(reflected) guardCounterDamage += reflected;
            }
            if(guardCounterDamage) {
                pendingGuardCounter = PendingGuardCounter{ target, actor, guardCounterDamage };
                view.triggerGuardCounter(state, target);
            }
        } else {
            applyDefenseReflection(actor, target, lost);
        }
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
        combat_traits::qimouFollowUp(state, rules.definitions(), random, actor, std::nullopt, false, target,
                                     hasEligible, elapsed, actingSerial, derivedActions);
    }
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
    const auto extra =
        combat_traits::bonusAfterNormalAttack(state, catalog, random, hit.attacker, hit.defender, totalStrength,
                                              combatantDefense(hit.attacker), elapsed, attackPreRolledBonus);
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
void BattleRuntime::applyDefenseReflection(unsigned attacker, unsigned defender, uint64_t lost) {
    const auto& target = state.units[defender];
    const auto& source = state.units[attacker];
    if(!lost || target.outOfFight() || source.outOfFight() || target.ally == source.ally ||
       state.traitsFor(defender).bindings().empty())
        return;
    const auto reflected = combat_traits::defenseReflection(state, rules.definitions(), random, defender,
                                                            combatantDefense(defender), elapsed, actingSerial);
    if(reflected) change({ attacker, reflected, CombatChange::DamageHp }, RecoverySource::None, defender);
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
    if(rec.healHp) change({ actor, rec.healHp, CombatChange::HealHp });
    if(rec.healMp) change({ actor, rec.healMp, CombatChange::HealMp });
}
void BattleRuntime::finishAction(unsigned actor) {
    auto& unit = state.units[actor];
    if(performing) {
        settleActionChainRecovery(actor);
        // A derived action does not consume ATB: the clock, the poison tick
        // and the enemy gauge reset keep their pre-action semantics, and a
        // queued command stashed for the strike is restored untouched.
        actions[actor] = performing->stashed ? *performing->stashed : BattleAction{ BattleWait{} };
        performing.reset();
        pendingSkill.reset();
        pendingItem.reset();
        active.reset();
        applyAtbRewards();
        return;
    }
    settleActionChainRecovery(actor);
    if(std::holds_alternative<BattleSkill>(actions[actor])) combat_traits::expireTacticMarks(state, actor);
    std::vector<uint16_t> endTraits;
    const auto restored = combat_traits::actionEnd(state, rules.definitions(), random, actor, elapsed, actingSerial,
                                                   derivedActions, &endTraits);
    if(!unit.ally)
        for(const auto tid : endTraits) recordSettlementEvent(EnemyTraitTriggerEvent{ actor, tid });
    if(restored) change({ actor, restored, CombatChange::HealHp });
    if(unit.ailment.has(CombatStatus::Poison) && !unit.outOfFight()) {
        if(unit.ailment.tick())
            change({ actor, random.poisonDamage(rules.definitions().poisonDamage), CombatChange::DamageHp });
    }
    state.clock.complete(actor);
    actions[actor] = BattleWait{};
    if(!unit.ally && unit.active) {
        const auto& definition = rules.enemy(unit.enemyId);
        const unsigned level = definition.actionResetLevel();
        const auto& resetLevels = rules.definitions().enemyRecoveryLevels;
        unsigned row = 0;
        while(row < resetLevels.size() && level > resetLevels[row]) ++row;
        if(row == resetLevels.size()) throw std::runtime_error("Enemy reset level outside table");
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
        if(const auto* def = rules.definitions().trait(enemyTrait->traitId); def && !def->name.empty())
            view.showEnemyTraitNotice(def->name, 22);
    }
    if(settlementEventLog.size() == 256) settlementEventLog.erase(settlementEventLog.begin());
    settlementEventLog.push_back(std::move(event));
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
    actingSerial = performing && performing->action.sourceSerial ? performing->action.sourceSerial : ++actionSerial;
    if(!performing) actionChain = { true, actor, actingSerial, 0 };
    actionModifiers = {};
    const auto& action = actions[actor];
    if(std::holds_alternative<BattleAttack>(action))
        enterActionStage(BattleActionStage::AttackWindup);
    else if(std::holds_alternative<BattleEscape>(action))
        enterActionStage(BattleActionStage::EscapeWindup);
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
        // Cancel the derived actions that the interrupted action caused.
        derivedActions.erase(
            std::remove_if(derivedActions.begin(), derivedActions.end(),
                           [&](const DerivedAction& strike) { return strike.sourceSerial == actingSerial; }),
            derivedActions.end());
        refundItem(actor);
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
void BattleRuntime::startAttackMotion(unsigned actor) {
    if(state.units[actor].ally) {
        const bool isOpening = performing && performing->action.origin == StrikeOrigin::Opening;
        view.beginAttackLeap(state, actor, isOpening, lastAttackTarget);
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
            performing && performing->action.origin == StrikeOrigin::FollowUp && view.hasComboClip(state, actor);
        view.pose(state, actor, combo ? "combo" : "attack");
        if(!performing && attackPreRolledBonus.value_or(false)) view.beginTraitAttack(state, actor, true);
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
            const bool finishClip = contact == BattleFeedback::FollowThrough;
            applyAttackImpact(actor);
            if(!finishClip && !performing && !state.units[actor].outOfFight() && view.hasComboClip(state, actor) &&
               hasQueuedFollowUp(actor)) {
                completePresentation(actor);
                if(phase == BattlePhase::Running && startDerivedAction()) return;
            }
            if(!finishClip && !state.units[actor].outOfFight()) view.pose(state, actor, "idle");
            enterActionStage(finishClip ? BattleActionStage::SwingEnd : BattleActionStage::Recoil);
        }
        return;
    }
    case BattleActionStage::SwingEnd: {
        const auto clip = playback().feedback(BattleCue::AttackClipComplete, state, actor);
        if(clip == BattleFeedback::Pending) return;
        if(clip != BattleFeedback::Interrupted && !performing && !state.units[actor].outOfFight() &&
           view.hasComboClip(state, actor) && hasQueuedFollowUp(actor)) {
            completePresentation(actor);
            if(phase == BattlePhase::Running && startDerivedAction()) return;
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
            const auto& action = actions[actor];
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
            if(!std::holds_alternative<BattleItem>(actions[actor]) || !view.beginItemCast(state, actor))
                view.pose(state, actor, "cast");
            enterActionStage(BattleActionStage::CastImpact);
        }
        return;
    case BattleActionStage::CastImpact:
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
        if(state.units[actor].outOfFight()) {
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
    view.pose(state, actor, "idle");
    if(phase != BattlePhase::Running) {
        view.cancelMotion(actor, true);
        completePresentation(actor);
        return;
    }
    if(!performing && !state.units[actor].outOfFight() && hasQueuedFollowUpCast(actor)) {
        castFollowUpInPlace = true;
        completePresentation(actor);
        if(phase == BattlePhase::Running && startDerivedAction()) return;
        castFollowUpInPlace = false;
    }
    view.pose(state, actor, "retreat");
    enterActionStage(BattleActionStage::Retreat);
}
bool BattleRuntime::hasQueuedFollowUp(unsigned actor) const {
    if(derivedActions.empty()) return false;
    const auto& strike = derivedActions.front();
    if(strike.actor != actor || strike.tactic || strike.origin != StrikeOrigin::FollowUp) return false;
    TargetPolicy policy;
    if(state.units[actor].ailment.has(CombatStatus::Confusion)) policy.side = TargetSide::Ally;
    if(strike.targetPolicy == StrikeTargetPolicy::RequireOriginal)
        return strike.target && policy.accepts(state, actor, *strike.target);
    return selectTarget(actor, policy, strike.target).has_value();
}
bool BattleRuntime::hasQueuedFollowUpCast(unsigned actor) const {
    if(derivedActions.empty()) return false;
    const auto& strike = derivedActions.front();
    if(strike.actor != actor || !strike.tactic || strike.origin != StrikeOrigin::FollowUp) return false;
    const TargetPolicy policy = rules.skillTargetPolicy(*strike.tactic);
    if(strike.targetPolicy == StrikeTargetPolicy::RequireOriginal)
        return strike.target && policy.accepts(state, actor, *strike.target);
    if(strike.targetPolicy == StrikeTargetPolicy::ReplaceOriginal)
        return selectTarget(actor, policy, strike.target).has_value();
    return !policy.candidates(state, actor).empty();
}
bool BattleRuntime::startDerivedAction() {
    while(!derivedActions.empty()) {
        const DerivedAction strike = derivedActions.front();
        derivedActions.erase(derivedActions.begin());
        auto& actorUnit = state.units[strike.actor];
        if(actorUnit.unavailable()) continue; // the striker fell or left before acting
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
        PendingDerived pending{ strike, {} };
        active = strike.actor;
        if(!std::holds_alternative<BattleWait>(actions[strike.actor])) pending.stashed = actions[strike.actor];
        if(strike.tactic)
            actions[strike.actor] = BattleSkill{ strike.isSpecial ? BattleSkillKind::Special : BattleSkillKind::Tactic,
                                                 *strike.tactic, target };
        else
            actions[strike.actor] = BattleAttack{ target };
        performing = std::move(pending);
        if(!strike.tactic && strike.origin == StrikeOrigin::FollowUp && view.isAtAttackPosition(strike.actor) &&
           view.hasComboClip(state, strike.actor)) {
            lastAttackTarget = 8;
            actingSerial = performing->action.sourceSerial ? performing->action.sourceSerial : ++actionSerial;
            actionModifiers = {};
            prepareAttack(strike.actor);
            enterActionStage(BattleActionStage::StartSwing);
        } else if(strike.tactic && strike.origin == StrikeOrigin::FollowUp && castFollowUpInPlace && actorUnit.ally) {
            castFollowUpInPlace = false;
            actingSerial = performing->action.sourceSerial ? performing->action.sourceSerial : ++actionSerial;
            actionModifiers = {};
            view.pose(state, strike.actor, "cast");
            enterActionStage(BattleActionStage::CastImpact);
        } else {
            castFollowUpInPlace = false;
            startPresentation(strike.actor);
        }
        return true;
    }
    return false;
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
                combat_traits::battleStart(state, rules.definitions(), random, elapsed, 0, derivedActions);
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
                if(hitNow && state.units[counter.targetSlot].hp && !state.units[counter.targetSlot].outOfFight()) {
                    requestAudio(view.attackSound(state, counter.guardSlot));
                    view.attackImpact(state, counter.guardSlot, counter.targetSlot);
                    change({ counter.targetSlot, counter.amount, CombatChange::DamageHp }, RecoverySource::None,
                           counter.guardSlot);
                } else if(fallback && !state.units[counter.guardSlot].outOfFight() &&
                          state.units[counter.targetSlot].hp && !state.units[counter.targetSlot].outOfFight()) {
                    change({ counter.targetSlot, counter.amount, CombatChange::DamageHp }, RecoverySource::None,
                           counter.guardSlot);
                }
            }
        }
        if(phase != BattlePhase::Running) {
            stepOutcome(pressed);
            return;
        }
        for(unsigned i = 0; i < state.clock.allyCount; ++i)
            if(hasReservedItem(i)) {
                const bool closingMenu = menuCommand && menuCommand->actor == i;
                if(!state.units[i].unavailable() && (state.clock.queued(i) || closingMenu)) continue;
                refundItem(i);
                if(state.units[i].unavailable())
                    state.clock.remove(i);
                else
                    state.clock.interrupt(i);
                if(closingMenu) menuCommand.reset();
            }
        state.clock.step(state.units, actions);
        for(unsigned i = 0; i < state.clock.allyCount; ++i) {
            auto& c = state.party[i];
            if(c.recoveryMeter < 33 && c.recoveryQueue) {
                --c.recoveryQueue;
                ++c.recoveryMeter;
            }
        }
        rules.chooseEnemyAction(state, actions, random,
                                performing ? std::optional<unsigned>(performing->action.actor) : std::nullopt);
        if(!active) {
            if(reached(BattleCue::EffectsComplete)) {
                checkOutcome();
                if(phase == BattlePhase::Running) {
                    if(!startDerivedAction()) {
                        active = state.clock.acquire();
                        if(active) startPresentation(*active);
                    }
                }
            }
        } else
            stepPresentation(*active);
    } catch(const std::exception& e) {
        view.end();
        throw std::runtime_error("Battle step, formation " + std::to_string(state.kind) + ", frame " +
                                 std::to_string(elapsed) + ": " + e.what());
    }
}
}
