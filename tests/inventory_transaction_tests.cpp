#include "tt/world/session.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Repeated reservation accepted");}
}
namespace tt {
struct WorldScenarioTestAccess {
    static void originalEarlyShops(WorldSession& world){
        const auto tap=[&](uint8_t button){world.step(button);world.step(0);};
        const auto visit=[&](uint16_t map,unsigned event,const std::vector<unsigned>& expected){
            world.newGame();
            for(unsigned frame=0;frame<8000&&!world.freeToMove()&&world.failure().empty();++frame)
                world.step(frame%17?0:64);
            check(world.freeToMove(),"Opening did not settle before shop fixture");
            // Start the merchant's actual continuation as an isolated fixture.
            world.startEvent(map,event);
            world.step(0);
            check(world.interaction().kind==WorldInteractionKind::Shop,"Merchant event did not open a shop");
            check(world.fieldInteraction().shopRows()==expected,"Early merchant stock differs from the original BIN");
            const auto before=world.inventory.quantity(1);
            const auto gold=world.gold;
            tap(64);
            check(world.fieldInteraction().shopItem()==1,"First original shop item was not selected");
            const auto price=world.fieldInteraction().shopPrice();
            tap(64);
            tap(8);
            tap(64);
            check(world.inventory.quantity(1)==before+1&&world.gold+price==gold,"Early merchant purchase did not settle");
        };
        // Original stock pointer table 0x1161a, catalogs 0 and 1.
        visit(257,49,{1,12,15,50,146,114,178,203,290});
        visit(772,19,{1,12,15,16,337,50,114,146,147,178,179,203,242,243,290,291});
    }
    static void shop(WorldSession& world){
        world.newGame();
        auto& inventory=world.inventory;
        for(unsigned slot:{127u,128u,253u}){
            inventory.bag={};inventory.bag[slot]={1,3};
            if(slot>=128)inventory.bag[slot&127]={2,7};
            const auto before=inventory.bag;world.gold=100;
            auto& interaction=world.interactions;interaction.openShop(0);
            interaction.shop.sell=true;interaction.shop.stage=ShopStage::Quantity;
            interaction.shop.row=slot;interaction.shop.quantity=2;
            check(interaction.shopCapacity()==3,"High shop row lost capacity");
            const auto price=interaction.shopPrice();interaction.step(64,64);
            check(inventory.bag[slot].id==1&&inventory.bag[slot].quantity==1,"Sale did not remove selected stock");
            check(world.gold==100+price*2,"Sale credited wrong price");
            for(unsigned i=0;i<before.size();++i)if(i!=slot)
                check(before[i].id==inventory.bag[i].id&&before[i].quantity==inventory.bag[i].quantity,"Sale changed another slot");
        }
    }
    static void battle(WorldSession& world){
        world.newGame();world.inventory.bag={};
        for(unsigned id:{1u,2u})world.roster.recruit(id);
        world.combat.beginScripted(512,0,world.roster,{1,2,0,0},{},0,&world.inventory);
        auto& battle=const_cast<OriginalBattle&>(world.battle());
        while(battle.phase==BattlePhase::Opening)world.combat.step();
        auto ready=[&]{battle.state.clock.disabledMask=255;battle.state.clock.readyMask=3;battle.state.clock.selectedMask=0;};
        for(unsigned slot:{127u,128u,253u}){
            world.inventory.bag={};world.inventory.bag[slot]={1,2};
            const auto reference=world.inventory.referenceAt(slot);
            if(slot>=128)world.inventory.bag[slot&127]={2,7};
            const auto before=world.inventory.snapshot();ready();
            check(battle.commandItem(0,0,reference)&&!battle.commandItem(1,0,reference),"Stale shared item reservation accepted");
            battle.refundItems();
            ready();
            const auto refreshed=world.inventory.referenceAt(slot);
            check(battle.commandItem(0,0,refreshed),"First refreshed item reservation failed");
            const auto shared=world.inventory.referenceAt(slot);
            check(battle.commandItem(1,0,shared),"Shared item reservations failed");
            battle.refundItems();battle.refundItems();
            check(world.inventory.snapshot()==before,"Battle refund changed identity, slot or quantity");
        }
        // Deferred menu command rejected after actor falls: release exactly once.
        world.inventory.bag={};world.inventory.bag[253]={1,1};ready();
        const auto before=world.inventory.snapshot();
        const auto deferred=world.inventory.referenceAt(253);
        check(battle.commandItem(0,0,deferred,true),"Deferred item command failed");
        battle.state.units[0].flags|=64;battle.finishMenuCommand();battle.refundItems();
        check(world.inventory.snapshot()==before,"KO during menu close lost reserved item");
        battle.state.units[0].flags&=~64u;ready();
        check(battle.commandItem(0,0,world.inventory.referenceAt(253)),"Reset reservation failed");
        world.combat.reset();check(world.inventory.snapshot()==before,"Session reset lost reserved item");
    }
};
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected compiled content");tt::Content content(tt::fs::u8path(argv[1]));
    tt::OriginalInventory inventory(content);using R=tt::InventoryResult;uint32_t gold=100;
    auto unchanged=[&](auto action,R expected){const auto before=inventory.snapshot();const auto cash=gold;
        check(action()==expected,"Unexpected transaction failure reason");check(inventory.snapshot()==before&&gold==cash,"Failed transaction changed inventory or gold");};
    inventory.bag[128]={1,3};
    check(inventory.transact({{1,1},{1,2}},{{2,100}},-25,gold)==R::Success,"Batch transaction failed");
    check(inventory.quantity(1)==0&&inventory.quantity(2)==100&&gold==75,"Batch totals or price incorrect");
    unchanged([&]{return inventory.transact({{2,101}},{{3,1}},0,gold);},R::MissingItems);
    unchanged([&]{return inventory.transact({},{{3,1}},-76,gold);},R::InsufficientGold);
    unchanged([&]{return inventory.transact({},{{0,1}},0,gold);},R::InvalidItem);
    unchanged([&]{return inventory.transact({},{{1,0}},0,gold);},R::InvalidQuantity);
    unchanged([&]{return inventory.transact({},{{1,std::numeric_limits<unsigned>::max()},{1,2}},0,gold);},R::InvalidQuantity);
    unchanged([&]{return inventory.transact({},{{1,1}},std::numeric_limits<int64_t>::max(),gold);},R::GoldLimit);
    unchanged([&]{return inventory.transact({},{{1,1}},std::numeric_limits<int64_t>::min(),gold);},R::InsufficientGold);
    for(auto& stack:inventory.bag)stack={1,99};
    unchanged([&]{return inventory.transact({},{{2,1}},0,gold);},R::Full);
    check(inventory.transact({{1,99}},{{2,99}},0,gold)==R::Success,"Consumed materials did not free space");
    check(inventory.transact({{2,99}},{{2,99}},0,gold)==R::Success,"Same input/product identity failed");
    // Isolated extended item definition checks full identity preservation.
    inventory.bag={};inventory.bag[253]={513,2};inventory.bag[125]={257,7};
    const auto before=inventory.snapshot();
    const auto a=inventory.reserve(253),b=inventory.reserve(253);check(a&&b,"Inventory reservation failed");
    unchanged([&]{return inventory.transact({},{{1,1}},0,gold);},R::Reserved);
    check(!inventory.sort()&&!inventory.sell(253,1,gold),"Reserved inventory was tradable");
    inventory.release(*a);inventory.release(*b);check(inventory.snapshot()==before,"Extended item refund corrupted identity");
    rejects([&]{inventory.release(*a);});
    const auto c=inventory.reserve(253),d=inventory.reserve(253);inventory.spend(*c);inventory.release(*d);
    check(inventory.bag[253].id==513&&inventory.bag[253].quantity==1,"Spend/release lifecycle failed");
    const auto e=inventory.reserve(253);inventory.spend(*e);check(!inventory.bag[253].id&&!inventory.bag[253].quantity,"Consumed reservation left ghost stock");
    rejects([&]{inventory.spend(*e);});
    inventory.bag={};inventory.bag[128]={1,1};gold=9999999;
    check(!inventory.sell(128,1,gold)&&inventory.bag[128].quantity==1&&gold==9999999,"Gold overflow sale changed state");
    inventory.bag={};inventory.bag[0]={2,1};inventory.bag[253]={1,3};
    const auto entries=inventory.entries();
    check(entries.size()==254&&entries.front().slot==0&&entries.front().item==2&&entries.at(128).empty(),
          "Entry view did not preserve front, back-half and empty positions");
    const auto front=inventory.referenceAt(0),back=inventory.referenceAt(253);
    check(inventory.entry(front)&&inventory.entry(back)&&inventory.entryAt(128).empty(),"Entry references did not resolve current stock");
    check(inventory.sort()&&!inventory.entry(front)&&!inventory.entry(back),"Sorting did not invalidate the old entry reference");
    const auto current=inventory.referenceAt(0);inventory.discard(current.slot);
    check(!inventory.entry(current),"Deleted entry reference remained valid");
    tt::WorldSession world(content);tt::WorldScenarioTestAccess::originalEarlyShops(world);tt::WorldScenarioTestAccess::shop(world);tt::WorldScenarioTestAccess::battle(world);
    std::cout<<"PASS batch transactions, atomic failures, gold bounds, high-slot shop sales and battle reservation lifecycles (isolated fixtures)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
