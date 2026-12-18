#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
#include "inventory_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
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
namespace {
using namespace tt;
struct InventoryFixture {
    static void tap(WorldSession& world,InputAction key){world.step();world.step(key);}
    static uint64_t cash(const WorldSession& world) { return world.observe().at("gold"); }
    static Json stock(const WorldSession& world){return world.observe().at("inventory");}
    static std::unique_ptr<WorldSession> session(const Content& content,
                                                 const std::vector<std::array<unsigned, 3>>& stacks = {},
                                                 uint64_t gold = 100, bool full = false) {
        auto world=test::stableNewGameSession(content);
        auto checkpoint=test::bagFixture(world->checkpoint(),stacks);
        checkpoint.at("field")["gold"]=gold;
        if(full){
            checkpoint=test::fullBagFixture(std::move(checkpoint));
            for(const auto& row:stacks)checkpoint["inventory"]["bag"][row[0]]=Json::array({row[1],row[2]});
        }
        return WorldSession::fromCheckpoint(content,checkpoint);
    }
    static void merchant(WorldSession& world){
        std::string next;
        world.executeEventAction(tt::test::event({ { "op", "shop" }, { "shop", "shop_000" } }), next);
    }
    static void originalEarlyShops(WorldSession& world){
        const auto tap=[&](tt::InputAction button){world.step(button);world.step(tt::InputActions{});};
        const auto visit = [&](const char* node, const std::vector<unsigned>& expected) {
            world.newGame();
            for(unsigned frame=0;frame<8000&&!world.freeToMove();++frame)
                world.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
            check(world.freeToMove(),"Opening did not settle before shop fixture");
            // Start the merchant's actual continuation as an isolated fixture.
            world.startEvent({ node });
            world.step(tt::InputActions{});
            check(world.interaction().kind==WorldInteractionKind::Shop,"Merchant event did not open a shop");
            check(world.fieldInteraction().shopRows()==expected,"Early merchant stock differs from the original BIN");
            const auto before=test::inventoryQuantity(world,1);
            const auto gold=cash(world);
            tap(tt::InputAction::Confirm);
            check(world.fieldInteraction().shopItem()==1,"First original shop item was not selected");
            const auto price=world.fieldInteraction().shopPrice();
            tap(tt::InputAction::Confirm);
            tap(tt::InputAction::East);
            tap(tt::InputAction::Confirm);
            check(test::inventoryQuantity(world,1)==before+1&&cash(world)+price==gold,"Early merchant purchase did not settle");
        };
        // Original stock pointer table 0x1161a, catalogs 0 and 1.
        visit(u8"主线/楼桑村商店·铁枪货架", { 1, 12, 15, 50, 146, 114, 178, 203, 290 });
        visit(u8"主线/徐州商店·老马货架", { 1, 12, 15, 16, 337, 50, 114, 146, 147, 178, 179, 203, 242, 243, 290, 291 });
    }
    static void shop(const Content& content){
        {
            auto world = session(content, { { 0, 49, 1 } }, 9999999);
            merchant(*world);
            tap(*world, InputAction::East);
            tap(*world, InputAction::Confirm);
            const auto price = world->fieldInteraction().shopPrice();
            check(price > 0, "Equipment sale fixture needs a positive price");
            tap(*world, InputAction::Confirm);
            tap(*world, InputAction::East);
            tap(*world, InputAction::Confirm);
            check(world->bagEntry(0).empty() && cash(*world) == 9999999 + price,
                  "Equipment sale at the former gold cap did not credit the full price");
        }
        {
            auto world = session(content, { { 0, 49, 2 } }, UINT64_MAX);
            const auto price = world->merchantPrice(49, true).value();
            auto checkpoint = world->checkpoint();
            checkpoint["field"]["gold"] = UINT64_MAX - price;
            world = WorldSession::fromCheckpoint(content, checkpoint);
            const auto entry = world->merchantSaleEntry(0);
            check(world->sellToMerchant(entry, 2) == InventoryResult::GoldLimit && world->bagEntry(0).quantity == 2 &&
                      cash(*world) == UINT64_MAX - price,
                  "An overflowing sale removed equipment or changed the balance");
            check(world->sellToMerchant(entry, 1) == InventoryResult::Success && world->bagEntry(0).quantity == 1 &&
                      cash(*world) == UINT64_MAX,
                  "Sale up to the last representable coin failed");
            check(world->claimReward({ RewardKind::Cash, 0, 1 }, 1, false) == RewardClaimResult::GoldLimit &&
                      cash(*world) == UINT64_MAX,
                  "Overflowing cash reward changed the balance");
            const auto cost = world->merchantPrice(1, false).value();
            check(world->merchantPurchaseCapacity(1, true) == 99 &&
                      world->buyFromMerchant("shop_000", 1, 1) == InventoryResult::Success &&
                      cash(*world) == UINT64_MAX - cost,
                  "A large balance blocked spending or lost high bits");
        }
        for(unsigned slot:{127u,128u,253u}){
            std::vector<std::array<unsigned,3>> stacks={{slot,1,3}};
            if(slot>=128)stacks.push_back({slot&127,2,7});
            auto fixture=session(content,stacks);
            auto& world=*fixture;
            const auto before=stock(world);
            merchant(world);
            tap(world,InputAction::East);tap(world,InputAction::Confirm);
            for(unsigned row=0;row<slot;++row)tap(world,InputAction::South);
            check(world.fieldInteraction().shopState().row==slot&&
                  world.merchantSaleCapacity(world.merchantSaleEntry(slot))==3,"High shop row lost capacity");
            const auto price=world.fieldInteraction().shopPrice();
            tap(world,InputAction::Confirm);tap(world,InputAction::East);tap(world,InputAction::East);tap(world,InputAction::Confirm);
            check(world.bagEntry(slot).item==1&&world.bagEntry(slot).quantity==1,"Sale did not remove selected stock");
            check(cash(world)==100+price*2,"Sale credited wrong price");
            const auto after=stock(world);
            for(unsigned i=0;i<before.at("bag").size();++i)if(i!=slot)
                check(before.at("bag").at(i)==after.at("bag").at(i),"Sale changed another slot");
        }
    }
    static void rejectedShopTrades(const Content& content){
        const auto unchanged=[](WorldSession& world,InputAction button){
            const auto before=stock(world),party=world.party().encode();
            const auto gold=cash(world);
            tap(world,button);
            check(stock(world)==before&&world.party().encode()==party&&cash(world)==gold,
                  "Rejected or cancelled merchant trade changed state");
        };
        for(unsigned scenario=0;scenario<3;++scenario){
            auto fixture=session(content,{{0,2,scenario==2?99u:1u}},scenario==1?0:100,scenario==2);
            auto& world=*fixture;
            merchant(world);
            tap(world,InputAction::Confirm);tap(world,InputAction::Confirm);tap(world,InputAction::East);
            if(scenario==0){
                check(world.fieldInteraction().shopState().quantity==1,"Could not select one shop item");
                unchanged(world,InputAction::Cancel);
            }else{
                const auto before=stock(world),party=world.party().encode();
                const auto balance=cash(world);
                const auto expected=scenario==1?InventoryResult::InsufficientGold:InventoryResult::Full;
                check(world.fieldInteraction().shopState().quantity==0&&world.buyFromMerchant("shop_000",1,1)==expected,
                      "Invalid shop purchase was available or accepted");
                check(stock(world)==before&&world.party().encode()==party&&cash(world)==balance,
                      "Rejected purchase changed world state");
            }
        }
        for(bool stale:{false,true}){
            auto fixture = session(content, { { 0, 1, 1 }, { 1, 2, 1 } }, stale ? 100 : UINT64_MAX);
            auto& world=*fixture;
            merchant(world);
            tap(world,InputAction::East);tap(world,InputAction::Confirm);tap(world,InputAction::Confirm);tap(world,InputAction::East);
            check(world.fieldInteraction().shopState().quantity==1,"Could not select one item to sell");
            if(stale)world.discardBagEntry(1);
            unchanged(world,InputAction::Confirm);
        }
    }
    static void purchaseAcrossStacks(const Content& content) {
        auto priceProbe = session(content);
        const auto price = priceProbe->merchantPrice(1, false).value();
        const auto fullShop = [&](const std::vector<std::array<unsigned, 3>>& stacks, GoldBalance balance) {
            auto checkpoint = priceProbe->checkpoint();
            checkpoint.at("field")["gold"] = balance;
            for(auto& entry : checkpoint.at("inventory").at("bag")) entry = { 2, 99 };
            for(const auto& stack : stacks) checkpoint.at("inventory").at("bag").at(stack[0]) = { stack[1], stack[2] };
            return WorldSession::fromCheckpoint(content, checkpoint);
        };
        for(bool reverse : { false, true }) {
            auto world = fullShop({ { 0, 1, reverse ? 1u : 99u }, { 253, 1, reverse ? 99u : 1u } }, UINT64_MAX);
            const auto capacity = [&] {
                check(world->merchantPurchaseCapacity(1, false) == 98 && world->merchantPurchaseCapacity(1, true) == 98,
                      "Purchase capacity ignored a compatible stack");
            };
            capacity();
            check(world->exchangeBagEntries(0, 253), "Purchase fixture could not swap stacks");
            capacity();
            check(world->sortBag(), "Purchase fixture could not sort the bag");
            capacity();
            const auto before = stock(*world);
            check(world->buyFromMerchant("shop_000", 1, 99) == InventoryResult::Full && stock(*world) == before &&
                      cash(*world) == UINT64_MAX,
                  "Over-capacity purchase changed stock or cash");
            check(world->buyFromMerchant("shop_000", 1, 98) == InventoryResult::Success &&
                      test::inventoryQuantity(*world, 1) == 198 && cash(*world) == UINT64_MAX - 98 * price &&
                      world->merchantPurchaseCapacity(1, true) == 0,
                  "Purchase across stacked inventory did not commit the exact cost and quantity");
        }
        auto open = session(content, { { 0, 1, 99 } }, UINT64_MAX);
        Inventory inventory(content);
        inventory.restore(stock(*open));
        check(inventory.buyCapacity(1) == 253 * 99 && open->merchantPurchaseCapacity(1, true) == 99,
              "Bag capacity was confused with the single-purchase limit");
        const auto original = stock(*open);
        check(open->buyFromMerchant("shop_000", 1, 100) == InventoryResult::InvalidQuantity &&
                  stock(*open) == original && cash(*open) == UINT64_MAX,
              "Over-limit single purchase changed state");
        merchant(*open);
        tap(*open, InputAction::Confirm);
        tap(*open, InputAction::Confirm);
        for(unsigned i = 0; i < 100; ++i) tap(*open, InputAction::East);
        check(open->fieldInteraction().shopState().quantity == maximumMerchantPurchase,
              "Quantity selector disagreed with the single-purchase limit");
        tap(*open, InputAction::Confirm);
        check(test::inventoryQuantity(*open, 1) == 198 && cash(*open) == UINT64_MAX - 99 * price,
              "Quantity selector did not deliver all available stock into an empty slot");
        auto limited = fullShop({ { 253, 1, 97 } }, price);
        const auto limitedStock = stock(*limited);
        check(limited->merchantPurchaseCapacity(1, false) == 2 && limited->merchantPurchaseCapacity(1, true) == 1 &&
                  limited->buyFromMerchant("shop_000", 1, 2) == InventoryResult::InsufficientGold &&
                  stock(*limited) == limitedStock && cash(*limited) == price,
              "Funds limit did not constrain a partial stack atomically");
        check(limited->buyFromMerchant("shop_000", 1, 1) == InventoryResult::Success &&
                  limited->bagEntry(253).quantity == 98 && cash(*limited) == 0,
              "Affordable purchase did not reach the last partial stack");
    }
    static void battle(const Content& content){
        auto fixture=test::stableNewGameSession(content);
        auto party=fixture->party();
        for(CharacterId id:{2u,3u}){
            party.recruit(id);
            party.replaceRecord(id,party.characterAtLevel(id,5000));
        }
        CombatRules rules(content.combatCatalog());
        Inventory inventory(content);
        BattleSession battle(content);
        auto start=[&](bool enemyFirst){
            battle.reset();
            std::vector<BattleParticipant> participants;
            for(unsigned slot=0;slot<4;++slot){
                const auto id=party.snapshot().formation[slot];
                if(id)participants.push_back({party.character(id),slot,party.isRear(id)});
            }
            BattlePrepared prepared;
            prepared.setup=rules.prepareBattle(512,tt::FormationBattle{0},participants,prepared.random);
            for(unsigned slot=0;slot<8;++slot)prepared.setup.clock.pause(slot);
            if(enemyFirst){
                prepared.setup.clock.markReady(4);
                prepared.setup.clock.markReady(0);
            }
            else for(unsigned slot=0;slot<prepared.setup.clock.allyCount;++slot)prepared.setup.clock.markReady(slot);
            battle.beginPrepared(party,prepared,&inventory);
            while(battle.runtime().phase==BattlePhase::Opening)battle.step();
        };
        for(unsigned slot:{127u,128u,253u}){
            if(slot>=128)installInventorySlots(inventory,{{slot,{1,2}},{slot&127,{2,7}}});
            else installInventorySlots(inventory,{{slot,{1,2}}});
            const auto reference=inventory.referenceAt(slot);
            const auto before=inventory.snapshot();start(false);
            check(battle.commandItem(0,0,reference)&&!battle.commandItem(1,0,reference),
                  "Stale shared item reservation accepted");
            battle.reset();
            start(false);
            const auto refreshed=inventory.referenceAt(slot);
            check(battle.commandItem(0,0,refreshed),"First refreshed item reservation failed");
            const auto shared=inventory.referenceAt(slot);
            check(battle.commandItem(1,0,shared),"Shared item reservations failed");
            battle.reset();
            check(inventory.snapshot()==before,"Battle refund changed identity, slot or quantity");
        }
        // Deferred menu command rejected after actor falls: release exactly once.
        installInventorySlots(inventory,{{253,{1,1}}});
        party.setFormation({1,0,0,0,0,0,0,0});
        auto injured=party.character(1);injured.hp=1;party.replaceRecord(1,injured);
        start(true);
        const auto before=inventory.snapshot();
        const auto deferred=inventory.referenceAt(253);
        check(battle.commandItem(0,0,deferred,true),"Deferred item command failed");
        for(unsigned frame=0;frame<3000&&!battle.runtime().state.units[0].down();++frame)battle.step();
        check(battle.runtime().state.units[0].down(),"Enemy fixture did not fell the deferred item actor");
        battle.finishMenuCommand();battle.reset();
        check(inventory.snapshot()==before,"KO during menu close lost reserved item");
        party.setFormation({1,2,3,0,0,0,0,0});
        auto restored=party.character(1);restored.hp=restored.maxHp;party.replaceRecord(1,restored);
        start(false);
        check(battle.commandItem(0,0,inventory.referenceAt(253)),"Reset reservation failed");
        battle.reset();check(inventory.snapshot()==before,"Session reset lost reserved item");
    }
    static void menuReorder(const Content& content){
        auto fixture=session(content,{{0,2,1},{1,1,1},{253,3,1}});
        auto& world=*fixture;
        tap(world,InputAction::Menu);
        tap(world,InputAction::Confirm);tap(world,InputAction::Confirm);tap(world,InputAction::Confirm);
        check(world.fieldInteraction().menuState().page==MenuPage::Items&&world.fieldInteraction().menuState().stage==MenuStage::List,
              "Formal item menu did not open");
        const auto original=stock(world);
        tap(world,InputAction::Confirm);tap(world,InputAction::Cancel);
        check(stock(world)==original,"Cancelled reorder changed inventory");
        tap(world,InputAction::Confirm);tap(world,InputAction::East);tap(world,InputAction::Confirm);
        check(world.bagEntry(0).item==1&&world.bagEntry(1).item==2,"Formal item menu failed to reorder entries");

        Inventory inventory(content);
        inventory.restore(stock(world));
        const auto reserved=inventory.reserve(0);
        check(reserved&&reserved->item==1,"Reserved reorder source was not current stock");
        const auto reservedState=inventory.snapshot();
        check(!inventory.exchange(inventory.referenceAt(0),inventory.referenceAt(1))&&inventory.snapshot()==reservedState,
              "Reserved entry could still be reordered");
        inventory.release(*reserved);
    }
    static void menuEquipment(const Content& content){
        auto world=session(content,{{0,369,1},{1,177,1},{2,351,1}});
        const auto press=[&](InputAction button){tap(*world,button);};
        const auto open=[&]{
            press(InputAction::Menu);
            press(InputAction::South);press(InputAction::South);press(InputAction::Confirm);press(InputAction::Confirm);
        };
        open();
        press(InputAction::East);press(InputAction::Confirm);
        check(world->fieldInteraction().menuState().page==MenuPage::Equipment&&
              world->fieldInteraction().menuState().stage==MenuStage::List&&
              world->fieldInteraction().menuState().field==1,"New equipment did not reach its menu list");
        world->render();
        press(InputAction::Confirm);
        check(world->party().character(1).equipment.at(1)==369,"New equipment menu entry did not equip");
        press(InputAction::Confirm);press(InputAction::Confirm);
        world->render();
        check(world->party().character(1).equipment.at(1)==177,"Base equipment was not displayed and equipped after replacement");
        press(InputAction::South);press(InputAction::East);press(InputAction::Confirm);press(InputAction::Confirm);
        check(world->party().character(1).equipment.at(4)==351,"Mount could not be equipped through the menu");
        world=WorldSession::fromCheckpoint(content,test::fullBagFixture(world->checkpoint()));
        open();
        press(InputAction::South);press(InputAction::South);
        const auto before=stock(*world),party=world->party().encode();
        press(InputAction::Confirm);press(InputAction::Cancel);
        check(stock(*world)==before&&world->party().encode()==party,"Cancelled unequip changed state");
        press(InputAction::Confirm);press(InputAction::Confirm);
        check(stock(*world)==before&&world->party().encode()==party,"Full bag accepted unequip");
        world->discardBagEntry(0);
        Inventory inventory(content);
        inventory.restore(stock(*world));
        const auto reservation=inventory.reserve(1);
        check(bool(reservation),"Could not prepare reserved inventory");
        const auto reservedStock=inventory.snapshot();
        auto roster=world->party();
        check(!roster.changeEquipment(inventory, 1, tt::EquipmentSlot::Accessory1, std::nullopt) &&
                  inventory.snapshot() == reservedStock && roster.encode() == party,
              "Reserved inventory accepted unequip");
        inventory.release(*reservation);
        press(InputAction::Confirm);press(InputAction::Confirm);
        check(!world->party().character(1).equipment.at(4)&&test::inventoryQuantity(*world,351)==1,
              "Unequip did not return the mount");
        for(unsigned cancel=0;cancel<5&&world->fieldInteraction().active();++cancel)press(InputAction::Cancel);
        check(!world->fieldInteraction().active(),"Equipment menu did not close");
    }
    static void menuFieldTactic(const Content& content, unsigned skill = 1, bool available = true) {
        auto fixture=session(content);auto& world=*fixture;
        auto party=world.party();
        auto caster=world.party().character(1);
        caster.hp=1;
        caster.mp=caster.maxMp;
        // Isolated fixture for the field skill path, independent of story rewards.
        caster.tactics.fill(0);
        caster.tactics[0] = skill;
        party.replaceRecord(caster.id,caster);
        world.commitParty(party.snapshot());
        const auto stock=InventoryFixture::stock(world);
        tap(world,InputAction::Menu);
        const auto press=[&](InputAction button){tap(world,button);};
        press(tt::InputAction::South);press(tt::InputAction::Confirm);press(tt::InputAction::Confirm);press(tt::InputAction::Confirm);
        check(world.fieldInteraction().menuState().page==MenuPage::Tactics&&
              world.fieldInteraction().menuState().stage==MenuStage::List,"Tactic menu did not open its list");
        press(tt::InputAction::Confirm);press(tt::InputAction::Confirm);
        if(!available) {
            check(world.fieldInteraction().menuState().stage == MenuStage::List &&
                      world.party().character(caster.id).hp == caster.hp &&
                      world.party().character(caster.id).mp == caster.mp && InventoryFixture::stock(world) == stock,
                  "Low-numbered non-healing tactic became available in the field");
            return;
        }
        check(world.fieldInteraction().menuState().stage==MenuStage::Recipient,"Available field skill did not open targeting");
        press(tt::InputAction::Confirm);
        const auto& after=world.party().character(caster.id);
        check(after.hp==std::min(after.maxHp,1u+50u+caster.intelligence)&&after.mp+5==caster.mp,
              "Menu field tactic did not settle healing and MP");
        check(InventoryFixture::stock(world)==stock,"Field tactic altered the bag");
    }
    static void tacticsAcrossEmptySeats(const Content& content) {
        for(unsigned seat : { 2u, 3u }) {
            auto world = session(content);
            auto party = world->party();
            party.recruit(2);
            party.exchange(1, seat);
            auto caster = party.characterAtLevel(1, 30);
            caster.tactics.fill(0);
            caster.tactics[0] = 4;
            caster.tactics[1] = 1;
            caster.hp = 1;
            caster.mp = caster.maxMp;
            party.replaceRecord(1, caster);
            auto target = party.character(2);
            target.hp = 1;
            target.tactics.fill(0);
            party.replaceRecord(2, target);
            world->commitParty(party.snapshot());
            const auto press = [&](InputAction button) { tap(*world, button); };
            press(InputAction::Menu);
            press(InputAction::South);
            press(InputAction::Confirm);
            press(InputAction::Confirm);
            press(InputAction::Confirm);
            press(InputAction::Confirm);
            press(InputAction::Confirm);
            check(world->fieldInteraction().menuState().stage == MenuStage::Recipient,
                  "Group tactic did not reach targeting with an empty seat");
            const Inventory inventory(content);
            const auto* effect = inventory.fieldTactic(4);
            check(effect && caster.mp >= effect->mpCost, "Group tactic fixture lacks sufficient MP");
            const auto recovery = tacticHealingAmounts(caster.intelligence, 0, effect->hp, 100, 2).perTarget;
            press(InputAction::Confirm);
            const auto after = world->party().character(1);
            check(after.hp == std::min(caster.maxHp, 1 + recovery) &&
                      world->party().character(2).hp == std::min(target.maxHp, 1 + recovery) &&
                      after.mp == caster.mp - effect->mpCost && world->party().character(2).mp == target.mp,
                  "Group tactic skipped a member beyond an empty seat or charged MP twice");
            press(InputAction::Cancel);
            press(InputAction::Cancel);
            press(InputAction::South);
            press(InputAction::Confirm);
            press(InputAction::East);
            press(InputAction::Confirm);
            check(world->fieldInteraction().menuState().stage == MenuStage::Transfer,
                  "Tactic transfer menu did not open");
            press(InputAction::South);
            check(world->fieldInteraction().menuState().recipient == 0, "Transfer menu selected an empty seat");
            press(InputAction::Confirm);
            check(world->party().character(1).tactics[1] == 0 && world->party().character(2).tactics[0] == 1 &&
                      world->party().snapshot().formation[seat] == 2 && world->party().character(1).mp == after.mp,
                  "Shown transfer recipient did not receive the tactic in the original formation");
        }
    }
    static void tacticCapacity(const Content& content) {
        auto world = session(content);
        auto roster = world->party();
        roster.recruit(2);
        auto sender = roster.character(1);
        sender.tactics.fill(0);
        sender.tactics[0] = 1;
        roster.replaceRecord(1, sender);
        auto target = roster.character(2);
        target.tactics.fill(0);
        target.tactics.back() = 1;
        const auto setTarget = [&] {
            roster.replaceRecord(2, target);
            world->commitParty(roster.snapshot());
        };
        setTarget();
        auto before = world->party().encode();
        check(world->transferTactic(1, 0, 2) == TacticTransferResult::AlreadyKnown && world->party().encode() == before,
              "Transfer duplicated a tactic present only in the last slot");
        target.tactics.fill(2);
        setTarget();
        before = world->party().encode();
        check(world->transferTactic(1, 0, 2) == TacticTransferResult::Full && world->party().encode() == before,
              "Full tactic list changed either recipient or sender");
        target.tactics.back() = 0;
        setTarget();
        check(world->transferTactic(1, 0, 2) == TacticTransferResult::Moved &&
                  world->party().character(2).tactics.back() == 1 && world->party().character(1).tactics[0] == 0,
              "Final available tactic slot did not receive the transfer");
        auto restored = WorldSession::fromCheckpoint(content, world->checkpoint());
        check(restored->party().character(2).tactics.back() == 1, "Final tactic slot did not survive checkpoint load");
    }
    static constexpr unsigned highFieldTactic = 200, lowBattleTactic = 2;
    static fs::path fieldTacticBundle(const fs::path& source, const fs::path& output) {
        auto skills = ResourceBundle(source).json("skills.json");
        auto& rows = skills.at("skills");
        const auto skill = [&](unsigned id) -> Json& {
            const auto found =
                std::find_if(rows.begin(), rows.end(), [&](const Json& row) { return row.at("id") == id; });
            if(found == rows.end()) throw std::runtime_error("Field tactic fixture lacks a source skill");
            return *found;
        };
        auto field = skill(1);
        field["id"] = highFieldTactic;
        auto battle = skill(6);
        check(battle.at("category") != "field_heal", "Low-numbered fixture must be a non-healing tactic");
        battle["id"] = lowBattleTactic;
        skill(lowBattleTactic) = std::move(battle);
        rows.push_back(std::move(field));
        return test::sourceFixtureBundle(
            source, output, { { "schema", 2 }, { "resources", { { "skills.json", std::move(skills) } } } });
    }
    // Group-use fixture: no shipped item restores the whole party, so an isolated bundle adds one
    // (转生金丹 restored to every member, on the map only) to reach the recipient step of the item menu.
    static constexpr unsigned groupItem=60000;
    static fs::path groupBundle(const fs::path& source,const fs::path& output){
        Json fixture=Json::object();fixture["schema"]=2;
        auto items=ResourceBundle(source).json("items.json");
        auto& rows=items.at("items");
        const auto base=std::find_if(rows.begin(),rows.end(),[](const Json& row){return row.at("id")==10;});
        check(base!=rows.end(),"Group-use fixture lacks 转生金丹");
        Json row=*base;row["id"]=groupItem;row.at("use")["all_targets"]=true;row.at("use")["battle"]=false;
        rows.push_back(row);
        fixture["resources"]["items.json"]=items;
        auto economy = ResourceBundle(source).json("economy.json");
        for(const auto& recipe : economy.at("recipes"))
            check(recipe.at("id") != "probe-same-material" && recipe.at("id") != "probe-material-order",
                  "Production recipe reused a fixture identity");
        const auto recipe = [](const char* id, unsigned second) {
            return Json{ { "id", id },
                         { "product", { { "item", 178 }, { "quantity", 1 } } },
                         { "materials", Json::array({ { { "item", 177 }, { "quantity", 1 } },
                                                      { { "item", second }, { "quantity", 1 } } }) },
                         { "gold", 40 } };
        };
        economy["recipes"].push_back(recipe("probe-same-material", 177));
        economy["recipes"].push_back(recipe("probe-material-order", 179));
        fixture["resources"]["economy.json"] = std::move(economy);
        return test::sourceFixtureBundle(source,output,fixture);
    }
    static void forgeMaterialCounts(const Content& content) {
        const auto selectForge = [](WorldSession& world) {
            merchant(world);
            tap(world, InputAction::East);
            tap(world, InputAction::East);
            tap(world, InputAction::Confirm);
            tap(world, InputAction::Confirm);
            tap(world, InputAction::Confirm);
        };
        auto one = session(content, { { 0, 177, 1 } });
        const auto before = stock(*one);
        selectForge(*one);
        const auto& firstState = one->fieldInteraction().shopState();
        check(firstState.stage == ShopStage::CraftSecond && firstState.firstMaterial == 177 &&
                  one->craftingMaterials(177).empty() &&
                  one->craftAtMerchant(177, 177) == InventoryResult::MissingItems && stock(*one) == before &&
                  cash(*one) == 100,
              "A single copy could serve as both forge materials");
        auto two = session(content, { { 0, 177, 1 }, { 253, 177, 1 } });
        selectForge(*two);
        tap(*two, InputAction::Confirm);
        const auto same = two->shopPresentation();
        check(same.state.stage == ShopStage::CraftConfirm && same.recipe && same.recipe->id == "probe-same-material" &&
                  same.recipeProduct && same.recipeProduct->id == 178 &&
                  same.secondQuantities == std::vector<unsigned>{ 2 },
              "Forge confirmation did not preview a repeated material across two stacks");
        tap(*two, InputAction::Confirm);
        check(test::inventoryQuantity(*two, 177) == 0 && test::inventoryQuantity(*two, 178) == 1 && cash(*two) == 60,
              "Repeated material craft did not consume exactly two copies");
        for(bool reverse : { false, true }) {
            auto world = session(content, { { 0, reverse ? 179u : 177u, 2 }, { 1, reverse ? 177u : 179u, 2 } });
            selectForge(*world);
            tap(*world, InputAction::South);
            tap(*world, InputAction::Confirm);
            const auto preview = world->shopPresentation();
            check(preview.state.stage == ShopStage::CraftConfirm && preview.recipe &&
                      preview.recipe->id == "probe-material-order" && preview.recipeProduct &&
                      preview.recipeProduct->id == 178 && preview.recipe->gold == 40,
                  "Reversed materials selected a different forge preview");
            tap(*world, InputAction::Confirm);
            check(test::inventoryQuantity(*world, 177) == 1 && test::inventoryQuantity(*world, 179) == 1 &&
                      test::inventoryQuantity(*world, 178) == 1 && cash(*world) == 60,
                  "Forge order changed material or gold settlement");
        }
    }
    // Silver tiers: a single-unit stack upgrades in place inside a full bag,
    // inheritance is atomic, and forging never consumes tiered equipment.
    static void equipmentTiers(const Content& content) {
        using R = InventoryResult;
        const auto& economy = content.economy();
        const auto bagTarget = [](InventoryEntryReference entry) {
            EquipmentUpgradeTarget target;
            target.bagEntry = entry;
            return target;
        };
        {
            Inventory inventory(content);
            fillInventorySlots(inventory, 1, 99);
            test::overlayInventorySlots(
                inventory, { { 7, { 50, 1 } }, { 8, { 10050, 1 } }, { 9, { 351, 1 } }, { 10, { 178, 2 } } });
            const auto stale = bagTarget(inventory.referenceAt(7));
            uint64_t gold = 100000;
            const auto firstResult = economy.upgradeEquipment(bagTarget(inventory.referenceAt(7)), inventory, gold);
            check(firstResult == R::Success && inventory.entryAt(7).item == 1050 &&
                      inventory.entryAt(7).quantity == 1 && gold == 100000 - 44 && inventory.quantity(1) == 250 * 99,
                  "A single-unit stack did not upgrade in place inside a full bag");
            const auto before = inventory.snapshot();
            check(economy.upgradeEquipment(stale, inventory, gold) == R::MissingItems &&
                      inventory.snapshot() == before && gold == 100000 - 44,
                  "A stale bag reference was still accepted");
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(8)), inventory, gold) ==
                          R::InvalidQuantity &&
                      inventory.snapshot() == before && gold == 100000 - 44,
                  "A +10 item was upgraded past the cap");
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(9)), inventory, gold) == R::InvalidItem &&
                      inventory.snapshot() == before && gold == 100000 - 44,
                  "An accessory was upgraded");
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(10)), inventory, gold) == R::Full &&
                      inventory.snapshot() == before && gold == 100000 - 44,
                  "A multi-unit stack produced a new stack inside a full bag");
            gold = 87;
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(7)), inventory, gold) ==
                          R::InsufficientGold &&
                      inventory.snapshot() == before && gold == 87,
                  "An unaffordable step changed stock or cash");
            const auto reservation = inventory.reserve(7);
            check(bool(reservation), "Could not reserve the tiered stack");
            const auto reserved = inventory.snapshot();
            gold = 100000;
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(7)), inventory, gold) == R::Reserved &&
                      inventory.snapshot() == reserved && gold == 100000,
                  "A reserved stack was upgraded");
            inventory.release(*reservation);
            check(economy.upgradeEquipment(bagTarget(inventory.referenceAt(7)), inventory, gold) == R::Success &&
                      inventory.entryAt(7).item == 2050 && gold == 100000 - 88,
                  "A reserved release did not restore upgrading");
        }
        {
            Inventory inventory(content);
            installInventorySlots(inventory,
                                  { { 0, { 50, 1 } }, { 1, { 3050, 1 } }, { 2, { 178, 1 } }, { 3, { 10137, 1 } } });
            const auto target = bagTarget(inventory.referenceAt(0));
            const auto before = inventory.snapshot();
            uint64_t gold = 100000;
            check(economy.quoteUpgrade(target, inventory, nullptr)->netGold == 44 &&
                      economy.quoteUpgrade(target, inventory, nullptr, 0, 3)->netGold == 293 &&
                      economy.quoteUpgrade(target, inventory, nullptr, 3050, 3)->credit == 205 &&
                      economy.quoteUpgrade(target, inventory, nullptr, 3050, 3)->netGold == 88 &&
                      !economy.quoteUpgrade(target, inventory, nullptr, 3050, 4).has_value() &&
                      economy.coveredTier(target, inventory, nullptr, 3050) == 2 &&
                      economy.idleUpgrades(inventory, target) == std::vector<unsigned>{ 10137, 3050 },
                  "The upgrade quote, inheritance credit or idle ranking left its integer formula");
            uint64_t shortGold = 87;
            check(economy.inheritUpgrade(target, 3050, 3, inventory, shortGold) == R::InsufficientGold &&
                      inventory.snapshot() == before && gold == 100000,
                  "An unaffordable inheritance changed state");
            check(economy.inheritUpgrade(target, 50, 3, inventory, gold) == R::InvalidItem &&
                      inventory.snapshot() == before && gold == 100000,
                  "An untiered donor was accepted");
            check(economy.inheritUpgrade(target, 2050, 2, inventory, gold) == R::MissingItems &&
                      inventory.snapshot() == before && gold == 100000,
                  "A donor outside the bag was accepted");
            check(economy.inheritUpgrade(bagTarget(inventory.referenceAt(1)), 10137, 3, inventory, gold) ==
                          R::InvalidQuantity &&
                      inventory.snapshot() == before && gold == 100000,
                  "A destination tier at or below the current tier was accepted");
            check(economy.inheritUpgrade(target, 3050, 4, inventory, gold) == R::InvalidQuantity &&
                      inventory.snapshot() == before && gold == 100000,
                  "Inheritance exceeded the donor tier");
            check(economy.inheritUpgrade(target, 3050, 11, inventory, gold) == R::InvalidQuantity &&
                      inventory.snapshot() == before && gold == 100000,
                  "A destination tier above +10 was accepted");
            check(economy.inheritUpgrade(target, 3050, 3, inventory, gold) == R::Success &&
                      inventory.entryAt(0).item == 3050 && inventory.entryAt(0).quantity == 1 &&
                      inventory.entryAt(1).empty() && inventory.entryAt(2).item == 178 && gold == 100000 - 88,
                  "Inheritance did not consume the donor, retier the target in place and charge the net");
            // High-to-low iron rule: equal or lower-tier donors are rejected even with two copies.
            Inventory equalTier(content);
            installInventorySlots(equalTier, { { 0, { 2050, 2 } }, { 1, { 1050, 1 } } });
            const auto eqTarget = bagTarget(equalTier.referenceAt(0));
            const auto eqBefore = equalTier.snapshot();
            gold = 100000;
            check(economy.idleUpgrades(equalTier, eqTarget).empty() &&
                      economy.inheritUpgrade(eqTarget, 2050, 3, equalTier, gold) == R::InvalidQuantity &&
                      economy.inheritUpgrade(eqTarget, 1050, 3, equalTier, gold) == R::InvalidQuantity &&
                      equalTier.snapshot() == eqBefore && gold == 100000,
                  "An equal-tier or lower-tier donor was allowed to feed a higher-tier target");
            Inventory overflow(content);
            installInventorySlots(overflow, { { 0, { 50, 1 } }, { 1, { 10137, 1 } } });
            const auto overflowBefore = overflow.snapshot();
            gold = 777;
            check(economy.inheritUpgrade(bagTarget(overflow.referenceAt(0)), 10137, 5, overflow, gold) == R::Success &&
                      overflow.snapshot() != overflowBefore && overflow.entryAt(0).item == 5050 &&
                      overflow.entryAt(1).empty() && gold == 777,
                  "An overflowing credit paid cash back or left the target untiered");
        }
        {
            Inventory inventory(content);
            installInventorySlots(inventory, { { 0, { 1050, 1 } }, { 1, { 178, 1 } } });
            const auto before = inventory.snapshot();
            uint64_t gold = 100;
            check(economy.selectableMaterials(inventory) == std::vector<unsigned>{ 178 } &&
                      economy.recipeForPair(1050, 178) == nullptr,
                  "Tiered equipment leaked into the forge material list");
            check(economy.craftPair(1050, 178, inventory, gold) == R::InvalidItem &&
                      economy.craftPair(178, 1050, inventory, gold) == R::InvalidItem &&
                      inventory.snapshot() == before && gold == 100,
                  "Fallback forging consumed tiered equipment");
            check(economy.craftPair(50, 178, inventory, gold) == R::MissingItems && inventory.snapshot() == before &&
                      gold == 100,
                  "A base identity was treated as a tiered one");
            installInventorySlots(inventory, { { 0, { 50, 1 } }, { 1, { 178, 1 } } });
            check(economy.selectableMaterials(inventory) == std::vector<unsigned>{ 50, 178 } &&
                      economy.craftPair(50, 178, inventory, gold) == R::Success && inventory.quantity(12) == 2 &&
                      gold == 100,
                  "Base equipment no longer forges");
        }
    }
    static void keySlotCapacity(const Content& content) {
        auto world = session(content);
        auto checkpoint = world->checkpoint();
        auto& keys = checkpoint.at("inventory").at("keys");
        check(keys.size() == 36, "Key save shape changed");
        for(auto& entry : keys) entry = 1;
        keys.back() = 0;
        world = WorldSession::fromCheckpoint(content, checkpoint);
        const Reward key{ RewardKind::Key, 9, 0 };
        check(world->claimReward(key, 0, false) == RewardClaimResult::Granted, "Last key slot rejected a valid reward");
        const auto last = world->checkpoint();
        check(last.at("inventory").at("keys").back() == 9 &&
                  world->claimReward(key, 0, false) == RewardClaimResult::KeySlotsFull &&
                  world->checkpoint().at("inventory") == last.at("inventory"),
              "Full key slots swallowed another reward or changed stock");
        auto withHole = last;
        withHole.at("inventory").at("keys").at(8) = 0;
        world = WorldSession::fromCheckpoint(content, withHole);
        check(world->claimReward(key, 0, false) == RewardClaimResult::Granted &&
                  world->checkpoint().at("inventory").at("keys").at(8) == 9,
              "Restored key slots lost the first available hole");
        Inventory inventory(content);
        const auto empty = inventory.snapshot();
        for(unsigned id : { 0u, 10u, 255u }) rejects([&] { inventory.addKey(id); });
        check(inventory.snapshot() == empty, "A key without a reward-table identity was inserted");
    }
    static void equipmentSlotCapacity(const Content& content) {
        auto world = session(content, { { 0, 351, 2 } });
        check(world->equipFromBag(1, EquipmentSlot::Accessory2, world->bagEntry(0)),
              "Sixth equipment slot rejected a valid accessory");
        const auto saved = world->checkpoint();
        check(world->party().character(1).equipment.back() == 351 && world->bagEntry(0).quantity == 1,
              "Sixth equipment slot did not consume exactly one item");
        check(!world->equipFromBag(1, static_cast<EquipmentSlot>(6), world->bagEntry(0)) &&
                  world->checkpoint() == saved,
              "A seventh equipment slot changed stock or the character");
        world = WorldSession::fromCheckpoint(content, saved);
        check(world->party().character(1).equipment.back() == 351 && world->bagEntry(0).quantity == 1,
              "Sixth equipment slot did not survive checkpoint load");
        for(const char* field : { "equipment", "tactics" }) {
            auto invalid = saved;
            invalid.at("party").at("records").at(0).at(field).push_back(0);
            bool rejected = false;
            try {
                WorldSession::fromCheckpoint(content, invalid);
            } catch(const std::exception&) { rejected = true; }
            check(rejected, "Checkpoint accepted an extra equipment or tactic slot");
        }
    }
    static void menuFieldUse(const Content& content){
        auto fixture=session(content,{{0,groupItem,1}});auto& world=*fixture;
        auto party=world.party();party.recruit(2);
        for(const unsigned id:{1u,2u}){
            auto record=party.character(id);record.hp=1;record.mp=1;party.replaceRecord(id,record);
        }
        world.commitParty(party.snapshot());
        tap(world,InputAction::Menu);
        const auto press=[&](InputAction button){tap(world,button);};
        press(tt::InputAction::Confirm);
        press(tt::InputAction::Confirm);
        press(tt::InputAction::Confirm);
        press(tt::InputAction::Confirm);
        press(tt::InputAction::Confirm);
        check(world.fieldInteraction().menuState().page==MenuPage::Items&&world.fieldInteraction().menuState().stage==MenuStage::Recipient,
              "Defined group item did not open recipient mode");
        press(tt::InputAction::Cancel);
        check(world.fieldInteraction().menuState().stage==MenuStage::List&&test::inventoryQuantity(world,groupItem)==1
              &&world.party().character(1).hp==1&&world.party().character(2).mp==1,"Cancelled field use consumed stock or changed party");
        press(tt::InputAction::Confirm);press(tt::InputAction::Confirm);press(tt::InputAction::Confirm);
        const auto restored=[&](unsigned id){
            const auto& character=world.party().character(id);
            return character.hp==std::min(301u,unsigned(character.maxHp))&&character.mp==std::min(301u,unsigned(character.maxMp));
        };
        if(test::inventoryQuantity(world,groupItem)!=0||!restored(1)||!restored(2)){
            const auto& first=world.party().character(1);const auto& second=world.party().character(2);
            throw std::runtime_error("Defined group restoration used wrong targets or amounts: stock="+std::to_string(test::inventoryQuantity(world,groupItem))
                +" first="+std::to_string(first.hp)+"/"+std::to_string(first.maxHp)+","+std::to_string(first.mp)+"/"+std::to_string(first.maxMp)
                +" second="+std::to_string(second.hp)+"/"+std::to_string(second.maxHp)+","+std::to_string(second.mp)+"/"+std::to_string(second.maxMp));
        }
        press(tt::InputAction::Cancel);
        press(tt::InputAction::Cancel);
        press(tt::InputAction::Cancel);
    }
    static void menuItemFilters(const Content& content) {
        auto fixture = session(content, { { 0, 1, 2 }, { 1, 49, 1 }, { 2, 351, 1 } });
        auto& world = *fixture;
        check(world.claimReward({ RewardKind::Key, 1, 1 }, 0, false) == RewardClaimResult::Granted,
              "Key item reward could not be added for filter test");
        check(world.filteredBagEntries(ItemFilter::All).size() == 254, "All filter must expose full 254 bag slots");
        check(world.filteredBagEntries(ItemFilter::Consumable).size() == 1 &&
                  world.filteredBagEntries(ItemFilter::Consumable).front().item == 1,
              "Consumable filter did not match only consumables");
        check(world.filteredBagEntries(ItemFilter::Weapon).size() == 1 &&
                  world.filteredBagEntries(ItemFilter::Weapon).front().item == 49,
              "Weapon filter did not match only weapons");
        check(world.filteredBagEntries(ItemFilter::Armor).size() == 1 &&
                  world.filteredBagEntries(ItemFilter::Armor).front().item == 351,
              "Armor filter did not match only armor/accessories");
        check(world.filteredBagEntries(ItemFilter::Key).empty(), "Key filter must not list normal bag items");

        tap(world, InputAction::Menu);
        tap(world, InputAction::Confirm); // Enter Items (Overview)
        tap(world, InputAction::Confirm); // Enter Filter bar
        check(world.fieldInteraction().menuState().stage == MenuStage::Filter &&
                  world.fieldInteraction().menuState().itemFilter == ItemFilter::All,
              "Items action did not enter Filter stage at All");
        tap(world, InputAction::East); // Consumable
        check(world.fieldInteraction().menuState().itemFilter == ItemFilter::Consumable,
              "East did not advance filter to Consumable");
        tap(world, InputAction::Confirm); // Enter List (compact)
        check(world.fieldInteraction().menuState().stage == MenuStage::List,
              "Confirm on non-empty Consumable filter did not enter List");
        tap(world, InputAction::Confirm); // Direct use (no swap in filtered view)
        check(world.fieldInteraction().menuState().stage == MenuStage::Recipient,
              "Confirm on Consumable entry did not directly open Recipient stage");
        tap(world, InputAction::Cancel); // Back to List
        tap(world, InputAction::Cancel); // Back to Filter
        check(world.fieldInteraction().menuState().stage == MenuStage::Filter,
              "Cancel from List did not return to Filter stage");
        tap(world, InputAction::East); // Weapon
        tap(world, InputAction::East); // Armor
        tap(world, InputAction::East); // Key
        check(world.fieldInteraction().menuState().itemFilter == ItemFilter::Key, "Filter did not reach Key category");
        tap(world, InputAction::Confirm); // Enter Key list
        check(world.fieldInteraction().menuState().stage == MenuStage::List,
              "Key filter with key item did not open read-only List");
        tap(world, InputAction::Confirm); // Read-only reject
        check(world.fieldInteraction().menuState().stage == MenuStage::List,
              "Confirm on key item must stay in read-only List");
    }
};
}
int main(int argc,char** argv){try{
    check(argc==3,"Expected compiled content and isolated-output");const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[2]);
    tt::Content content(source);
    tt::CombatRules rules(content.combatCatalog());
    tt::Inventory inventory(content);
    using R = tt::InventoryResult;
    uint64_t gold = 100;
    const tt::Inventory secondInventory(content),candidate(inventory);
    check(inventory.itemDefinition(1)&&inventory.itemDefinition(1)==secondInventory.itemDefinition(1)&&
          inventory.itemDefinition(1)==candidate.itemDefinition(1),"Inventory catalog was decoded again");
    check(content.interfaceAssets()==content.interfaceAssets()&&content.interfaceAssets(),
          "Content did not retain the shared interface assets");
    auto unchanged=[&](auto action,R expected){const auto before=inventory.snapshot();const auto cash=gold;
        check(action()==expected,"Unexpected transaction failure reason");check(inventory.snapshot()==before&&gold==cash,"Failed transaction changed inventory or gold");};
    installInventorySlots(inventory,{{128,{1,3}}});
    {
        const auto before=inventory.snapshot();
        auto invalid=before;invalid["bag"][0]=tt::Json::array({1,100});
        bool rejected=false;
        try{inventory.restore(invalid);}catch(const std::exception&){rejected=true;}
        check(rejected&&inventory.snapshot()==before,"Inventory restore accepted a stack over 99");
    }
    {
        tt::Inventory strict(content);
        auto state = strict.snapshot();
        auto wrongSize = tt::Json::array();
        for(unsigned i = 0; i < 43; ++i) wrongSize.push_back(0u);
        state["collected"] = wrongSize;
        bool rejected = false;
        try {
            strict.restore(state);
        } catch(const std::exception&) { rejected = true; }
        check(rejected, "Inventory restore accepted a non-compact legacy collected bitset");
    }
    {
        const tt::ResourceBundle resources(content);
        const auto& first = resources.json("inventory.json").at("treasures").at("objects").at(0);
        const auto map = first.at("map").get<unsigned>();
        const auto cell = first.at("cell").get<unsigned>();
        tt::Inventory carry(content);
        check(carry.add(1), "Could not add an item to the carried inventory");
        const auto carried = carry.snapshot();
        check(carry.collectWorldTreasure(map, cell), "Could not collect the fixture treasure");
        const auto collected = carry.worldTreasures(map);
        const auto chest =
            std::find_if(collected.begin(), collected.end(), [&](const auto& entry) { return entry.cell == cell; });
        check(chest != collected.end() && chest->collected, "Fixture treasure was not collected");
        carry.restoreCarry(carried);
        const auto reset = carry.worldTreasures(map);
        const auto closed =
            std::find_if(reset.begin(), reset.end(), [&](const auto& entry) { return entry.cell == cell; });
        check(closed != reset.end() && !closed->collected, "Next-cycle carry kept the collected state");
        check(carry.quantity(1) == 1, "Next-cycle carry lost the bag");
    }
    check(inventory.transact({ { 1, 1 }, { 1, 2 } }, { { 2, 100 } }, tt::GoldTransfer::debit(25), gold) == R::Success,
          "Batch transaction failed");
    check(inventory.quantity(1)==0&&inventory.quantity(2)==100&&gold==75,"Batch totals or price incorrect");
    unchanged([&] { return inventory.transact({ { 2, 101 } }, { { 3, 1 } }, {}, gold); }, R::MissingItems);
    unchanged([&] { return inventory.transact({}, { { 3, 1 } }, tt::GoldTransfer::debit(76), gold); },
              R::InsufficientGold);
    unchanged([&] { return inventory.transact({}, { { 0, 1 } }, {}, gold); }, R::InvalidItem);
    unchanged([&] { return inventory.transact({}, { { 1, 0 } }, {}, gold); }, R::InvalidQuantity);
    unchanged(
        [&] { return inventory.transact({}, { { 1, std::numeric_limits<unsigned>::max() }, { 1, 2 } }, {}, gold); },
        R::InvalidQuantity);
    unchanged(
        [&] { return inventory.transact({}, { { 1, 1 } }, tt::GoldTransfer::debit(uint64_t(INT64_MAX) + 1), gold); },
        R::InsufficientGold);
    check(inventory.transact({}, {}, tt::GoldTransfer::credit(INT64_MAX), gold) == R::Success &&
              gold == uint64_t(INT64_MAX) + 75,
          "Large transaction credit crossed the signed boundary incorrectly");
    unchanged([&] { return inventory.transact({}, { { 1, 1 } }, tt::GoldTransfer::credit(INT64_MAX), gold); },
              R::GoldLimit);
    check(inventory.transact({}, {}, tt::GoldTransfer::debit(uint64_t(INT64_MAX) + 1), gold) == R::Success &&
              gold == 74,
          "Debit above the signed range was not exact");
    check(tt::tradeTotal(UINT64_MAX, 1) == UINT64_MAX && !tt::tradeTotal(UINT64_MAX, 2) &&
              tt::tradeTotal(UINT64_MAX / 3, 3) == UINT64_MAX && tt::tradeTotal(0, 99) == 0,
          "Batch trade total wrapped");
    check(inventory.transact({}, {}, tt::GoldTransfer::debit(74), gold) == R::Success && gold == 0,
          "Could not clear test balance");
    check(inventory.transact({}, {}, tt::GoldTransfer::credit(UINT64_MAX), gold) == R::Success && gold == UINT64_MAX,
          "Full-width credit failed");
    unchanged([&] { return inventory.transact({}, { { 1, 1 } }, tt::GoldTransfer::credit(1), gold); }, R::GoldLimit);
    check(inventory.transact({}, {}, tt::GoldTransfer::debit(UINT64_MAX), gold) == R::Success && gold == 0,
          "Full-width debit failed");
    fillInventorySlots(inventory,1,99);
    unchanged([&] { return inventory.transact({}, { { 2, 1 } }, {}, gold); }, R::Full);
    check(inventory.transact({ { 1, 99 } }, { { 2, 99 } }, {}, gold) == R::Success,
          "Consumed materials did not free space");
    check(inventory.transact({ { 2, 99 } }, { { 2, 99 } }, {}, gold) == R::Success,
          "Same input/product identity failed");
    // Isolated extended item definition checks full identity preservation.
    installInventorySlots(inventory,{{253,{410,2}},{125,{257,7}}});
    const auto before=inventory.snapshot();
    const auto a=inventory.reserve(253),b=inventory.reserve(253);check(a&&b,"Inventory reservation failed");
    unchanged([&] { return inventory.transact({}, { { 1, 1 } }, {}, gold); }, R::Reserved);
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
        tt::Inventory field(content);auto character=rules.createCharacter(1);character.hp=1;character.mp=1;
        check(field.add(caseData[0])&&field.use(0,character),"Defined field item was rejected");
        const unsigned expectedHp=std::min(1+caseData[1],unsigned(character.maxHp));
        const unsigned expectedMp=std::min(1+caseData[2],unsigned(character.maxMp));
        check(character.hp==expectedHp&&character.mp==expectedMp,"Defined field restoration used the wrong amount or maximum");
    }
    {
        tt::Inventory field(content);auto character=rules.createCharacter(1);character.hp=character.maxHp;character.mp=character.maxMp;
        check(field.add(1)&&!field.use(0,character)&&field.quantity(1)==1,"Full-value field use consumed stock");
    }
    {
        tt::Inventory field(content);
        auto character = rules.createCharacter(3, 5000);
        check(character.maxHp > 999, "Full restore fixture needs an HP ceiling above the old 999 cap");
        const auto fullHp = std::find_if(field.items().begin(), field.items().end(),
                                         [](const auto& item) { return item.second.use.fullHp; });
        const auto fullMp = std::find_if(field.items().begin(), field.items().end(),
                                         [](const auto& item) { return item.second.use.fullMp; });
        check(fullHp != field.items().end() && fullMp != field.items().end(),
              "No full restore item in the field catalog");
        character.hp = character.maxHp - 1000;
        character.mp = character.maxMp - 1000;
        check(field.add(fullHp->first) && field.use(0, character) && character.hp == character.maxHp &&
                  field.quantity(fullHp->first) == 0,
              "Full HP restore did not reach the HP ceiling");
        check(field.add(fullMp->first) && field.use(0, character) && character.mp == character.maxMp &&
                  field.quantity(fullMp->first) == 0,
              "Full MP restore did not reach the MP ceiling");
    }
    {
        tt::Inventory field(content);auto character=rules.createCharacter(3,5000);
        const auto tonic=std::find_if(field.items().begin(),field.items().end(),[](const auto& item){return item.second.use.maxHp!=0;});
        check(tonic!=field.items().end(),"No permanent HP item in the field catalog");
        const auto previous=character;
        const auto bonus=tonic->second.use.maxHp;
        check(field.add(tonic->first)&&field.use(0,character)&&character.maxHp==previous.maxHp+bonus&&character.hp==previous.hp,
              "Permanent HP increase reused the 999 cap or changed current HP");
        const auto growth=rules.gainExperience(character,character.remainingXp);
        check(growth.character.maxHp==rules.createCharacter(3,5001).maxHp+bonus,"V13 growth discarded the permanent HP bonus");
    }
    tt::WorldSession world(content);InventoryFixture::originalEarlyShops(world);InventoryFixture::shop(content);InventoryFixture::rejectedShopTrades(content);InventoryFixture::battle(content);InventoryFixture::menuReorder(content);InventoryFixture::menuEquipment(content);
    InventoryFixture::purchaseAcrossStacks(content);
    InventoryFixture::tacticsAcrossEmptySeats(content);
    InventoryFixture::tacticCapacity(content);
    InventoryFixture::keySlotCapacity(content);
    InventoryFixture::equipmentSlotCapacity(content);
    tt::Content groupContent(InventoryFixture::groupBundle(source,output/"group-content"));
    InventoryFixture::menuFieldUse(groupContent);InventoryFixture::menuFieldTactic(content);
    InventoryFixture::menuItemFilters(content);
    InventoryFixture::forgeMaterialCounts(groupContent);
    InventoryFixture::equipmentTiers(content);
    const tt::Content tacticContent(InventoryFixture::fieldTacticBundle(source, output / "field-tactic-content"));
    InventoryFixture::menuFieldTactic(tacticContent, InventoryFixture::highFieldTactic);
    InventoryFixture::menuFieldTactic(tacticContent, InventoryFixture::lowBattleTactic, false);
    std::cout<<"PASS batch transactions, atomic failures, gold bounds, high-slot shop sales, menu reorder/cancel/reservation, base/new equipment menu entries, defined field item and tactic use, and battle reservation lifecycles (isolated fixtures)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
