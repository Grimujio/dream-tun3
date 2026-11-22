#include "tt/world/session.hpp"
#include "inventory_fixture.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>

using tt::test::fillInventorySlots;
using tt::test::installInventorySlots;

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Repeated reservation accepted");}
}
namespace tt {
struct WorldScenarioTestAccess {
    static void originalEarlyShops(WorldSession& world){
        const auto tap=[&](tt::InputAction button){world.step(button);world.step(tt::InputActions{});};
        const auto visit=[&](uint16_t map,unsigned event,const std::vector<unsigned>& expected){
            world.newGame();
            for(unsigned frame=0;frame<8000&&!world.freeToMove();++frame)
                world.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
            check(world.freeToMove(),"Opening did not settle before shop fixture");
            // Start the merchant's actual continuation as an isolated fixture.
            world.startEvent(world.eventEntrance(map,event));
            world.step(tt::InputActions{});
            check(world.interaction().kind==WorldInteractionKind::Shop,"Merchant event did not open a shop");
            check(world.fieldInteraction().shopRows()==expected,"Early merchant stock differs from the original BIN");
            const auto before=world.inventory.quantity(1);
            const auto gold=world.gold;
            tap(tt::InputAction::Confirm);
            check(world.fieldInteraction().shopItem()==1,"First original shop item was not selected");
            const auto price=world.fieldInteraction().shopPrice();
            tap(tt::InputAction::Confirm);
            tap(tt::InputAction::East);
            tap(tt::InputAction::Confirm);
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
            if(slot>=128)installInventorySlots(inventory,{{slot,{1,3}},{slot&127,{2,7}}});
            else installInventorySlots(inventory,{{slot,{1,3}}});
            const auto before=inventory.snapshot();world.gold=100;
            auto& interaction=world.interactions;interaction.openShop("shop_000");
            interaction.step({tt::InputAction::East,tt::InputAction::East});interaction.step({tt::InputAction::Confirm,tt::InputAction::Confirm});
            for(unsigned row=0;row<slot;++row)interaction.step({tt::InputAction::South,tt::InputAction::South});
            check(interaction.shopState().row==slot&&interaction.shopCapacity()==3,"High shop row lost capacity");
            const auto price=interaction.shopPrice();
            interaction.step({tt::InputAction::Confirm,tt::InputAction::Confirm});interaction.step({tt::InputAction::East,tt::InputAction::East});interaction.step({tt::InputAction::East,tt::InputAction::East});interaction.step({tt::InputAction::Confirm,tt::InputAction::Confirm});
            check(inventory.entryAt(slot).item==1&&inventory.entryAt(slot).quantity==1,"Sale did not remove selected stock");
            check(world.gold==100+price*2,"Sale credited wrong price");
            const auto after=inventory.snapshot();
            for(unsigned i=0;i<before.at("bag").size();++i)if(i!=slot)
                check(before.at("bag").at(i)==after.at("bag").at(i),"Sale changed another slot");
        }
    }
    static void rejectedShopTrades(WorldSession& world){
        world.newGame();
        auto& ui=world.interactions;
        auto& bag=world.inventory;
        const auto unchanged=[&](tt::InputAction button){
            const auto inventory=bag.snapshot(),party=world.roster.encode();
            const auto gold=world.gold;
            ui.step({button,button});
            check(bag.snapshot()==inventory&&world.roster.encode()==party&&world.gold==gold,
                  "Rejected or cancelled merchant trade changed state");
        };
        const auto selectPurchase=[&](){
            ui.openShop("shop_000");ui.step({tt::InputAction::Confirm,tt::InputAction::Confirm});ui.step({tt::InputAction::Confirm,tt::InputAction::Confirm});ui.step({tt::InputAction::East,tt::InputAction::East});
            check(ui.shopState().quantity==1,"Could not select one shop item");
        };
        for(unsigned scenario=0;scenario<4;++scenario){
            installInventorySlots(bag,{{0,{2,1}}});world.gold=100;
            selectPurchase();
            std::optional<ItemReservation> reservation;
            if(scenario==1)world.gold=ui.shopPrice()-1;
            if(scenario==2)fillInventorySlots(bag,2,99);
            if(scenario==3){
                reservation=bag.reserve(0);
                check(bool(reservation),"Shop reservation fixture could not reserve stock");
            }
            unchanged(scenario==0?tt::InputAction::Cancel:tt::InputAction::Confirm);
            if(reservation)bag.release(*reservation);
        }
        const auto selectSale=[&](){
            ui.openShop("shop_000");ui.step({tt::InputAction::East,tt::InputAction::East});ui.step({tt::InputAction::Confirm,tt::InputAction::Confirm});ui.step({tt::InputAction::Confirm,tt::InputAction::Confirm});ui.step({tt::InputAction::East,tt::InputAction::East});
            check(ui.shopState().quantity==1,"Could not select one item to sell");
        };
        installInventorySlots(bag,{{0,{1,1}}});world.gold=9999999;
        selectSale();unchanged(tt::InputAction::Confirm);
        world.gold=100;
        selectSale();
        check(bag.add(2),"Could not invalidate the selected sale reference");
        unchanged(tt::InputAction::Confirm);
    }
    static void battle(WorldSession& world){
        world.newGame();
        for(unsigned id:{1u,2u})world.roster.recruit(id);
        world.combat.begin({512,0,std::array<tt::CharacterId,4>{1,2,0,0}},world.roster,{},&world.inventory);
        auto& battle=const_cast<OriginalBattle&>(world.battle());
        while(battle.phase==BattlePhase::Opening)world.combat.step();
        auto ready=[&]{
            auto& clock=battle.state.clock;
            for(unsigned slot=0;slot<8;++slot){clock.interrupt(slot);clock.pause(slot);}
            clock.markReady(0);clock.markReady(1);
        };
        for(unsigned slot:{127u,128u,253u}){
            if(slot>=128)installInventorySlots(world.inventory,{{slot,{1,2}},{slot&127,{2,7}}});
            else installInventorySlots(world.inventory,{{slot,{1,2}}});
            const auto reference=world.inventory.referenceAt(slot);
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
        installInventorySlots(world.inventory,{{253,{1,1}}});ready();
        const auto before=world.inventory.snapshot();
        const auto deferred=world.inventory.referenceAt(253);
        check(battle.commandItem(0,0,deferred,true),"Deferred item command failed");
        auto& actor=battle.state.units[0];const auto hp=actor.hp;
        actor.knockOut();battle.finishMenuCommand();battle.refundItems();
        check(world.inventory.snapshot()==before,"KO during menu close lost reserved item");
        actor.revive();actor.hp=hp;ready();
        check(battle.commandItem(0,0,world.inventory.referenceAt(253)),"Reset reservation failed");
        world.combat.reset();check(world.inventory.snapshot()==before,"Session reset lost reserved item");
    }
    static void menuReorder(WorldSession& world){
        world.newGame();
        installInventorySlots(world.inventory,{{0,{2,1}},{1,{1,1}},{253,{3,1}}});
        world.openFieldMenu();
        world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});
        check(world.interactions.menuState().page==MenuPage::Items&&world.interactions.menuState().stage==MenuStage::List,
              "Formal item menu did not open");
        const auto original=world.inventory.snapshot();
        world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Cancel});
        check(world.inventory.snapshot()==original,"Cancelled reorder changed inventory");
        world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::East});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});
        check(world.inventory.entryAt(0).item==1&&world.inventory.entryAt(1).item==2,"Formal item menu failed to reorder entries");
        const auto reserved=world.inventory.reserve(0);
        check(reserved&&reserved->item==1,"Reserved reorder source was not current menu stock");
        const auto reservedState=world.inventory.snapshot();
        world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::East});world.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});
        check(world.inventory.snapshot()==reservedState,"Reserved entry could still be reordered");
        check(world.interactions.menuState().armed==255,"Rejected reorder kept an armed entry");
        world.inventory.release(*reserved);
    }
    static void menuEquipment(WorldSession& world){
        world.newGame();
        installInventorySlots(world.inventory,{{0,{369,1}},{1,{177,1}}});
        world.openFieldMenu();
        const auto tap=[&](tt::InputAction button){world.stepFieldInteraction({tt::InputActions{},button});};
        tap(tt::InputAction::South);tap(tt::InputAction::South);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);
        check(world.interactions.menuState().page==MenuPage::Equipment
              &&world.interactions.menuState().stage==MenuStage::List
              &&world.interactions.menuState().field==1,"New equipment did not reach its menu list");
        world.render();
        tap(tt::InputAction::Confirm);
        check(world.party().character(1).equipment.at(1)==369,"New equipment menu entry did not equip");
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        world.render();
        check(world.party().character(1).equipment.at(1)==177,"Base equipment was not displayed and equipped after replacement");
        installInventorySlots(world.inventory,{{0,{351,1}}});
        tap(tt::InputAction::South);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.party().character(1).equipment.at(4)==351,"Mount could not be equipped through the menu");
        fillInventorySlots(world.inventory,1,99);
        const auto stock=world.inventory.snapshot(),party=world.party().encode();
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Cancel);
        check(world.inventory.snapshot()==stock&&world.party().encode()==party,"Cancelled unequip changed state");
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.inventory.snapshot()==stock&&world.party().encode()==party,"Full bag accepted unequip");
        world.inventory.discard(0);
        const auto reservation=world.inventory.reserve(1);
        check(bool(reservation),"Could not prepare reserved inventory");
        const auto reservedStock=world.inventory.snapshot();
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.inventory.snapshot()==reservedStock&&world.party().encode()==party,"Reserved inventory accepted unequip");
        world.inventory.release(*reservation);
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(!world.party().character(1).equipment.at(4)&&world.inventory.quantity(351)==1,"Unequip did not return the mount");
        for(unsigned cancel=0;cancel<5&&world.interactions.active();++cancel)tap(tt::InputAction::Cancel);
        check(!world.interactions.active(),"Equipment menu did not close");
    }
    static void menuFieldTactic(WorldSession& world){
        world.newGame();
        auto caster=world.party().character(1);
        caster.hp=1;
        caster.mp=caster.maxMp;
        // Isolated fixture for the field skill path, independent of story rewards.
        caster.tactics.fill(0);
        caster.tactics[0]=1;
        world.roster.replaceRecord(caster.id,caster);
        const auto stock=world.inventory.snapshot();
        world.openFieldMenu();
        const auto tap=[&](tt::InputAction button){world.stepFieldInteraction({tt::InputActions{},button});};
        tap(tt::InputAction::South);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.fieldInteraction().menuState().page==MenuPage::Tactics&&
              world.fieldInteraction().menuState().stage==MenuStage::List,"Tactic menu did not open its list");
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.fieldInteraction().menuState().stage==MenuStage::Recipient,"Available field skill did not open targeting");
        tap(tt::InputAction::Confirm);
        const auto& after=world.party().character(caster.id);
        check(after.hp==std::min(after.maxHp,1u+50u+caster.intelligence)&&after.mp+5==caster.mp,
              "Menu field tactic did not settle healing and MP");
        check(world.inventory.snapshot()==stock,"Field tactic altered the bag");
    }
    static void menuFieldUse(WorldSession& world){
        world.newGame();world.roster.recruit(2);
        for(const unsigned id:{1u,2u}){
            auto record=world.roster.character(id);record.hp=1;record.mp=1;world.roster.replaceRecord(id,record);
        }
        installInventorySlots(world.inventory,{{0,{45,1}}});
        world.openFieldMenu();
        const auto tap=[&](tt::InputAction button){world.stepFieldInteraction({tt::InputActions{},button});};
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.interactions.menuState().page==MenuPage::Items&&world.interactions.menuState().stage==MenuStage::Recipient,
              "Defined group item did not open recipient mode");
        tap(tt::InputAction::Cancel);
        check(world.interactions.menuState().stage==MenuStage::List&&world.inventory.quantity(45)==1
              &&world.party().character(1).hp==1&&world.party().character(2).mp==1,"Cancelled field use consumed stock or changed party");
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        const auto restored=[&](unsigned id){
            const auto& character=world.party().character(id);
            return character.hp==std::min(101u,unsigned(character.maxHp))&&character.mp==std::min(101u,unsigned(character.maxMp));
        };
        if(world.inventory.quantity(45)!=0||!restored(1)||!restored(2)){
            const auto& first=world.party().character(1);const auto& second=world.party().character(2);
            throw std::runtime_error("Defined group restoration used wrong targets or amounts: stock="+std::to_string(world.inventory.quantity(45))
                +" first="+std::to_string(first.hp)+"/"+std::to_string(first.maxHp)+","+std::to_string(first.mp)+"/"+std::to_string(first.maxMp)
                +" second="+std::to_string(second.hp)+"/"+std::to_string(second.maxHp)+","+std::to_string(second.mp)+"/"+std::to_string(second.maxMp));
        }
        tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);
    }
};
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected compiled content");tt::Content content(tt::fs::u8path(argv[1]));
    tt::OriginalCombatRules rules(content.combatCatalog());tt::OriginalInventory inventory(content);using R=tt::InventoryResult;uint32_t gold=100;
    const tt::OriginalInventory secondInventory(content),candidate(inventory);
    check(inventory.itemDefinition(1)&&inventory.itemDefinition(1)==secondInventory.itemDefinition(1)&&
          inventory.itemDefinition(1)==candidate.itemDefinition(1),"Inventory catalog was decoded again");
    check(content.interfaceAssets()==content.interfaceAssets()&&content.interfaceAssets(),
          "Content did not retain the shared interface assets");
    auto unchanged=[&](auto action,R expected){const auto before=inventory.snapshot();const auto cash=gold;
        check(action()==expected,"Unexpected transaction failure reason");check(inventory.snapshot()==before&&gold==cash,"Failed transaction changed inventory or gold");};
    installInventorySlots(inventory,{{128,{1,3}}});
    check(inventory.transact({{1,1},{1,2}},{{2,100}},-25,gold)==R::Success,"Batch transaction failed");
    check(inventory.quantity(1)==0&&inventory.quantity(2)==100&&gold==75,"Batch totals or price incorrect");
    unchanged([&]{return inventory.transact({{2,101}},{{3,1}},0,gold);},R::MissingItems);
    unchanged([&]{return inventory.transact({},{{3,1}},-76,gold);},R::InsufficientGold);
    unchanged([&]{return inventory.transact({},{{0,1}},0,gold);},R::InvalidItem);
    unchanged([&]{return inventory.transact({},{{1,0}},0,gold);},R::InvalidQuantity);
    unchanged([&]{return inventory.transact({},{{1,std::numeric_limits<unsigned>::max()},{1,2}},0,gold);},R::InvalidQuantity);
    unchanged([&]{return inventory.transact({},{{1,1}},std::numeric_limits<int64_t>::max(),gold);},R::GoldLimit);
    unchanged([&]{return inventory.transact({},{{1,1}},std::numeric_limits<int64_t>::min(),gold);},R::InsufficientGold);
    fillInventorySlots(inventory,1,99);
    unchanged([&]{return inventory.transact({},{{2,1}},0,gold);},R::Full);
    check(inventory.transact({{1,99}},{{2,99}},0,gold)==R::Success,"Consumed materials did not free space");
    check(inventory.transact({{2,99}},{{2,99}},0,gold)==R::Success,"Same input/product identity failed");
    // Isolated extended item definition checks full identity preservation.
    installInventorySlots(inventory,{{253,{410,2}},{125,{257,7}}});
    const auto before=inventory.snapshot();
    const auto a=inventory.reserve(253),b=inventory.reserve(253);check(a&&b,"Inventory reservation failed");
    unchanged([&]{return inventory.transact({},{{1,1}},0,gold);},R::Reserved);
    check(!inventory.sort()&&inventory.removeForSale(inventory.referenceAt(253),1)==R::Reserved,"Reserved inventory was tradable");
    inventory.release(*a);inventory.release(*b);check(inventory.snapshot()==before,"Extended item refund corrupted identity");
    rejects([&]{inventory.release(*a);});
    const auto c=inventory.reserve(253),d=inventory.reserve(253);inventory.spend(*c);inventory.release(*d);
    check(inventory.entryAt(253).item==410&&inventory.entryAt(253).quantity==1,"Spend/release lifecycle failed");
    const auto e=inventory.reserve(253);inventory.spend(*e);check(inventory.entryAt(253).empty(),"Consumed reservation left ghost stock");
    rejects([&]{inventory.spend(*e);});
    installInventorySlots(inventory,{{0,{2,1}},{253,{1,3}}});
    const auto entries=inventory.entries();
    check(entries.size()==254&&entries.front().slot==0&&entries.front().item==2&&entries.at(128).empty(),
          "Entry view did not preserve front, back-half and empty positions");
    const auto front=inventory.referenceAt(0),back=inventory.referenceAt(253);
    check(inventory.entry(front)&&inventory.entry(back)&&inventory.entryAt(128).empty(),"Entry references did not resolve current stock");
    check(inventory.sort()&&!inventory.entry(front)&&!inventory.entry(back),"Sorting did not invalidate the old entry reference");
    const auto current=inventory.referenceAt(0);inventory.discard(current.slot);
    check(!inventory.entry(current),"Deleted entry reference remained valid");
    for(const auto& caseData : std::vector<std::array<unsigned,3>>{{1,50,0},{5,0,40},{9,100,100}}){
        tt::OriginalInventory field(content);auto character=rules.createCharacter(1);character.hp=1;character.mp=1;
        check(field.add(caseData[0])&&field.use(0,character),"Defined field item was rejected");
        const unsigned expectedHp=std::min(1+caseData[1],unsigned(character.maxHp));
        const unsigned expectedMp=std::min(1+caseData[2],unsigned(character.maxMp));
        check(character.hp==expectedHp&&character.mp==expectedMp,"Defined field restoration used the wrong amount or maximum");
    }
    {
        tt::OriginalInventory field(content);auto character=rules.createCharacter(1);character.hp=character.maxHp;character.mp=character.maxMp;
        check(field.add(1)&&!field.use(0,character)&&field.quantity(1)==1,"Full-value field use consumed stock");
    }
    {
        tt::OriginalInventory field(content);auto character=rules.createCharacter(3,5000);
        const auto tonic=std::find_if(field.items().begin(),field.items().end(),[](const auto& item){return item.second.use.maxHp!=0;});
        check(tonic!=field.items().end(),"No permanent HP item in the field catalog");
        const auto previous=character;
        const auto bonus=tonic->second.use.maxHp;
        check(field.add(tonic->first)&&field.use(0,character)&&character.maxHp==previous.maxHp+bonus&&character.hp==previous.hp,
              "Permanent HP increase reused the 999 cap or changed current HP");
        const auto growth=rules.gainExperience(character,character.remainingXp);
        check(growth.character.maxHp==rules.createCharacter(3,5001).maxHp+bonus,"V13 growth discarded the permanent HP bonus");
    }
    tt::WorldSession world(content);tt::WorldScenarioTestAccess::originalEarlyShops(world);tt::WorldScenarioTestAccess::shop(world);tt::WorldScenarioTestAccess::rejectedShopTrades(world);tt::WorldScenarioTestAccess::battle(world);tt::WorldScenarioTestAccess::menuReorder(world);tt::WorldScenarioTestAccess::menuEquipment(world);tt::WorldScenarioTestAccess::menuFieldUse(world);tt::WorldScenarioTestAccess::menuFieldTactic(world);
    std::cout<<"PASS batch transactions, atomic failures, gold bounds, high-slot shop sales, menu reorder/cancel/reservation, base/new equipment menu entries, defined field item and tactic use, and battle reservation lifecycles (isolated fixtures)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
