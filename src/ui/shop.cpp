#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::vector<unsigned> FieldInteraction::shopRows() const {
    if(!shop.sell)return merchantShelf();
    std::vector<unsigned> result;
    for(const auto& entry : menuWorld.bagEntries()) result.push_back(entry.slot);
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
    if(shop.forge&&shop.stage!=ShopStage::Action){craftStep(pressed);return;}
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
                shop.stage = ShopStage::Items;
                shop.row = shop.first = shop.secondRow = shop.secondFirst = shop.operation = 0;
                shop.firstMaterial = shop.secondMaterial = 0;
                confirm();
                return;
            }
            if(pressed.any(horizontalActions)) {
                unsigned action = shop.forge ? 2 : shop.sell ? 1 : 0;
                action = (action + (pressed.has(InputAction::West) ? 2 : 1)) % 3;
                shop.sell = action == 1;
                shop.forge = action == 2;
                moved();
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
        if(shop.stage==ShopStage::Items)shop.stage=ShopStage::Action;
        else if(shop.stage==ShopStage::CraftSecond){shop.stage=ShopStage::Items;shop.firstMaterial=0;}
        else if(shop.stage==ShopStage::CraftConfirm){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;}
        else {shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;}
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
}
