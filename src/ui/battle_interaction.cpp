#include "tt/ui/battle_interaction.hpp"
#include <algorithm>
namespace tt {
std::vector<PlaybackRequest> BattleInteraction::step(const InputFrame& input, bool halfTime) {
    const auto held = input.held, pressed = input.pressed;
    auto& battle = session.engine;
    std::vector<PlaybackRequest> sounds;
    auto requestAudio = [&](SoundSignal sound) { sounds.push_back(session.soundCommand(sound)); };

    auto& ui = battle.menuPresentation;
    ui.readyMarker.step();
    ui.arrows.step(ui.listClockOpen() && !(ui.completing() && ui.to != BattlePanel::List), menu.list.first,
                   unsigned(menu.listIds.size()));
    const bool target = menu.stage == BattleMenuStage::Target && battle.targetMenuInitialized;
    const bool pendingTarget = menu.stage == BattleMenuStage::Target && !battle.targetMenuInitialized;
    const bool openingList = ui.busy() && ui.from == BattlePanel::Command && ui.to == BattlePanel::List;
    const bool openingCommand = (ui.completing() && ui.to == BattlePanel::Command && ui.from != BattlePanel::List) ||
                                ui.stage == BattleMenuPresentation::Stage::CommandInitialize;
    battle.menuCursor.step(openingList ||
                           ((!ui.busy() || openingCommand) &&
                            (menu.stage == BattleMenuStage::Command || menu.stage == BattleMenuStage::List ||
                             pendingTarget || (target && menu.target < 4))));
    battle.enemyCursor.step(!ui.busy() && target && menu.target >= 4);
    bool menuInputAllowed = ui.advance();
    if(ui.completing() && ui.from == BattlePanel::List) battle.finishMenuCommand();
    if(ui.completing() && ui.to != BattlePanel::List) ui.arrows.hide();
    if(!ui.busy() && ui.panel == BattlePanel::Command && (menu.stage == BattleMenuStage::Ready)) {
        ui.begin(BattlePanel::Enemy);
        menuInputAllowed = false;
    }
    auto ready = battle.readyAllies();
    if(std::find(ready.begin(), ready.end(), menu.actor) == ready.end()) {
        menu.stage = BattleMenuStage::Ready;
        if(!ready.empty() && !ui.busy()) menu.actor = ready.front();
    }
    if(!ui.busy() && ui.panel == BattlePanel::List && menu.stage < BattleMenuStage::List) {
        ui.begin(BattlePanel::Command);
        menuInputAllowed = false;
    }
    const bool selectingReady = !ui.busy() && ui.panel == BattlePanel::Enemy && (menu.stage == BattleMenuStage::Ready);
    if(selectingReady) {
        if(!ui.readyMarker.selecting || !ui.readyMarker.visible) {
            ui.readyMarker.alternate = false;
            if(!ready.empty()) menu.actor = ready.front();
        }
        ui.readyMarker.visible = !ready.empty();
        ui.readyMarker.actor = menu.actor;
    }
    ui.readyMarker.selecting = selectingReady;
    const auto beforeStage = menu.stage;
    const unsigned beforeListFirst = menu.list.first;
    if(menuInputAllowed) {
        const auto options = battle.availableCommands(menu.actor);
        auto enabled = [&](BattleCommandKind command) { return options.allows(command); };
        const bool commandBecameUnavailable =
            menu.stage >= BattleMenuStage::List && menu.command != BattleCommandKind::Attack && !enabled(menu.command);
        if(commandBecameUnavailable) {
            menu.stage = BattleMenuStage::Command;
            battle.targetMenuInitialized = false;
        }
        if(menu.stage >= BattleMenuStage::List && menu.command == BattleCommandKind::Item &&
           !commandBecameUnavailable) {
            bool layoutChanged = menu.listEntries.size() != options.items.size();
            bool entryChanged = layoutChanged;
            if(!layoutChanged) {
                for(size_t i = 0; i < options.items.size(); ++i) {
                    if(menu.listIds[i] != options.items[i].id ||
                       menu.listEntries[i].slot != options.items[i].entry.slot) {
                        layoutChanged = true;
                        entryChanged = true;
                        break;
                    }
                    if(menu.listValues[i] != options.items[i].quantity ||
                       !(menu.listEntries[i] == options.items[i].entry))
                        entryChanged = true;
                }
            }
            if(entryChanged) {
                const std::optional<unsigned> selectedSlot =
                    menu.itemIndex < menu.listEntries.size()
                        ? std::optional<unsigned>(menu.listEntries[menu.itemIndex].slot)
                        : std::nullopt;
                const unsigned selectedId = menu.itemIndex < menu.listIds.size() ? menu.listIds[menu.itemIndex] : 0;
                menu.listIds.clear();
                menu.listValues.clear();
                menu.listEntries.clear();
                for(const auto& entry : options.items) {
                    menu.listIds.push_back(entry.id);
                    menu.listValues.push_back(entry.quantity);
                    menu.listEntries.push_back(entry.entry);
                }
                if(layoutChanged) {
                    unsigned nextIndex = std::min<unsigned>(
                        menu.itemIndex, menu.listIds.empty() ? 0u : unsigned(menu.listIds.size() - 1));
                    bool preserved = false;
                    if(selectedSlot) {
                        for(size_t i = 0; i < menu.listEntries.size(); ++i) {
                            if(menu.listEntries[i].slot == *selectedSlot && menu.listIds[i] == selectedId) {
                                nextIndex = unsigned(i);
                                preserved = true;
                                break;
                            }
                        }
                    }
                    menu.list.begin(nextIndex, unsigned(menu.listIds.size()));
                    menu.itemIndex = menu.list.index();
                    ui.displayedList = menu.list;
                    ui.pendingList = menu.list;
                    if(menu.stage == BattleMenuStage::Target && !preserved) {
                        menu.stage = BattleMenuStage::List;
                        battle.targetMenuInitialized = false;
                    }
                }
            }
        }
        if(menu.stage >= BattleMenuStage::List && menu.command == BattleCommandKind::Switch &&
           !commandBecameUnavailable) {
            bool layoutChanged = menu.listIds.size() != options.reserves.size();
            bool entryChanged = layoutChanged;
            if(!layoutChanged) {
                for(size_t i = 0; i < options.reserves.size(); ++i) {
                    const unsigned value = unsigned(std::min<uint64_t>(options.reserves[i].hp, 0xffffffffu));
                    if(menu.listIds[i] != options.reserves[i].id) {
                        layoutChanged = true;
                        entryChanged = true;
                        break;
                    }
                    if(menu.listValues[i] != value) entryChanged = true;
                }
            }
            if(entryChanged) {
                const unsigned selectedId = menu.switchIndex < menu.listIds.size() ? menu.listIds[menu.switchIndex] : 0;
                menu.listIds.clear();
                menu.listValues.clear();
                menu.listEntries.clear();
                for(const auto& member : options.reserves) {
                    menu.listIds.push_back(member.id);
                    menu.listValues.push_back(unsigned(std::min<uint64_t>(member.hp, 0xffffffffu)));
                }
                if(layoutChanged) {
                    unsigned nextIndex = std::min<unsigned>(
                        menu.switchIndex, menu.listIds.empty() ? 0u : unsigned(menu.listIds.size() - 1));
                    bool preserved = false;
                    if(selectedId) {
                        auto found = std::find(menu.listIds.begin(), menu.listIds.end(), selectedId);
                        if(found != menu.listIds.end()) {
                            nextIndex = unsigned(found - menu.listIds.begin());
                            preserved = true;
                        }
                    }
                    menu.list.begin(nextIndex, unsigned(menu.listIds.size()));
                    menu.switchIndex = menu.list.index();
                    ui.displayedList = menu.list;
                    ui.pendingList = menu.list;
                    if(menu.stage == BattleMenuStage::Target && !preserved) {
                        menu.stage = BattleMenuStage::List;
                        battle.targetMenuInitialized = false;
                    }
                }
            }
        }
        const auto initialStage = menu.stage;
        bool confirm = !commandBecameUnavailable && pressed.any(battleConfirmActions);
        if(!ready.empty() && (menu.stage == BattleMenuStage::Ready)) {
            if(pressed.any(directionActions)) {
                auto ordered = ready;
                std::sort(ordered.begin(), ordered.end());
                auto at = std::find(ordered.begin(), ordered.end(), menu.actor) - ordered.begin();
                menu.actor =
                    ordered[(at + (pressed.any(InputAction::North | InputAction::West) ? ordered.size() - 1 : 1)) %
                            ordered.size()];
                requestAudio(SoundSignal::BattleCursor);
            } else if(confirm || (held.any(battleConfirmActions) && ++battle.menuConfirmRepeat > 8)) {
                menu.command = battleCommandGrid[battle.menuMemory[menu.actor].command % battleCommandGrid.size()];
                menu.stage = BattleMenuStage::Command;
                battle.menuConfirmRepeat = 0;
                confirm = false;
            }
        }
        if(menu.stage == BattleMenuStage::Command && initialStage == BattleMenuStage::Command &&
           !commandBecameUnavailable) {
            if(!enabled(menu.command)) menu.command = BattleCommandKind::Attack;
            if(enabled(menu.command) &&
               (confirm || (held.any(battleConfirmActions) && ++battle.menuConfirmRepeat > 8))) {
                battle.menuConfirmRepeat = 0;
                battle.menuMemory[menu.actor].command = uint8_t(battleCommandGridIndex(menu.command));
                if(menu.command == BattleCommandKind::Guard || menu.command == BattleCommandKind::Escape) {
                    const BattleAction action = menu.command == BattleCommandKind::Guard
                                                    ? BattleAction{ BattleGuard{} }
                                                    : BattleAction{ BattleEscape{} };
                    if(battle.command({ menu.actor, action })) menu.stage = BattleMenuStage::Ready;
                } else {
                    menu.stage =
                        menu.command == BattleCommandKind::Attack ? BattleMenuStage::Target : BattleMenuStage::List;
                    battle.targetMenuInitialized = false;
                    if(menu.stage == BattleMenuStage::List) {
                        menu.listIds.clear();
                        menu.listValues.clear();
                        menu.listEntries.clear();
                        if(menu.command == BattleCommandKind::Item) {
                            for(const auto& item : options.items) {
                                menu.listIds.push_back(item.id);
                                menu.listValues.push_back(item.quantity);
                                menu.listEntries.push_back(item.entry);
                            }
                        } else if(menu.command == BattleCommandKind::Switch) {
                            for(const auto& member : options.reserves) {
                                menu.listIds.push_back(member.id);
                                menu.listValues.push_back(unsigned(std::min<uint64_t>(member.hp, 0xffffffffu)));
                            }
                        } else {
                            for(const auto& skill :
                                menu.command == BattleCommandKind::Special ? options.special : options.tactics) {
                                menu.listIds.push_back(skill.id);
                                menu.listValues.push_back(skill.cost);
                            }
                        }
                        unsigned& index = menu.command == BattleCommandKind::Item     ? menu.itemIndex
                                          : menu.command == BattleCommandKind::Switch ? menu.switchIndex
                                                                                      : menu.skillIndex;
                        const auto& memory = battle.menuMemory[menu.actor];
                        index = 0;
                        if(menu.command == BattleCommandKind::Item) {
                            auto at = std::find(menu.listEntries.begin(), menu.listEntries.end(), memory.itemEntry);
                            if(at != menu.listEntries.end() &&
                               menu.listIds[at - menu.listEntries.begin()] == memory.item)
                                index = unsigned(at - menu.listEntries.begin());
                            else {
                                auto found = std::find(menu.listIds.begin(), menu.listIds.end(), memory.item);
                                if(found != menu.listIds.end()) index = unsigned(found - menu.listIds.begin());
                            }
                        } else if(menu.command == BattleCommandKind::Special) {
                            auto found = std::find(menu.listIds.begin(), menu.listIds.end(), memory.special);
                            if(found != menu.listIds.end()) index = unsigned(found - menu.listIds.begin());
                        } else if(menu.command == BattleCommandKind::Tactic) {
                            auto found = std::find(menu.listIds.begin(), menu.listIds.end(), memory.skill);
                            if(found != menu.listIds.end())
                                index = unsigned(found - menu.listIds.begin());
                            else if(memory.skillIndex < menu.listIds.size())
                                index = memory.skillIndex;
                        }
                        menu.list.begin(index, unsigned(menu.listIds.size()));
                        index = menu.list.index();
                    }
                }
                confirm = false;
            } else if(pressed.has(InputAction::Cancel)) {
                menu.stage = BattleMenuStage::Ready;
                confirm = false;
            } else if(pressed.any(directionActions)) {
                const unsigned gridCount = unsigned(battleCommandGrid.size());
                unsigned index = battleCommandGridIndex(menu.command), old = index;
                for(unsigned i = 0; i < gridCount; ++i) {
                    if(pressed.has(InputAction::East))
                        index = (index + 1) % gridCount;
                    else if(pressed.has(InputAction::West))
                        index = (index + gridCount - 1) % gridCount;
                    else if(pressed.has(InputAction::North))
                        index = index == 6u ? 4u : (index >= 2u ? index - 2u : 6u);
                    else
                        index = index < 4u ? index + 2u : (index < 6u ? 6u : 0u);
                    if(enabled(battleCommandGrid[index])) break;
                }
                menu.command = battleCommandGrid[index];
                if(index != old) requestAudio(SoundSignal::BattleCursor);
            }
        }
        if(menu.stage == BattleMenuStage::List && initialStage == BattleMenuStage::List) {
            unsigned count = unsigned(menu.listIds.size());
            unsigned& index = menu.command == BattleCommandKind::Item     ? menu.itemIndex
                              : menu.command == BattleCommandKind::Switch ? menu.switchIndex
                                                                          : menu.skillIndex;
            if(confirm) {
                if(index < count && menu.list.hasSelectedEntry()) {
                    menu.stage = BattleMenuStage::Target;
                    battle.targetMenuInitialized = false;
                }
                confirm = false;
            } else if(pressed.has(InputAction::Cancel)) {
                menu.stage = BattleMenuStage::Command;
                confirm = false;
            } else {
                if(menu.list.move(input, count)) requestAudio(SoundSignal::Cursor);
                index = menu.list.index();
            }
        }
        const bool targeting = menu.stage == BattleMenuStage::Target;
        const bool choosingSkill =
            targeting && (menu.command == BattleCommandKind::Tactic || menu.command == BattleCommandKind::Special);
        const unsigned skill =
            choosingSkill && menu.skillIndex < menu.listIds.size() ? menu.listIds[menu.skillIndex] : 0;
        std::optional<BattleItemChoice> item;
        if(targeting && menu.command == BattleCommandKind::Item && menu.itemIndex < menu.listEntries.size())
            item = battle.itemChoice(menu.actor, menu.listEntries[menu.itemIndex]);
        std::optional<TargetPolicy> policy;
        if(targeting && (menu.command == BattleCommandKind::Attack || menu.command == BattleCommandKind::Switch))
            policy = TargetPolicy{};
        else if(item)
            policy = item->targets;
        else if(skill)
            policy = battle.rules.skillTargetPolicy(skill);
        auto queue = [&](bool rememberTarget) {
            const bool deferred = menu.command != BattleCommandKind::Attack;
            bool accepted = false;
            if(menu.command == BattleCommandKind::Item)
                accepted = item && battle.commandItem(menu.actor, menu.target, item->entry, deferred);
            else if(menu.command == BattleCommandKind::Switch)
                accepted = menu.switchIndex < menu.listIds.size() &&
                           battle.command({ menu.actor, BattleSwitch{ menu.listIds[menu.switchIndex], menu.target } },
                                          deferred);
            else if(choosingSkill) {
                const auto kind =
                    menu.command == BattleCommandKind::Special ? BattleSkillKind::Special : BattleSkillKind::Tactic;
                accepted = battle.command({ menu.actor, BattleSkill{ kind, skill, menu.target } }, deferred);
            } else
                accepted = battle.command({ menu.actor, BattleAttack{ menu.target } }, deferred);
            if(accepted) {
                auto& memory = battle.menuMemory[menu.actor];
                if(rememberTarget) memory.targetSlot = menu.target;
                if(item) {
                    memory.item = item->id;
                    memory.itemEntry = item->entry;
                } else if(choosingSkill) {
                    if(menu.command == BattleCommandKind::Special)
                        memory.special = skill;
                    else {
                        memory.skill = skill;
                        memory.skillIndex = menu.skillIndex;
                    }
                }
                menu.stage = BattleMenuStage::Ready;
                battle.menuConfirmRepeat = 0;
                battle.targetMenuInitialized = false;
            } else
                requestAudio(SoundSignal::Rejected);
        };
        bool targetEntered = false;
        const auto cancelTarget = [&] {
            menu.stage = menu.command == BattleCommandKind::Attack ? BattleMenuStage::Command : BattleMenuStage::List;
            battle.targetMenuInitialized = false;
            confirm = false;
        };
        if(menu.stage == BattleMenuStage::Target && !policy) cancelTarget();
        if(menu.stage == BattleMenuStage::Target && initialStage == BattleMenuStage::List &&
           policy->shape == TargetShape::Group && !ready.empty()) {
            if(const auto selected = battle.preferredTarget(menu.actor, *policy)) {
                menu.target = *selected;
                queue(false);
                confirm = false;
            } else
                cancelTarget();
        } else if(menu.stage == BattleMenuStage::Target && !ready.empty() && !battle.targetMenuInitialized &&
                  initialStage == BattleMenuStage::Target) {
            // A command/list confirmation sets the target-mode bit and returns.
            // Its first target initialization runs on the following menu call,
            // retaining the animated command/list cursor until then and ignoring input.
            auto selected = battle.preferredTarget(menu.actor, *policy);
            if(selected) {
                menu.target = *selected;
                battle.targetMenuInitialized = true;
                targetEntered = true;
            } else
                cancelTarget();
        }
        if(menu.stage == BattleMenuStage::Target && battle.targetMenuInitialized && !targetEntered && !ready.empty()) {
            if(!battle.canTarget(menu.actor, menu.target, *policy)) {
                if(battle.moveTarget(menu.actor, menu.target, *policy, pressed))
                    requestAudio(SoundSignal::BattleCursor);
                else
                    cancelTarget();
                confirm = false;
            } else if(confirm || (menu.command == BattleCommandKind::Attack && held.any(battleConfirmActions) &&
                                  ++battle.menuConfirmRepeat > 8))
                confirm = true;
            else if(pressed.has(InputAction::Cancel))
                cancelTarget();
            else if(pressed.any(policy->side == TargetSide::Ally || menu.command == BattleCommandKind::Attack
                                    ? directionActions
                                    : horizontalActions)) {
                if(battle.moveTarget(menu.actor, menu.target, *policy, pressed))
                    requestAudio(SoundSignal::BattleCursor);
            }
        }
        if(menu.stage == BattleMenuStage::Target && battle.targetMenuInitialized && confirm && !targetEntered &&
           !ready.empty()) {
            queue(true);
        }
        if(beforeStage == BattleMenuStage::Command && menu.stage == BattleMenuStage::List) {
            ui.pendingList = menu.list;
            ui.begin(BattlePanel::List);
        } else if(beforeStage >= BattleMenuStage::List && menu.stage < BattleMenuStage::List &&
                  ui.panel == BattlePanel::List) {
            ui.begin(BattlePanel::Command);
        } else if((beforeStage == BattleMenuStage::Ready) && menu.stage == BattleMenuStage::Command &&
                  ui.panel == BattlePanel::Enemy) {
            ui.begin(BattlePanel::Command);
        }
        if(menu.stage == BattleMenuStage::List && menu.list.first != beforeListFirst) {
            ui.pendingList = menu.list;
            ui.pendingRing = (ui.ring + (menu.list.first > beforeListFirst ? 1 : 2)) % 3;
            ui.scrollPending = true;
        }
    }
    if(selectingReady) ui.readyMarker.actor = menu.actor;
    battle.state.clock.halfTime = halfTime;
    battle.state.clock.menuOpen = ui.listClockOpen() && !(ui.completing() && ui.to != BattlePanel::List);
    session.step(pressed);
    uint8_t readyMask = 0;
    if(battle.phase == BattlePhase::Running) {
        for(unsigned slot : battle.readyAllies())
            if(slot < 4) readyMask |= uint8_t(1u << slot);
        if((readyMask & ~previousReadyMask) != 0) requestAudio(SoundSignal::BattleCursor);
    }
    previousReadyMask = readyMask;
    auto runtimeSounds = session.drainAudio();
    sounds.insert(sounds.end(), runtimeSounds.begin(), runtimeSounds.end());
    return sounds;
}
}
