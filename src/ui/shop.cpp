#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::vector<unsigned> FieldInteraction::shopRows() const {
    if(!shop.sell)return merchantShelf();
    std::vector<unsigned> result;for(const auto& entry:world.inventory.entries())result.push_back(entry.slot);return result;
}
unsigned FieldInteraction::shopItem() const {auto rows=shopRows();if(rows.empty())return 0;unsigned row=rows[shop.row%rows.size()];return shop.sell?world.inventory.entryAt(row).item:row;}
unsigned FieldInteraction::shopPrice() const {
    unsigned item=shopItem();const auto found=item?world.inventory.items().find(item):world.inventory.items().end();
    if(found==world.inventory.items().end())return 0;
    return world.inventory.items().at(item).price>>(shop.sell?1:0);
}
unsigned FieldInteraction::shopCapacity() const {
    auto rows=shopRows();if(rows.empty())return 0;
    if(shop.sell){
        if(shop.stage==ShopStage::Quantity)return shop.saleEntry?world.inventory.sellCapacity(*shop.saleEntry):0;
        return world.inventory.sellCapacity(world.inventory.referenceAt(rows[shop.row%rows.size()]));
    }
    unsigned price=shopPrice(),capacity=world.inventory.buyCapacity(shopItem());return price?std::min(capacity,world.gold/price):capacity;
}
void FieldInteraction::shopStep(uint8_t held){
    if(shop.forge&&shop.stage!=ShopStage::Action){craftStep();return;}
    unsigned sound=0;
    auto confirm=[&](){sound=0x806b;};
    auto moved=[&](){sound=0x806c;};
    auto repeat=[&](unsigned button){if(pressed&button){shop.repeat=8;return true;}if(shop.repeat){--shop.repeat;return false;}return true;};
    auto step=[&](){
    if(shop.stage==ShopStage::Action){
        if(pressed&16){close();world.eventReady=true;confirm();return;}
        if(pressed&64){
            shop.stage=ShopStage::Items;shop.row=shop.first=shop.secondRow=shop.secondFirst=shop.operation=0;
            shop.firstMaterial=shop.secondMaterial=0;
            confirm();return;
        }
        if(pressed&12){
            unsigned action=shop.forge?2:shop.sell?1:0;
            action=(action+((pressed&4)?2:1))%3;
            shop.sell=action==1;shop.forge=action==2;moved();
        }
        return;
    }
    auto rows=shopRows();if(!rows.empty())shop.row=std::min(shop.row,unsigned(rows.size()-1));else shop.row=0;
    if(shop.stage==ShopStage::Items){
        bool changed=false;
        if(held&1){if(repeat(1)&&shop.row){--shop.row;changed=true;}}
        else if(held&2){if(repeat(2)&&shop.row+1<rows.size()){++shop.row;changed=true;}}
        if(changed){if(shop.row<shop.first)--shop.first;if(shop.row>=shop.first+5)++shop.first;moved();}
        if(pressed&64){
            const auto capacity=shop.sell?shopCapacity():world.inventory.buyCapacity(shopItem());
            if(!capacity){sound=0x807e;return;}
            if(shop.sell)shop.saleEntry=world.inventory.referenceAt(rows.at(shop.row));
            shop.stage=ShopStage::Quantity;shop.quantity=0;shop.notice.clear();confirm();return;
        }
        if(pressed&16){shop.stage=ShopStage::Action;confirm();}
        return;
    }
    if(held&12){unsigned button=held&4?4:8;if(repeat(button)){
        if(button==4){if(shop.quantity){--shop.quantity;moved();}}
        else if(shop.quantity<shopCapacity()){++shop.quantity;moved();}
    }return;}
    if(pressed&80){
        confirm();
        if(pressed&64){
            const auto result=shop.sell
                ?(shop.saleEntry?world.sellToMerchant(*shop.saleEntry,shop.quantity):InventoryResult::MissingItems)
                :world.buyFromMerchant(shop.shelfId,shopItem(),shop.quantity);
            if(result!=InventoryResult::Success)sound=0x807e;
        }
        shop.saleEntry.reset();
        shop.stage=ShopStage::Items;
    }
    };step();if(sound)world.requestAudio(sound);
}
void FieldInteraction::craftStep(){
    const auto& economy=world.economy;
    const auto first=economy.selectableMaterials(world.inventory,&world.roster);
    auto sound=[&](unsigned id=0x806b){world.requestAudio(id);};
    if(pressed&16){
        if(shop.stage==ShopStage::Items)shop.stage=ShopStage::Action;
        else if(shop.stage==ShopStage::CraftSecond){shop.stage=ShopStage::Items;shop.firstMaterial=0;}
        else if(shop.stage==ShopStage::CraftConfirm){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;}
        else {shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;}
        shop.notice.clear();sound();return;
    }
    if(shop.stage==ShopStage::CraftNotice){if(pressed&64){shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;shop.notice.clear();sound();}return;}
    if(shop.stage==ShopStage::Items){
        if(first.empty())return;
        shop.row=std::min(shop.row,unsigned(first.size()-1));
        unsigned old=shop.row;
        if((pressed&1)&&shop.row)--shop.row;
        if((pressed&2)&&shop.row+1<first.size())++shop.row;
        if(old!=shop.row)sound(0x806c);
        if(shop.row<shop.first)shop.first=shop.row;
        if(shop.row>=shop.first+5)shop.first=shop.row-4;
        if(pressed&64){shop.firstMaterial=first[shop.row];shop.secondRow=shop.secondFirst=0;shop.stage=ShopStage::CraftSecond;sound();}
    }else if(shop.stage==ShopStage::CraftSecond){
        const auto second=economy.selectableMaterials(world.inventory,&world.roster,shop.firstMaterial);
        if(second.empty())return;
        shop.secondRow=std::min(shop.secondRow,unsigned(second.size()-1));
        unsigned old=shop.secondRow;
        if((pressed&1)&&shop.secondRow)--shop.secondRow;
        if((pressed&2)&&shop.secondRow+1<second.size())++shop.secondRow;
        if(old!=shop.secondRow)sound(0x806c);
        if(shop.secondRow<shop.secondFirst)shop.secondFirst=shop.secondRow;
        if(shop.secondRow>=shop.secondFirst+5)shop.secondFirst=shop.secondRow-4;
        if(pressed&64){shop.secondMaterial=second[shop.secondRow];shop.stage=ShopStage::CraftConfirm;shop.operation=0;sound();}
    }else if(shop.stage==ShopStage::CraftConfirm){
        if((pressed&1)||(pressed&2)){shop.operation=1-shop.operation;sound(0x806c);}
        if(!(pressed&64))return;
        if(shop.operation){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;sound();return;}
        const auto result=economy.craftPair(shop.firstMaterial,shop.secondMaterial,world.inventory,world.gold,&world.roster);
        shop.notice=result==InventoryResult::Success?"success":result==InventoryResult::MissingItems?"missing":
            result==InventoryResult::InsufficientGold?"poor":result==InventoryResult::Full?"full":"invalid";
        shop.stage=ShopStage::CraftNotice;sound(result==InventoryResult::Success?0x806b:0x807e);return;
    }
}
}
