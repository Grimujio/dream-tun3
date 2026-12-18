#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::vector<unsigned> FieldInteraction::shopRows() const {
    if(!shop.sell)return merchantShelf();
    std::vector<unsigned> result;
    for(const auto& entry : menuWorld.bagEntries()) result.push_back(entry.slot);
    return result;
}
std::vector<EquipmentUpgradeTarget> FieldInteraction::upgradeTargets() const {
    std::vector<EquipmentUpgradeTarget> result;
    // Worn equipment first, in formation order, then the bag in slot order.
    const auto& party = menuWorld.party();
    auto appendWearers = [&](const PartyFormation& list) {
        for(const auto id : list) {
            if(!id) continue;
            const auto& character = party.character(id);
            for(const auto slot :
                { EquipmentSlot::Weapon, EquipmentSlot::Shield, EquipmentSlot::Helmet, EquipmentSlot::Armor }) {
                if(character.equipment[equipmentSlotIndex(slot)] &&
                   shopWorld.upgradeable(character.equipment[equipmentSlotIndex(slot)]))
                    result.push_back({ std::nullopt, id, slot });
            }
        }
    };
    appendWearers(party.snapshot().formation);
    appendWearers(party.snapshot().barracks);
    for(const auto& entry : menuWorld.bagEntries())
        if(!entry.empty() && shopWorld.upgradeable(entry.item))
            result.push_back({ shopWorld.merchantSaleEntry(entry.slot), 0, EquipmentSlot::Weapon });
    return result;
}
unsigned FieldInteraction::shopItem() const {
    auto rows = shopRows();
    if(rows.empty()) return 0;
    unsigned row = rows[shop.row % rows.size()];
    return shop.sell ? menuWorld.bagEntry(row).item : row;
}
GoldBalance FieldInteraction::shopPrice() const { return shopWorld.merchantPrice(shopItem(), shop.sell).value_or(0); }
unsigned FieldInteraction::shopCapacity() const {
    auto rows=shopRows();if(rows.empty())return 0;
    if(shop.sell){
        if(shop.stage == ShopStage::Quantity)
            return shop.saleEntry ? shopWorld.merchantSaleCapacity(*shop.saleEntry) : 0;
        return shopWorld.merchantSaleCapacity(shopWorld.merchantSaleEntry(rows[shop.row % rows.size()]));
    }
    return shopWorld.merchantPurchaseCapacity(shopItem(), true);
}
void FieldInteraction::shopStep(const InputFrame& input){
    const auto held=input.held,pressed=input.pressed;
    if(shop.forge && shop.stage != ShopStage::Action && shop.stage != ShopStage::ForgeChoice) {
        craftStep(pressed);
        return;
    }
    if(shop.upgrade && shop.stage != ShopStage::Action && shop.stage != ShopStage::ForgeChoice) {
        upgradeStep(pressed);
        return;
    }
    std::optional<SoundSignal> sound;
    auto confirm = [&]() { sound = SoundSignal::Confirm; };
    auto moved = [&]() { sound = SoundSignal::Cursor; };
    auto repeat=[&](InputAction button){if(pressed.has(button)){shop.repeat=8;return true;}if(shop.repeat){--shop.repeat;return false;}return true;};
    auto step = [&]() {
        if(shop.stage == ShopStage::Action) {
            if(pressed.has(InputAction::Cancel)) {
                close();
                confirm();
                return;
            }
            if(pressed.has(InputAction::Confirm)) {
                shop.row = shop.first = shop.secondRow = shop.secondFirst = shop.operation = 0;
                shop.firstMaterial = shop.secondMaterial = 0;
                shop.donorRow = shop.upgradeTier = 0;
                shop.upgrade = false;
                shop.stage = shop.forge ? ShopStage::ForgeChoice : ShopStage::Items;
                confirm();
                return;
            }
            if(pressed.any(horizontalActions)) {
                unsigned action = shop.forge ? 2 : shop.sell ? 1 : 0;
                action = (action + (pressed.has(InputAction::West) ? 2 : 1)) % 3;
                shop.sell = action == 1;
                shop.forge = action == 2;
                shop.upgrade = false;
                moved();
            }
            return;
        }
        if(shop.stage == ShopStage::ForgeChoice) {
            if(pressed.has(InputAction::Cancel)) {
                shop.stage = ShopStage::Action;
                shop.forge = true;
                shop.upgrade = false;
                shop.operation = 0;
                confirm();
                return;
            }
            if(pressed.any(horizontalActions)) {
                shop.operation = 1 - shop.operation;
                moved();
                return;
            }
            if(pressed.has(InputAction::Confirm)) {
                shop.row = shop.first = shop.secondRow = shop.secondFirst = 0;
                shop.firstMaterial = shop.secondMaterial = 0;
                shop.donorRow = shop.upgradeTier = 0;
                if(shop.operation == 0) {
                    shop.forge = true;
                    shop.upgrade = false;
                    shop.stage = ShopStage::Items;
                } else {
                    shop.forge = false;
                    shop.upgrade = true;
                    shop.operation = 0;
                    shop.stage = ShopStage::UpgradeList;
                }
                confirm();
            }
            return;
        }
        auto rows = shopRows();
        if(!rows.empty())
            shop.row = std::min(shop.row, unsigned(rows.size() - 1));
        else
            shop.row = 0;
        if(shop.stage == ShopStage::Items) {
            bool changed = false;
            if(held.has(InputAction::North)) {
                if(repeat(InputAction::North) && shop.row) {
                    --shop.row;
                    changed = true;
                }
            } else if(held.has(InputAction::South)) {
                if(repeat(InputAction::South) && shop.row + 1 < rows.size()) {
                    ++shop.row;
                    changed = true;
                }
            }
            if(changed) {
                if(shop.row < shop.first) --shop.first;
                if(shop.row >= shop.first + 5) ++shop.first;
                moved();
            }
            if(pressed.has(InputAction::Confirm)) {
                const auto capacity =
                    shop.sell ? shopCapacity() : shopWorld.merchantPurchaseCapacity(shopItem(), false);
                if(!capacity) {
                    sound = SoundSignal::Rejected;
                    return;
                }
                if(shop.sell) shop.saleEntry = shopWorld.merchantSaleEntry(rows.at(shop.row));
                shop.stage = ShopStage::Quantity;
                shop.quantity = 0;
                shop.notice.clear();
                confirm();
                return;
            }
            if(pressed.has(InputAction::Cancel)) {
                shop.stage = ShopStage::Action;
                confirm();
            }
            return;
        }
        if(held.any(horizontalActions)) {
            const auto button = held.has(InputAction::West) ? InputAction::West : InputAction::East;
            if(repeat(button)) {
                if(button == InputAction::West) {
                    if(shop.quantity) {
                        --shop.quantity;
                        moved();
                    }
                } else if(shop.quantity < shopCapacity()) {
                    ++shop.quantity;
                    moved();
                }
            }
            return;
        }
        if(pressed.any(confirmCancelActions)) {
            confirm();
            if(pressed.has(InputAction::Confirm)) {
                const auto result = shop.sell
                                        ? (shop.saleEntry ? shopWorld.sellToMerchant(*shop.saleEntry, shop.quantity)
                                                          : InventoryResult::MissingItems)
                                        : shopWorld.buyFromMerchant(shop.shelfId, shopItem(), shop.quantity);
                if(result != InventoryResult::Success) sound = SoundSignal::Rejected;
            }
            shop.saleEntry.reset();
            shop.stage = ShopStage::Items;
        }
    };
    step();
    if(sound) audio.playFieldSound(*sound);
}
void FieldInteraction::craftStep(InputActions pressed){
    const auto first = shopWorld.craftingMaterials();
    auto sound = [&](SoundSignal id = SoundSignal::Confirm) { audio.playFieldSound(id); };
    if(pressed.has(InputAction::Cancel)){
        if(shop.stage == ShopStage::Items) {
            shop.stage = ShopStage::ForgeChoice;
            shop.forge = true;
            shop.upgrade = false;
            shop.operation = 0;
        } else if(shop.stage == ShopStage::CraftSecond) {
            shop.stage = ShopStage::Items;
            shop.firstMaterial = 0;
        } else if(shop.stage == ShopStage::CraftConfirm) {
            shop.stage = ShopStage::CraftSecond;
            shop.secondMaterial = 0;
        } else {
            shop.stage = ShopStage::Items;
            shop.firstMaterial = shop.secondMaterial = 0;
        }
        shop.notice.clear();sound();return;
    }
    if(shop.stage==ShopStage::CraftNotice){if(pressed.has(InputAction::Confirm)){shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;shop.notice.clear();sound();}return;}
    if(shop.stage==ShopStage::Items){
        if(first.empty())return;
        shop.row=std::min(shop.row,unsigned(first.size()-1));
        unsigned old=shop.row;
        if(pressed.has(InputAction::North)&&shop.row)--shop.row;
        if(pressed.has(InputAction::South)&&shop.row+1<first.size())++shop.row;
        if(old != shop.row) sound(SoundSignal::Cursor);
        if(shop.row<shop.first)shop.first=shop.row;
        if(shop.row>=shop.first+5)shop.first=shop.row-4;
        if(pressed.has(InputAction::Confirm)){shop.firstMaterial=first[shop.row];shop.secondRow=shop.secondFirst=0;shop.stage=ShopStage::CraftSecond;sound();}
    }else if(shop.stage==ShopStage::CraftSecond){
        const auto second = shopWorld.craftingMaterials(shop.firstMaterial);
        if(second.empty())return;
        shop.secondRow=std::min(shop.secondRow,unsigned(second.size()-1));
        unsigned old=shop.secondRow;
        if(pressed.has(InputAction::North)&&shop.secondRow)--shop.secondRow;
        if(pressed.has(InputAction::South)&&shop.secondRow+1<second.size())++shop.secondRow;
        if(old != shop.secondRow) sound(SoundSignal::Cursor);
        if(shop.secondRow<shop.secondFirst)shop.secondFirst=shop.secondRow;
        if(shop.secondRow>=shop.secondFirst+5)shop.secondFirst=shop.secondRow-4;
        if(pressed.has(InputAction::Confirm)){shop.secondMaterial=second[shop.secondRow];shop.stage=ShopStage::CraftConfirm;shop.operation=0;sound();}
    }else if(shop.stage==ShopStage::CraftConfirm){
        if(pressed.has(InputAction::North) || (pressed.has(InputAction::South))) {
            shop.operation = 1 - shop.operation;
            sound(SoundSignal::Cursor);
        }
        if(!pressed.has(InputAction::Confirm))return;
        if(shop.operation){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;sound();return;}
        const auto result = shopWorld.craftAtMerchant(shop.firstMaterial, shop.secondMaterial);
        shop.notice=result==InventoryResult::Success?"success":result==InventoryResult::MissingItems?"missing":
            result==InventoryResult::InsufficientGold?"poor":result==InventoryResult::Full?"full":"invalid";
        shop.stage = ShopStage::CraftNotice;
        sound(result == InventoryResult::Success ? SoundSignal::Confirm : SoundSignal::Rejected);
        return;
    }
}
void FieldInteraction::upgradeStep(InputActions pressed) {
    auto sound = [&](SoundSignal id = SoundSignal::Confirm) { audio.playFieldSound(id); };
    const auto targets = upgradeTargets();
    auto settle = [&] {
        shop.row = targets.empty() ? 0 : std::min(shop.row, unsigned(targets.size() - 1));
        if(shop.row < shop.first) shop.first = shop.row;
        if(shop.row >= shop.first + 5) shop.first = shop.row - 4;
    };
    auto receipt = [&](InventoryResult result) {
        shop.notice = result == InventoryResult::Success            ? "success"
                      : result == InventoryResult::InsufficientGold ? "poor"
                      : result == InventoryResult::Full             ? "full"
                      : result == InventoryResult::MissingItems     ? "missing"
                                                                    : "invalid";
        shop.stage = ShopStage::UpgradeNotice;
        sound(result == InventoryResult::Success ? SoundSignal::Confirm : SoundSignal::Rejected);
    };
    // A null quote means the selected item cannot advance at the party's current level.
    // Candidates are read again because a settled step invalidates bag references.
    auto capped = [&] {
        const auto current = upgradeTargets();
        return current.empty() || !shopWorld.upgradeQuote(current.at(std::min<size_t>(shop.row, current.size() - 1)));
    };
    switch(shop.stage) {
    case ShopStage::UpgradeList: {
        settle();
        const unsigned before = shop.row;
        if(pressed.has(InputAction::North) && shop.row) --shop.row;
        if(pressed.has(InputAction::South) && shop.row + 1 < targets.size()) ++shop.row;
        settle();
        if(before != shop.row) sound(SoundSignal::Cursor);
        if(pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::ForgeChoice;
            shop.forge = true;
            shop.upgrade = false;
            shop.operation = 1;
            sound();
        } else if(pressed.has(InputAction::Confirm) && !targets.empty()) {
            if(capped())
                sound(SoundSignal::Rejected);
            else {
                shop.stage = ShopStage::UpgradeMenu;
                shop.operation = 0;
                sound();
            }
        }
        break;
    }
    case ShopStage::UpgradeMenu: {
        if(pressed.has(InputAction::North)) {
            shop.operation = (shop.operation + 2) % 3;
            sound(SoundSignal::Cursor);
        } else if(pressed.has(InputAction::South)) {
            shop.operation = (shop.operation + 1) % 3;
            sound(SoundSignal::Cursor);
        }
        if(pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::UpgradeList;
            sound();
        } else if(pressed.has(InputAction::Confirm)) {
            if(shop.operation == 2) {
                shop.stage = ShopStage::UpgradeList;
                sound();
            } else if(shop.operation == 0) {
                shop.stage = ShopStage::UpgradeDirect;
                sound();
            } else {
                // Inheriting needs an idle +1 or higher piece; the best credit is preselected.
                const auto donors = shopWorld.idleUpgrades(targets.at(shop.row));
                if(donors.empty())
                    sound(SoundSignal::Rejected);
                else {
                    shop.donorRow = 0;
                    shop.upgradeTier = shopWorld.coveredUpgradeTier(targets.at(shop.row), donors.front());
                    shop.stage = ShopStage::UpgradeInherit;
                    sound();
                }
            }
        }
        break;
    }
    case ShopStage::UpgradeDirect: {
        if(pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::UpgradeMenu;
            sound();
        } else if(pressed.has(InputAction::Confirm)) {
            if(targets.empty() || shop.row >= targets.size()) {
                shop.stage = ShopStage::UpgradeList;
                sound(SoundSignal::Rejected);
                break;
            }
            const auto result = shopWorld.upgradeEquipment(targets.at(shop.row));
            // Stay on the same item for repeated confirmation until it is capped.
            if(result == InventoryResult::Success && !capped())
                sound();
            else
                receipt(result);
        }
        break;
    }
    case ShopStage::UpgradeInherit: {
        const auto donors = targets.empty() ? std::vector<unsigned>() : shopWorld.idleUpgrades(targets.at(shop.row));
        const auto direct =
            targets.empty() ? std::optional<UpgradeQuote>() : shopWorld.upgradeQuote(targets.at(shop.row));
        if(donors.empty() || !direct) {
            shop.stage = ShopStage::UpgradeMenu;
            sound();
            break;
        }
        const unsigned donorCount = unsigned(donors.size());
        shop.donorRow %= donorCount;
        const unsigned oldDonor = shop.donorRow, oldTier = shop.upgradeTier;
        if(pressed.has(InputAction::West)) shop.donorRow = (shop.donorRow + donorCount - 1) % donorCount;
        if(pressed.has(InputAction::East)) shop.donorRow = (shop.donorRow + 1) % donorCount;
        if(oldDonor != shop.donorRow)
            shop.upgradeTier = shopWorld.coveredUpgradeTier(targets.at(shop.row), donors.at(shop.donorRow));
        const unsigned maxTier = std::min(direct->tierCap, equipmentTier(donors.at(shop.donorRow)));
        shop.upgradeTier = std::max(direct->destTier, std::min(shop.upgradeTier, maxTier));
        if(pressed.has(InputAction::North) && shop.upgradeTier < maxTier) ++shop.upgradeTier;
        if(pressed.has(InputAction::South) && shop.upgradeTier > direct->destTier) --shop.upgradeTier;
        if(oldDonor != shop.donorRow || oldTier != shop.upgradeTier) sound(SoundSignal::Cursor);
        if(pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::UpgradeMenu;
            sound();
        } else if(pressed.has(InputAction::Confirm)) {
            const auto quote = shopWorld.upgradeQuote(targets.at(shop.row), donors.at(shop.donorRow), shop.upgradeTier);
            if(!quote)
                sound(SoundSignal::Rejected);
            else if(quote->credit > quote->rawCost) {
                shop.stage = ShopStage::UpgradeOverflow;
                sound();
            } else
                receipt(shopWorld.inheritUpgrade(targets.at(shop.row), donors.at(shop.donorRow), shop.upgradeTier));
        }
        break;
    }
    case ShopStage::UpgradeOverflow: {
        if(pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::UpgradeInherit;
            sound();
        } else if(pressed.has(InputAction::Confirm)) {
            const auto donors =
                targets.empty() ? std::vector<unsigned>() : shopWorld.idleUpgrades(targets.at(shop.row));
            if(shop.donorRow >= donors.size() || targets.empty()) {
                shop.stage = ShopStage::UpgradeMenu;
                sound(SoundSignal::Rejected);
            } else {
                receipt(shopWorld.inheritUpgrade(targets.at(shop.row), donors.at(shop.donorRow), shop.upgradeTier));
            }
        }
        break;
    }
    case ShopStage::UpgradeNotice:
        if(pressed.has(InputAction::Confirm) || pressed.has(InputAction::Cancel)) {
            shop.stage = ShopStage::UpgradeList;
            shop.notice.clear();
            sound();
        }
        break;
    default: break;
    }
}
}
