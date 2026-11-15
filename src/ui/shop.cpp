#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::vector<unsigned> FieldInteraction::shopRows() const {
    if(!shop.sell)return world.inventory.definitions.at("catalogs").at(shop.catalog).get<std::vector<unsigned>>();
    std::vector<unsigned> result;for(unsigned i=0;i<world.inventory.bag.size();++i)result.push_back(i);return result;
}
unsigned FieldInteraction::shopItem() const {auto rows=shopRows();if(rows.empty())return 0;unsigned row=rows[shop.row%rows.size()];return shop.sell?world.inventory.bag[row].id:row;}
unsigned FieldInteraction::shopPrice() const {unsigned item=shopItem();if(!item||item>=world.inventory.definitions.at("prices").size())return 0;unsigned price=world.inventory.definitions.at("prices").at(item);return shop.sell?price>>1:price;}
unsigned FieldInteraction::shopCapacity() const {
    auto rows=shopRows();if(rows.empty())return 0;
    if(shop.sell)return world.inventory.bag[shop.row&127].id?world.inventory.bag[shop.row].quantity:0;
    unsigned price=shopPrice(),capacity=world.inventory.buyCapacity(shopItem());return price?std::min(capacity,world.gold/price):capacity;
}
void FieldInteraction::shopStep(uint8_t held){
    unsigned sound=0;
    auto confirm=[&](){sound=0x806b;};
    auto moved=[&](){sound=0x806c;};
    auto repeat=[&](unsigned button){if(pressed&button){shop.repeat=8;return true;}if(shop.repeat){--shop.repeat;return false;}return true;};
    auto step=[&](){
    if(shop.stage==ShopStage::Action){
        if(pressed&16){close();world.eventReady=true;confirm();return;}
        if(pressed&64){shop.stage=ShopStage::Items;shop.row=shop.first=0;confirm();return;}
        if(pressed&12){shop.sell=!shop.sell;moved();}
        return;
    }
    auto rows=shopRows();if(!rows.empty())shop.row=std::min(shop.row,unsigned(rows.size()-1));else shop.row=0;
    if(shop.stage==ShopStage::Items){
        bool changed=false;
        if(held&1){if(repeat(1)&&shop.row){--shop.row;changed=true;}}
        else if(held&2){if(repeat(2)&&shop.row+1<rows.size()){++shop.row;changed=true;}}
        if(changed){if(shop.row<shop.first)--shop.first;if(shop.row>=shop.first+5)++shop.first;moved();}
        if(pressed&64){confirm();unsigned capacity=shop.sell?shopCapacity():world.inventory.buyCapacity(shopItem());if(capacity){shop.stage=ShopStage::Quantity;shop.quantity=0;shop.notice.clear();}return;}
        if(pressed&16){shop.stage=ShopStage::Action;confirm();}
        return;
    }
    if(held&12){unsigned button=held&4?4:8;if(repeat(button)){
        if(button==4){if(shop.quantity){--shop.quantity;moved();}}
        else if(shop.quantity<shopCapacity()){++shop.quantity;moved();}
    }return;}
    if(pressed&80){
        if(pressed&64){
            if(shop.sell){
                // Original 011098 computes the stock offset with a byte shift.
                auto& stock=world.inventory.bag[shop.row&127];world.gold+=shopPrice()*shop.quantity;
                stock.quantity=uint8_t(stock.quantity-shop.quantity);if(!stock.quantity)stock.id=0;
            }else world.inventory.buy(shopItem(),shop.quantity,world.gold);
        }
        shop.stage=ShopStage::Items;confirm();
    }
    };step();if(sound)world.requestAudio(sound);
}
}
