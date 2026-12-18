#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void FieldInteraction::menuStep(InputActions pressed){
    const auto oldMenu=menu;
    const auto oldRequest=request;
    std::vector<SoundSignal> sounds;
    auto execute = [&] {
        auto sound = [&](SoundSignal id = SoundSignal::Confirm) { sounds.push_back(id); };
        auto root = [&] {
            menu.page = MenuPage::Root;
            menu.row = menu.rootRow;
            menu.stage = MenuStage::Overview;
            menu.first = 0;
            menu.prompt = 0;
            menu.armed.reset();
            menu.partyFrom.reset();
            menu.itemFilter = ItemFilter::All;
            menu.choosingActor = false;
            menu.notice.clear();
        };
        auto move = [&](unsigned& row, unsigned count) {
            if(!count) return;
            if(pressed.has(InputAction::North)) {
                row = (row + count - 1) % count;
                sound(SoundSignal::Cursor);
            } else if(pressed.has(InputAction::South)) {
                row = (row + 1) % count;
                sound(SoundSignal::Cursor);
            }
        };
        auto grid = [&](unsigned& row, unsigned count, unsigned visible) {
            if(!count) {
                row = menu.first = 0;
                return;
            }
            unsigned old = row;
            if(pressed.has(InputAction::North) && row >= 2)
                row -= 2;
            else if(pressed.has(InputAction::South) && row + 2 < count)
                row += 2;
            else if(pressed.has(InputAction::West) && row)
                --row;
            else if(pressed.has(InputAction::East) && row + 1 < count)
                ++row;
            if(row != old) sound(SoundSignal::Cursor);
            if(row < menu.first)
                menu.first = row & ~1u;
            else if(row >= menu.first + visible)
                menu.first = (row - visible + 2) & ~1u;
        };
        auto partyCell = [&](unsigned slot, unsigned& column, unsigned& row) {
            if(slot < PartyRoster::activeCapacity) {
                column = 0;
                row = slot;
                return;
            }
            const unsigned reserve = slot - PartyRoster::activeCapacity;
            column = 1 + reserve / PartyRoster::activeCapacity;
            row = reserve % PartyRoster::activeCapacity;
        };
        auto partySlot = [&](unsigned column, unsigned row) {
            return column ? PartyRoster::activeCapacity + (column - 1) * PartyRoster::activeCapacity + row : row;
        };
        auto moveParty = [&](unsigned& slot, unsigned count) {
            if(!count) {
                slot = 0;
                return;
            }
            unsigned column = 0, row = 0;
            partyCell(slot, column, row);
            const unsigned reserveCount = count > PartyRoster::activeCapacity ? count - PartyRoster::activeCapacity : 0;
            const unsigned columns = 1 + (reserveCount + PartyRoster::activeCapacity - 1) / PartyRoster::activeCapacity;
            unsigned next = slot;
            if(pressed.has(InputAction::North) && row)
                next = partySlot(column, row - 1);
            else if(pressed.has(InputAction::South) && partySlot(column, row + 1) < count)
                next = partySlot(column, row + 1);
            else if(pressed.has(InputAction::West) && column)
                next = partySlot(column - 1, row);
            else if(pressed.has(InputAction::East) && column + 1 < columns) {
                next = partySlot(column + 1, row);
                while(next >= count) --next;
            }
            if(next != slot) {
                slot = next;
                sound(SoundSignal::Cursor);
            }
        };
        if(menu.choosingActor) {
            move(menu.actor, 4);
            if(pressed.has(InputAction::Cancel)) {
                menu.choosingActor = false;
                menu.row = menu.rootRow;
                sound();
                return;
            }
            if(pressed.has(InputAction::Confirm)) {
                if(!menuWorld.formalCharacter(menu.actor)) {
                    sound(SoundSignal::Rejected);
                    return;
                }
                menu.choosingActor = false;
                menu.page = menu.nextPage;
                menu.row = 0;
                menu.stage = MenuStage::Overview;
                menu.first = 0;
                menu.field = 0;
                menu.action = 0;
                menu.itemFilter = ItemFilter::All;
                menu.armed.reset();
                sound();
            }
            return;
        }
        if(menu.page == MenuPage::Root) {
            if(pressed.has(InputAction::Cancel)) {
                close();
                sound();
                return;
            }
            move(menu.row, 9);
            menu.rootRow = menu.row;
            if(pressed.has(InputAction::Confirm)) {
                constexpr MenuPage pages[] = { MenuPage::Items,     MenuPage::Tactics,  MenuPage::Equipment,
                                               MenuPage::Status,    MenuPage::Barracks, MenuPage::Reserve,
                                               MenuPage::Formation, MenuPage::Display,  MenuPage::Records };
                menu.nextPage = pages[menu.row];
                menu.stage = MenuStage::Overview;
                menu.first = 0;
                menu.field = 0;
                menu.action = 0;
                menu.itemFilter = ItemFilter::All;
                menu.armed.reset();
                menu.partyFrom.reset();
                if(menu.row >= 1 && menu.row <= 3) {
                    menu.choosingActor = true;
                    menu.actor = 0;
                } else {
                    menu.page = menu.nextPage;
                    menu.actor = 0;
                    menu.row = menu.page == MenuPage::Display ? menuWorld.battleDisplayMode() : 0;
                    if(menu.page == MenuPage::Records) menu.recordPreviewsLoaded = false;
                }
                sound();
            }
            return;
        }
        if(menu.page == MenuPage::Formation) {
            if(pressed.has(InputAction::Cancel)) {
                if(menu.partyFrom) {
                    menu.row = *menu.partyFrom;
                    menu.partyFrom.reset();
                } else
                    root();
                sound();
                return;
            }
            if(pressed.has(InputAction::North) && menu.row) {
                --menu.row;
                sound(SoundSignal::Cursor);
            } else if(pressed.has(InputAction::South) && menu.row < 3) {
                ++menu.row;
                sound(SoundSignal::Cursor);
            }
            if(pressed.has(InputAction::Confirm)) {
                const unsigned slot = menu.row;
                if(!menuWorld.formalCharacter(slot)) {
                    sound(SoundSignal::Rejected);
                    return;
                }
                if(!menu.partyFrom) {
                    menu.partyFrom = menu.row;
                } else {
                    if(*menu.partyFrom == menu.row)
                        menuWorld.togglePartyRank(slot);
                    else
                        menuWorld.exchangePartySlots(*menu.partyFrom, slot);
                    menu.row = *menu.partyFrom;
                    menu.partyFrom.reset();
                }
                sound();
            }
            return;
        }
        if(menu.page == MenuPage::Reserve) {
            const unsigned partySlots = unsigned(menuWorld.party().partySlotCapacity());
            if(menu.stage == MenuStage::Confirm) {
                move(menu.action, 2);
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::Overview;
                    menu.notice.clear();
                    sound();
                    return;
                }
                if(pressed.has(InputAction::Confirm)) {
                    if(menu.action == 0) {
                        menu.partyFrom = menu.row;
                        menu.stage = MenuStage::Overview;
                        menu.notice.clear();
                        sound();
                    } else {
                        const bool moved = menuWorld.movePartyToBarracks(menu.row);
                        menu.stage = MenuStage::Overview;
                        if(moved) {
                            menu.notice.clear();
                            sound();
                        } else {
                            menu.notice = (menu.row < PartyRoster::activeCapacity &&
                                           menuWorld.party().activeMembers().size() <= 1)
                                              ? "至少保留一人出战"
                                              : "军营已满";
                            sound(SoundSignal::Rejected);
                        }
                    }
                }
                return;
            }
            if(pressed.has(InputAction::Cancel)) {
                menu.notice.clear();
                if(menu.partyFrom) {
                    menu.row = *menu.partyFrom;
                    menu.partyFrom.reset();
                } else
                    root();
                sound();
                return;
            }
            const unsigned previousRow = menu.row;
            moveParty(menu.row, partySlots);
            if(menu.row != previousRow) menu.notice.clear();
            if(pressed.has(InputAction::Confirm)) {
                const unsigned slot = menu.row;
                if(!menu.partyFrom) {
                    if(!menuWorld.formalCharacter(slot)) {
                        sound(SoundSignal::Rejected);
                        return;
                    }
                    menu.stage = MenuStage::Confirm;
                    menu.action = 0;
                    menu.notice.clear();
                    sound();
                } else {
                    const unsigned from = *menu.partyFrom;
                    if(from != slot && ((from == 0 && !menuWorld.formalCharacter(slot)) ||
                                        (slot == 0 && !menuWorld.formalCharacter(from)))) {
                        menu.notice = "队长位置不能为空";
                        sound(SoundSignal::Rejected);
                        return;
                    }
                    if(from != slot && from < PartyRoster::activeCapacity && slot >= PartyRoster::activeCapacity &&
                       !menuWorld.formalCharacter(slot) && menuWorld.party().activeMembers().size() <= 1) {
                        menu.notice = "至少保留一人出战";
                        sound(SoundSignal::Rejected);
                        return;
                    }
                    if(from != slot) menuWorld.exchangePartySlots(from, slot);
                    menu.row = from;
                    menu.partyFrom.reset();
                    menu.notice.clear();
                    sound();
                }
            }
            return;
        }
        if(menu.page == MenuPage::Barracks) {
            const unsigned barracksSlots = unsigned(menuWorld.party().barracksCapacity());
            if(menu.stage == MenuStage::Confirm) {
                move(menu.action, 2);
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::Overview;
                    menu.notice.clear();
                    sound();
                    return;
                }
                if(pressed.has(InputAction::Confirm)) {
                    if(menu.action == 0) {
                        const bool moved = menuWorld.moveBarracksToParty(PartyRoster::partyCapacity + menu.row);
                        menu.stage = MenuStage::Overview;
                        if(moved) {
                            menu.notice.clear();
                            sound();
                        } else {
                            menu.notice = "队伍已满";
                            sound(SoundSignal::Rejected);
                        }
                    } else {
                        menu.partyFrom = menu.row;
                        menu.stage = MenuStage::Overview;
                        menu.notice.clear();
                        sound();
                    }
                }
                return;
            }
            if(pressed.has(InputAction::Cancel)) {
                menu.notice.clear();
                if(menu.partyFrom) {
                    menu.row = *menu.partyFrom;
                    menu.partyFrom.reset();
                } else
                    root();
                sound();
                return;
            }
            const unsigned previousRow = menu.row;
            moveParty(menu.row, barracksSlots);
            if(menu.row != previousRow) menu.notice.clear();
            if(pressed.has(InputAction::Confirm)) {
                if(!barracksSlots || menu.row >= barracksSlots) {
                    sound(SoundSignal::Rejected);
                    return;
                }
                const size_t absoluteSlot = PartyRoster::partyCapacity + menu.row;
                if(!menu.partyFrom) {
                    if(!menuWorld.formalCharacter(absoluteSlot)) {
                        sound(SoundSignal::Rejected);
                        return;
                    }
                    menu.stage = MenuStage::Confirm;
                    menu.action = 0;
                    menu.notice.clear();
                    sound();
                } else {
                    const size_t fromSlot = PartyRoster::partyCapacity + *menu.partyFrom;
                    if(fromSlot != absoluteSlot) menuWorld.exchangePartySlots(fromSlot, absoluteSlot);
                    menu.row = *menu.partyFrom;
                    menu.partyFrom.reset();
                    menu.notice.clear();
                    sound();
                }
            }
            return;
        }
        if(menu.page == MenuPage::Display) {
            move(menu.row, 2);
            if(pressed.any(confirmCancelActions)) {
                if(pressed.has(InputAction::Confirm)) menuWorld.chooseBattleDisplayMode(menu.row);
                root();
                sound();
            }
            return;
        }
        if(isRecordPage(menu.page)) {
            const bool loadOnly = menu.page == MenuPage::LoadRecords;
            if(!loadOnly && menu.stage == MenuStage::Overview) {
                if(pressed.any(horizontalActions)) {
                    menu.action = pressed.has(InputAction::West) ? 0 : 1;
                    sound(SoundSignal::Cursor);
                }
                if(pressed.has(InputAction::Cancel)) {
                    root();
                    sound();
                } else if(pressed.has(InputAction::Confirm)) {
                    menu.stage = MenuStage::List;
                    menu.row = 0;
                    sound();
                }
            } else {
                move(menu.row, 3);
                if(pressed.has(InputAction::Cancel)) {
                    if(loadOnly)
                        root();
                    else
                        menu.stage = MenuStage::Overview;
                    sound();
                } else if(pressed.has(InputAction::Confirm)) {
                    menu.recordRequest =
                        RecordRequest{ loadOnly || menu.action ? RecordAction::Load : RecordAction::Save, menu.row };
                    if(!loadOnly) menu.stage = MenuStage::Overview;
                    sound();
                }
            }
            return;
        }
        const auto* selectedCharacter = menuWorld.formalCharacter(menu.actor);
        if(!selectedCharacter) {
            root();
            return;
        }
        const auto& character = *selectedCharacter;
        const auto actor = character.id;
        auto backActor = [&] {
            menu.page = MenuPage::Root;
            menu.choosingActor = true;
            menu.row = menu.rootRow;
            menu.stage = MenuStage::Overview;
            menu.first = 0;
            menu.armed.reset();
        };
        if(menu.page == MenuPage::Status) {
            const unsigned traitCount = unsigned(menuWorld.characterTraitCount(actor));
            if(traitCount)
                menu.row %= traitCount;
            else
                menu.row = 0;
            if(menu.stage == MenuStage::Overview) {
                if(pressed.has(InputAction::Cancel)) {
                    backActor();
                    sound();
                    return;
                }
                if(traitCount > 1) {
                    if(pressed.any(InputAction::West | InputAction::North)) {
                        menu.row = (menu.row + traitCount - 1) % traitCount;
                        sound(SoundSignal::Cursor);
                    } else if(pressed.any(InputAction::East | InputAction::South)) {
                        menu.row = (menu.row + 1) % traitCount;
                        sound(SoundSignal::Cursor);
                    }
                }
                if(pressed.has(InputAction::Confirm) && traitCount) {
                    menu.stage = MenuStage::List;
                    sound();
                }
            } else {
                if(traitCount > 1) {
                    if(pressed.any(InputAction::West | InputAction::North)) {
                        menu.row = (menu.row + traitCount - 1) % traitCount;
                        sound(SoundSignal::Cursor);
                    } else if(pressed.any(InputAction::East | InputAction::South)) {
                        menu.row = (menu.row + 1) % traitCount;
                        sound(SoundSignal::Cursor);
                    }
                }
                if(pressed.any(confirmCancelActions)) {
                    menu.stage = MenuStage::Overview;
                    sound();
                }
            }
            return;
        }
        if(menu.page == MenuPage::Items) {
            auto clampListRow = [&](unsigned count) {
                if(!count) {
                    menu.row = 0;
                    menu.first = 0;
                    menu.armed.reset();
                    menu.stage = MenuStage::Filter;
                    return false;
                }
                if(menu.row >= count) menu.row = count - 1;
                if(menu.row < menu.first)
                    menu.first = menu.row & ~1u;
                else if(menu.row >= menu.first + 16)
                    menu.first = (menu.row - 16 + 2) & ~1u;
                return true;
            };
            auto activeKeyCount = [&] {
                unsigned count = 0;
                for(const auto& item : menuWorld.keyItems())
                    if(!item.empty() && item.id < 10) ++count;
                return count;
            };
            if(menu.stage == MenuStage::Overview) {
                if(pressed.has(InputAction::Cancel)) {
                    root();
                    sound();
                    return;
                }
                if(pressed.any(horizontalActions)) {
                    menu.action = (menu.action + (pressed.has(InputAction::West) ? 2 : 1)) % 3;
                    sound(SoundSignal::Cursor);
                }
                if(pressed.has(InputAction::Confirm)) {
                    if(menu.action == 1) {
                        if(!menuWorld.sortBag()) {
                            sound(SoundSignal::Rejected);
                            return;
                        }
                        menu.row = 0;
                        menu.first = 0;
                    } else {
                        menu.stage = MenuStage::Filter;
                        menu.row = 0;
                        menu.first = 0;
                        menu.armed.reset();
                    }
                    sound();
                }
                return;
            }
            if(menu.stage == MenuStage::Filter) {
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::Overview;
                    menu.row = 0;
                    menu.first = 0;
                    sound();
                    return;
                }
                if(pressed.any(horizontalActions)) {
                    constexpr unsigned filterCount = unsigned(ItemFilter::Count);
                    const unsigned current = unsigned(menu.itemFilter);
                    menu.itemFilter =
                        ItemFilter((current + (pressed.has(InputAction::West) ? filterCount - 1 : 1)) % filterCount);
                    menu.row = 0;
                    menu.first = 0;
                    sound(SoundSignal::Cursor);
                }
                if(pressed.has(InputAction::Confirm)) {
                    if(menu.itemFilter == ItemFilter::Key) {
                        if(menu.action == 2 || !activeKeyCount()) {
                            sound(SoundSignal::Rejected);
                            return;
                        }
                        menu.stage = MenuStage::List;
                        menu.row = 0;
                        menu.first = 0;
                        menu.armed.reset();
                        sound();
                        return;
                    }
                    const auto entries = menuWorld.filteredBagEntries(menu.itemFilter);
                    if(entries.empty()) {
                        sound(SoundSignal::Rejected);
                        return;
                    }
                    menu.stage = MenuStage::List;
                    menu.row = 0;
                    menu.first = 0;
                    menu.armed.reset();
                    sound();
                }
                return;
            }
            if(menu.itemFilter == ItemFilter::Key) {
                const unsigned keyCount = activeKeyCount();
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::Filter;
                    menu.row = 0;
                    menu.first = 0;
                    sound();
                    return;
                }
                if(!clampListRow(keyCount)) return;
                grid(menu.row, keyCount, 16);
                if(pressed.has(InputAction::Confirm)) sound(SoundSignal::Rejected);
                return;
            }
            const auto entries = menuWorld.filteredBagEntries(menu.itemFilter);
            if(menu.stage == MenuStage::List) {
                if(pressed.has(InputAction::Cancel)) {
                    if(menu.armed)
                        menu.armed.reset();
                    else {
                        menu.stage = MenuStage::Filter;
                        menu.row = 0;
                        menu.first = 0;
                    }
                    sound();
                    return;
                }
                if(!clampListRow(unsigned(entries.size()))) return;
                grid(menu.row, unsigned(entries.size()), 16);
                if(pressed.has(InputAction::Confirm)) {
                    const auto entry = entries.at(menu.row);
                    if(menu.action == 2) {
                        if(entry.item) {
                            menu.stage = MenuStage::Confirm;
                            sound();
                        } else
                            sound(SoundSignal::Rejected);
                    } else if(menu.itemFilter == ItemFilter::All) {
                        if(!menu.armed) {
                            menu.armed = menu.row;
                            sound();
                        } else if(*menu.armed != menu.row) {
                            const bool changed = menuWorld.exchangeBagEntries(entries.at(*menu.armed).slot, entry.slot);
                            menu.armed.reset();
                            sound(changed ? SoundSignal::Confirm : SoundSignal::Rejected);
                        } else {
                            menu.armed.reset();
                            if(menuWorld.canUseBagItem(entry.slot)) {
                                menu.stage = MenuStage::Recipient;
                                menu.recipient = 0;
                                sound();
                            } else
                                sound(SoundSignal::Rejected);
                        }
                    } else {
                        if(menuWorld.canUseBagItem(entry.slot)) {
                            menu.stage = MenuStage::Recipient;
                            menu.recipient = 0;
                            sound();
                        } else
                            sound(SoundSignal::Rejected);
                    }
                }
                return;
            }
            if(menu.stage == MenuStage::Confirm) {
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::List;
                    sound();
                } else if(pressed.has(InputAction::Confirm)) {
                    if(menu.row < entries.size()) menuWorld.discardBagEntry(entries.at(menu.row).slot);
                    menu.stage = MenuStage::List;
                    clampListRow(unsigned(menuWorld.filteredBagEntries(menu.itemFilter).size()));
                    sound();
                }
                return;
            }
            if(pressed.has(InputAction::Cancel)) {
                menu.stage = MenuStage::List;
                clampListRow(unsigned(entries.size()));
                sound();
                return;
            }
            move(menu.recipient, 4);
            if(pressed.has(InputAction::Confirm)) {
                const bool used =
                    menu.row < entries.size() && menuWorld.useBagItem(entries.at(menu.row).slot, menu.recipient);
                sound(used ? SoundSignal::FieldRecovery : SoundSignal::Rejected);
                if(used) {
                    const auto updated = menuWorld.filteredBagEntries(menu.itemFilter);
                    if(updated.empty() || (menu.itemFilter != ItemFilter::All && menu.row >= updated.size())) {
                        menu.stage = MenuStage::List;
                        clampListRow(unsigned(updated.size()));
                    }
                }
            }
            return;
        }
        if(menu.page == MenuPage::Equipment) {
            if(menu.stage == MenuStage::Overview) {
                if(pressed.has(InputAction::Cancel)) {
                    backActor();
                    sound();
                    return;
                }
                unsigned old = menu.field;
                if(pressed.has(InputAction::North) && menu.field >= 2)
                    menu.field -= 2;
                else if(pressed.has(InputAction::South) && menu.field < 4)
                    menu.field += 2;
                else if(pressed.has(InputAction::West) && menu.field)
                    --menu.field;
                else if(pressed.has(InputAction::East) && menu.field < 5)
                    ++menu.field;
                if(old != menu.field) sound(SoundSignal::Cursor);
                if(pressed.has(InputAction::Confirm)) {
                    menu.stage = MenuStage::List;
                    menu.row = 0;
                    menu.first = 0;
                    sound();
                }
                return;
            }
            const auto rows = menuWorld.equipmentOptions(actor, equipmentSlotFromIndex(menu.field));
            if(rows.empty()) {
                menu.stage = MenuStage::Overview;
                sound(SoundSignal::Rejected);
                return;
            }
            menu.row %= unsigned(rows.size());
            move(menu.row, unsigned(rows.size()));
            if(menu.row < menu.first)
                menu.first = menu.row;
            else if(menu.row >= menu.first + 6)
                menu.first = menu.row - 5;
            if(pressed.has(InputAction::Cancel)) {
                menu.stage = MenuStage::Overview;
                sound();
            } else if(pressed.has(InputAction::Confirm)) {
                const auto changed = menuWorld.equipFromBag(actor, equipmentSlotFromIndex(menu.field), rows[menu.row]);
                menu.stage = MenuStage::Overview;
                sound(changed ? SoundSignal::Confirm : SoundSignal::Rejected);
            }
            return;
        }
        if(menu.page == MenuPage::Tactics) {
            if(menu.stage == MenuStage::Overview) {
                if(pressed.has(InputAction::Cancel)) {
                    backActor();
                    sound();
                    return;
                }
                move(menu.action, 3);
                if(pressed.has(InputAction::Confirm)) {
                    menu.stage = MenuStage::List;
                    menu.row = 0;
                    menu.first = 0;
                    sound();
                }
                return;
            }
            if(menu.stage == MenuStage::List) {
                if(pressed.has(InputAction::Cancel)) {
                    menu.stage = MenuStage::Overview;
                    menu.armed.reset();
                    sound();
                    return;
                }
                grid(menu.row, unsigned(character.tactics.size()), 12);
                if(pressed.has(InputAction::Confirm)) {
                    unsigned id = character.tactics[menu.row];
                    menu.recipient = 0;
                    if(menu.action) {
                        if(id) {
                            menu.stage = menu.action == 2 ? MenuStage::Confirm : MenuStage::Transfer;
                            menu.prompt = 0;
                        }
                    } else if(!menu.armed)
                        menu.armed = menu.row;
                    else {
                        unsigned from = *menu.armed;
                        menu.armed.reset();
                        if(from != menu.row)
                            menuWorld.moveTactic(actor, from, menu.row);
                        else if(menuWorld.canPrepareFieldTactic(actor, id))
                            menu.stage = MenuStage::Recipient;
                    }
                    sound();
                }
                return;
            }
            if(pressed.has(InputAction::Cancel)) {
                menu.stage = MenuStage::List;
                menu.prompt = 0;
                sound();
                return;
            }
            if(menu.stage == MenuStage::Confirm) {
                if(pressed.has(InputAction::Confirm)) {
                    menuWorld.forgetTactic(actor, menu.row);
                    menu.stage = MenuStage::List;
                    sound();
                }
                return;
            }
            if(menu.stage == MenuStage::Transfer) {
                auto recipients = menuWorld.party().activeMembers();
                recipients.erase(std::remove(recipients.begin(), recipients.end(), actor), recipients.end());
                if(recipients.empty()) {
                    if(pressed.has(InputAction::Confirm)) sound(SoundSignal::Rejected);
                    return;
                }
                menu.recipient = std::min(menu.recipient, unsigned(recipients.size() - 1));
                move(menu.recipient, unsigned(recipients.size()));
                if(pressed.has(InputAction::Confirm)) {
                    sound();
                    switch(menuWorld.transferTactic(actor, menu.row, recipients[menu.recipient])) {
                    case TacticTransferResult::Moved:
                        menu.stage = MenuStage::List;
                        menu.prompt = 0;
                        break;
                    case TacticTransferResult::Full: menu.prompt = 2; break;
                    case TacticTransferResult::Ineligible: menu.prompt = 3; break;
                    case TacticTransferResult::AlreadyKnown: menu.prompt = 4; break;
                    case TacticTransferResult::Unavailable: break;
                    }
                }
                return;
            }
            move(menu.recipient, 4);
            if(pressed.has(InputAction::Confirm))
                sound(menuWorld.useFieldTactic(actor, menu.row, menu.recipient) ? SoundSignal::FieldRecovery
                                                                                : SoundSignal::Rejected);
            return;
        }
    };
    try{execute();}
    catch(...){menu=oldMenu;request=oldRequest;throw;}
    for(const auto id : sounds) audio.playFieldSound(id);
}
}
