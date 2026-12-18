#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
#include "tt/world/save_slots.hpp"
#include "source_fixture_bundle.hpp"
#include "world_view_fixture.hpp"
#include "inventory_fixture.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
#include <iostream>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid/repeated settlement accepted");}
}
namespace {
using namespace tt;
struct EconomyFixture {
    inline static std::vector<uint32_t> lastLootImage;
    static Json stock(const WorldSession& w){return w.observe().at("inventory");}
    static Json lootState(const WorldSession& w){return w.observe().at("loot");}
    static uint64_t gold(const WorldSession& w) { return w.observe().at("gold"); }
    static Inventory inventory(const Content& content,const WorldSession& w){
        Inventory result(content);result.restore(stock(w));return result;
    }
    static LootProgress loot(const Content& content,const WorldSession& w){
        LootProgress result;result.restore(lootState(w),inventory(content,w));return result;
    }
    static unsigned quantity(const WorldSession& w,unsigned item){return test::inventoryQuantity(w,item);}
    static std::vector<unsigned> battleEnemies(const Content& content, const WorldSession& world, unsigned kind,
                                               uint16_t seed) {
        auto party = world.party();
        std::vector<BattleParticipant> participants;
        for(unsigned slot = 0; slot < 4; ++slot) {
            const auto id = party.snapshot().formation[slot];
            if(id) participants.push_back({ party.character(id), slot, party.isRear(id) });
        }
        auto random = CombatRandom(seed);
        const auto setup = CombatRules(content.combatCatalog())
                               .prepareBattle(512, tt::FormationBattle{ uint16_t(kind) }, participants, random);
        std::vector<unsigned> result;
        for(unsigned slot = 4; slot < 4u + setup.clock.enemyCount; ++slot) result.push_back(setup.units[slot].enemyId);
        return result;
    }
    static void equipAuthored(WorldSession& w,unsigned item,unsigned field){
        const auto entries=w.bagEntries();
        const auto found=std::find_if(entries.begin(),entries.end(),[item](const auto& entry){return entry.item==item;});
        check(found != entries.end() && w.equipFromBag(1, tt::equipmentSlotFromIndex(field), *found),
              "Crafted product cannot be equipped");
    }
    static const FieldInteraction& ui(const WorldSession& w){return w.fieldInteraction();}
    static void step(WorldSession& w,InputAction action){w.step();w.step(action);}
    static void openShop(WorldSession& w){
        std::string next;
        check(w.executeEventAction(tt::test::event({ { "op", "shop" }, { "shop", "shop_000" } }), next),
              "Missing merchant action");
    }
    static std::unique_ptr<WorldSession> session(const Content& content, uint64_t cash = 100,
                                                 const std::vector<std::array<unsigned, 3>>& stacks = {},
                                                 bool full = false) {
        auto world=test::stableNewGameSession(content);
        auto checkpoint=test::bagFixture(world->checkpoint(),stacks);
        if(full){
            checkpoint=test::fullBagFixture(std::move(checkpoint));
            for(const auto& row:stacks)checkpoint["inventory"]["bag"][row[0]]=Json::array({row[1],row[2]});
        }
        checkpoint.at("field")["gold"]=cash;
        return WorldSession::fromCheckpoint(content,checkpoint);
    }
    static std::unique_ptr<WorldSession> changeStock(const Content& content,const WorldSession& w,const Inventory& inventory){
        auto checkpoint=w.checkpoint();checkpoint.at("inventory")=inventory.snapshot();
        return WorldSession::fromCheckpoint(content,checkpoint);
    }
    // Explicit battle setup: victory, defeat and escape are produced by the real
    // command and settlement paths. No phase/outcome is assigned at runtime.
    static unsigned finishBattle(const Content& content, std::unique_ptr<WorldSession>& world, BattlePhase outcome,
                                 unsigned kind = 0, unsigned choice = 1, std::optional<uint32_t> seed = std::nullopt,
                                 bool enemyEscaped = false, bool normalCatalog = false) {
        if(seed){
            auto checkpoint=world->checkpoint();
            checkpoint.at("loot")["random"]=*seed;
            world=WorldSession::fromCheckpoint(content,checkpoint);
        }
        auto& w=*world;
        auto party=w.party();
        // Isolated economy battles use level-5000 Guan Yu and Zhang Fei.
        for(const CharacterId id:{2u,3u}){
            party.recruit(id);
            party.replaceRecord(id,party.characterAtLevel(id,5000));
        }
        if(outcome==BattlePhase::Defeat){
            for(const auto id:party.activeMembers()){
                auto record=party.character(id);record.hp=1;party.replaceRecord(id,record);
            }
        }
        w.commitParty(party.snapshot());
        std::vector<BattleParticipant> participants;
        for(unsigned slot=0;slot<4;++slot){
            const auto id=w.party().snapshot().formation[slot];
            if(id)participants.push_back({w.party().character(id),slot,w.party().isRear(id)});
        }
        BattlePrepared prepared;
        prepared.random=CombatRandom(uint16_t(choice));
        prepared.setup=CombatRules(content.combatCatalog()).prepareBattle(512,tt::FormationBattle{uint16_t(kind)},participants,prepared.random);
        const unsigned count=prepared.setup.clock.enemyCount;
        if(normalCatalog)for(unsigned slot=4;slot<4u+count;++slot)prepared.setup.units[slot].hp=1;
        if(enemyEscaped){
            prepared.setup.units[3+count].depart();
            prepared.setup.clock.remove(3+count);
        }
        if(outcome==BattlePhase::Victory){
            for(unsigned slot=4;slot<4u+count;++slot)prepared.setup.clock.pause(slot);
            for(unsigned slot=0;slot<prepared.setup.clock.allyCount;++slot)prepared.setup.clock.markReady(slot);
        }else if(outcome==BattlePhase::Defeat){
            for(unsigned slot=0;slot<prepared.setup.clock.allyCount;++slot)prepared.setup.clock.pause(slot);
            for(unsigned slot=4;slot<4u+count;++slot)prepared.setup.clock.markReady(slot);
        }else{
            for(unsigned slot=4;slot<4u+count;++slot)prepared.setup.clock.pause(slot);
            prepared.setup.clock.markReady(1);
        }
        w.beginPreparedBattle(prepared);
        lastLootImage.clear();
        if(outcome==BattlePhase::Escaped)
            check(w.battleCommand({1,tt::BattleEscape{}}),"Escape command was rejected");
        for(unsigned frame=0;frame<12000&&w.battling();++frame){
            const auto& runtime=w.battle();
            if(outcome==BattlePhase::Victory){
                unsigned target=4;
                while(target<8&&(!runtime.state.units[target].active||!runtime.state.units[target].hp||runtime.state.units[target].outOfFight()))++target;
                if(target<8)for(auto actor:runtime.readyAllies())w.battleCommand({actor,tt::BattleAttack{target}});
            }
            if(runtime.view.lootNotice()&&lastLootImage.empty())lastLootImage=w.render();
            w.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
        }
        check(!w.battling(),("World settlement failed; production="+std::to_string(normalCatalog?1:0)+
            ", phase="+std::to_string(unsigned(w.battle().phase))+
            ", outcome="+std::to_string(unsigned(w.battle().outcome))+
            ", enemies="+std::to_string(w.battle().state.clock.enemyCount)+
            ", hp="+Json::array({w.battle().state.units[4].hp,w.battle().state.units[5].hp,
                                 w.battle().state.units[6].hp,w.battle().state.units[7].hp}).dump()).c_str());
        check(w.battle().outcome==outcome,"Battle produced the wrong outcome");
        return count;
    }
    static void rejectReplay(WorldSession& w){
        const auto items=stock(w),party=w.party().encode(),progress=lootState(w);
        const auto cash=gold(w);
        w.step();w.step(InputAction::Confirm);
        check(stock(w)==items&&w.party().encode()==party&&lootState(w)==progress&&gold(w)==cash,
              "Confirm after settlement changed world state");
    }
    static void settlementReplay(const Content& content,std::optional<bool> changeStock){
        auto world=session(content);
        auto party=world->party();
        for(const CharacterId id:{2u,3u}){
            party.recruit(id);party.replaceRecord(id,party.characterAtLevel(id,5000));
        }
        auto inventory=EconomyFixture::inventory(content,*world);
        auto loot=EconomyFixture::loot(content,*world);
        std::vector<BattleParticipant> participants;
        for(unsigned slot=0;slot<4;++slot){
            const auto id=party.snapshot().formation[slot];
            if(id)participants.push_back({party.character(id),slot,party.isRear(id)});
        }
        BattlePrepared prepared;
        prepared.setup=CombatRules(content.combatCatalog()).prepareBattle(512,tt::FormationBattle{0},participants,prepared.random);
        for(unsigned slot=4;slot<4u+prepared.setup.clock.enemyCount;++slot)prepared.setup.clock.pause(slot);
        for(unsigned slot=0;slot<prepared.setup.clock.allyCount;++slot)prepared.setup.clock.markReady(slot);
        BattleSession battle(content);
        battle.beginPrepared(party,prepared,&inventory);
        while(battle.runtime().phase==BattlePhase::Opening)battle.step();
        for(unsigned frame=0;frame<12000&&battle.runtime().phase!=BattlePhase::Finished;++frame){
            const auto& runtime=battle.runtime();unsigned target=4;
            while(target<8&&(!runtime.state.units[target].active||!runtime.state.units[target].hp||runtime.state.units[target].outOfFight()))++target;
            if(target<8)for(auto actor:runtime.readyAllies())battle.command({actor,tt::BattleAttack{target}});
            battle.step();
        }
        check(battle.runtime().phase==BattlePhase::Finished&&battle.runtime().outcome==BattlePhase::Victory,
              "Stale loot fixture did not win its real battle");
        battle.prepareLoot(loot);
        check(!battle.lootReceipt().empty(),"Stale loot fixture did not prepare a receipt");
        if(!changeStock){
            battle.settle(party,&loot);
            const auto stock=inventory.snapshot(),formal=party.encode(),progress=loot.encode();
            rejects([&]{battle.settle(party,&loot);});
            check(inventory.snapshot()==stock&&party.encode()==formal&&loot.encode()==progress,
                  "Replay changed settled loot or party");
            return;
        }
        if(*changeStock){
            // The same contents at a different bag revision still invalidate the prepared plan.
            const auto before=inventory.snapshot();
            check(inventory.add(1),"Could not edit stock after loot planning");
            inventory.discard(0);
            check(inventory.snapshot()==before,"Stock fixture did not restore the original contents");
        }else loot.defer({1,1});
        const auto stock=inventory.snapshot(),formal=party.encode(),progress=loot.encode();
        rejects([&]{battle.settle(party,&loot);});
        check(inventory.snapshot()==stock&&party.encode()==formal&&loot.encode()==progress,
              "Stale reward plan partially published");

    }
    static void closeReceipt(WorldSession& w){check(w.interaction().kind!=WorldInteractionKind::Shop,"Battle receipt entered shop");}
    static void selectForge(WorldSession& w,const fs::path& screenshot={}){
        openShop(w);step(w,InputAction::East);step(w,InputAction::East);
        check(w.fieldInteraction().shopState().forge,"Shop navigation did not select forge");
        if(!screenshot.empty())test::writePpm(screenshot,w.render());
        step(w, InputAction::Confirm);
        check(w.fieldInteraction().shopState().stage == ShopStage::ForgeChoice &&
                  w.fieldInteraction().shopState().operation == 0,
              "Forge did not open its synthesis/upgrade choice bar on synthesis");
        step(w, InputAction::Confirm);
        check(w.fieldInteraction().shopState().stage == ShopStage::Items, "Forge list not entered");
    }
    static void captureShop(const Content& content,const fs::path& output){
        auto fixture=session(content,100,{{0,1,1}});auto& world=*fixture;
        auto press=[&](InputAction action){step(world,action);};
        auto capture=[&](const char* filename,ShopStage stage){
            check(world.fieldInteraction().shopState().stage==stage,"Unexpected merchant visual fixture state");
            test::writePpm(output/filename,world.render());
        };
        openShop(world);
        capture("merchant-action.ppm",ShopStage::Action);
        press(InputAction::Confirm);
        capture("merchant-buy.ppm",ShopStage::Items);
        press(InputAction::Confirm);press(InputAction::East);
        capture("merchant-buy-quantity.ppm",ShopStage::Quantity);
        press(InputAction::Cancel);press(InputAction::Cancel);press(InputAction::East);
        press(InputAction::Confirm);
        capture("merchant-sell.ppm",ShopStage::Items);
        press(InputAction::Confirm);press(InputAction::East);
        capture("merchant-sell-quantity.ppm",ShopStage::Quantity);
    }
    // 商店「强化」入口：穿戴优先的候选列表、等级软锁上限、银两升级的连续确认、70% 高喂低以旧抵新与超出二次确认。
    static void upgradeShop(const Content& content, const fs::path& output) {
        auto fixture = session(content, 100000, { { 0, 50, 1 }, { 1, 4050, 1 } });
        auto& world = *fixture;
        {
            auto party = world.party();
            auto leader = party.characterAtLevel(1, 100);
            party.replaceRecord(1, leader);
            world.commitParty(party.snapshot());
        }
        const auto stage = [&] { return ui(world).shopState().stage; };
        const auto shot = [&](const char* name) { test::writePpm(output / name, world.render()); };
        const auto enter = [&](WorldSession& w) {
            openShop(w);
            step(w, InputAction::East);
            step(w, InputAction::East);
            check(ui(w).shopState().forge && !ui(w).shopState().sell && !ui(w).shopState().upgrade,
                  "Two east presses did not select forge");
            step(w, InputAction::Confirm);
            check(ui(w).shopState().stage == ShopStage::ForgeChoice && ui(w).shopState().operation == 0,
                  "Forge did not open the horizontal synthesis/upgrade choice");
            step(w, InputAction::East);
            check(ui(w).shopState().stage == ShopStage::ForgeChoice && ui(w).shopState().operation == 1,
                  "East did not move the forge choice cursor to upgrade");
            step(w, InputAction::Confirm);
        };
        enter(world);
        check(stage() == ShopStage::UpgradeList, "The upgrade entry did not open its candidate list");
        {
            const auto list = world.shopPresentation();
            check(list.upgradeAccess && list.upgradeAccess->tierCap == 10 && list.upgradeRows.size() == 6 &&
                      list.upgradeRows[0].item == 49 && list.upgradeRows[0].wearer == 1 &&
                      list.upgradeRows[1].item == 177 && list.upgradeRows[2].item == 241 &&
                      list.upgradeRows[3].item == 289 && list.upgradeRows[3].wearer == 1 &&
                      list.upgradeRows[4].item == 50 && list.upgradeRows[4].wearer == 0 &&
                      list.upgradeRows[5].item == 4050 && list.donors == std::vector<unsigned>{ 4050 },
                  "The upgrade list is not worn equipment first, then the bag in slot order");
        }
        shot("upgrade-list.ppm");
        for(unsigned i = 0; i < 4; ++i) step(world, InputAction::South);
        check(ui(world).shopState().row == 4, "The upgrade list did not move to the bag sword");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeMenu, "A candidate did not open its payment menu");
        shot("upgrade-menu.ppm");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeDirect, "The silver option did not open its preview");
        {
            const auto direct = world.shopPresentation();
            check(direct.upgradeQuote && direct.upgradeQuote->rawCost == 44 && direct.upgradeCurrent &&
                      direct.upgradeCurrent->id == 50 && direct.upgradeNext && direct.upgradeNext->id == 1050 &&
                      direct.upgradeNext->attack == 22,
                  "The direct preview does not show the next tier's stats and step cost");
        }
        shot("upgrade-direct.ppm");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeDirect && world.bagEntry(0).item == 1050 && gold(world) == 100000 - 44,
              "A direct step did not settle or left the screen before the next confirmation");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeDirect && world.bagEntry(0).item == 2050 && gold(world) == 100000 - 44 - 88,
              "A repeated confirmation did not apply the following step");
        step(world, InputAction::Cancel);
        check(stage() == ShopStage::UpgradeMenu, "Cancelling the preview did not return to the payment menu");
        step(world, InputAction::South);
        check(ui(world).shopState().operation == 1, "The payment menu did not move to inheritance");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeInherit && ui(world).shopState().upgradeTier == 3 &&
                  ui(world).shopState().donorRow == 0,
              "Inheritance did not preselect the best idle donor and the highest covered tier");
        {
            const auto inherit = world.shopPresentation();
            check(inherit.donor == 4050 && inherit.inheritQuote && inherit.inheritQuote->rawCost == 161 &&
                      inherit.inheritQuote->credit == 379 && inherit.inheritQuote->netGold == 0 &&
                      inherit.upgradeDestination && inherit.upgradeDestination->id == 3050 &&
                      inherit.upgradeDestination->attack == 27,
                  "The inheritance preview does not show donor, 70% credit, net gold and destination stats");
        }
        shot("upgrade-inherit.ppm");
        step(world, InputAction::North);
        check(ui(world).shopState().upgradeTier == 4 && world.shopPresentation().inheritQuote->netGold == 31,
              "The destination tier could not be raised to donor tier");
        step(world, InputAction::North);
        check(ui(world).shopState().upgradeTier == 4, "Inheritance destination tier exceeded donor tier");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeNotice && ui(world).shopState().notice == "success" &&
                  world.bagEntry(0).item == 4050 && world.bagEntry(1).empty() && gold(world) == 100000 - 44 - 88 - 31,
              "Inheritance did not consume the donor, retier the target and charge the net");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeList, "The receipt did not return to the candidate list");
        step(world, InputAction::North);
        check(ui(world).shopState().row == 3, "The candidate list did not return to the worn armor");
        step(world, InputAction::Confirm);
        step(world, InputAction::South);
        step(world, InputAction::Confirm);
        const unsigned coveredArmorTier = ui(world).shopState().upgradeTier;
        check(stage() == ShopStage::UpgradeInherit && coveredArmorTier >= 1 && coveredArmorTier <= 4,
              "The worn armor did not reach inheritance at its fully covered tier");
        const auto before = world.party().character(1);
        const auto cashBeforeOverflow = gold(world);
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeOverflow && gold(world) == cashBeforeOverflow &&
                  world.party().character(1).equipment[3] == 289,
              "An overflowing credit did not ask for a second confirmation");
        shot("upgrade-overflow.ppm");
        step(world, InputAction::Cancel);
        check(stage() == ShopStage::UpgradeInherit && world.party().character(1).equipment[3] == 289,
              "Cancelling the overflow confirmation did not return to the inheritance preview");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeOverflow, "The overflow confirmation was not offered again");
        step(world, InputAction::Confirm);
        const auto after = world.party().character(1);
        check(stage() == ShopStage::UpgradeNotice && after.equipment[3] == upgradedEquipmentId(289, coveredArmorTier) &&
                  gold(world) == cashBeforeOverflow && world.bagEntry(0).empty() &&
                  after.equipmentHp > before.equipmentHp &&
                  after.maxHp - before.maxHp == after.equipmentHp - before.equipmentHp,
              "An overflowing inheritance paid cash back or left the worn armor untiered");
        step(world, InputAction::Confirm);
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeMenu && ui(world).shopState().operation == 0,
              "The list did not reopen the payment menu on the silver option");
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeDirect, "The worn armor did not reach the silver preview");
        const auto stepBefore = gold(world);
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeDirect &&
                  world.party().character(1).equipment[3] == upgradedEquipmentId(289, coveredArmorTier + 1) &&
                  gold(world) < stepBefore,
              "A worn armor step did not settle in place");
        step(world, InputAction::Cancel);
        step(world, InputAction::South);
        step(world, InputAction::Confirm);
        check(stage() == ShopStage::UpgradeMenu, "Inheritance opened without a higher-tier idle donor");
        step(world, InputAction::Cancel);
        check(stage() == ShopStage::UpgradeList, "Cancelling payment menu did not return to upgrade list");
        step(world, InputAction::Cancel);
        check(stage() == ShopStage::ForgeChoice && ui(world).shopState().operation == 1,
              "Cancelling upgrade list did not return to forge choice on upgrade");
        step(world, InputAction::Cancel);
        check(stage() == ShopStage::Action && ui(world).shopState().forge,
              "Cancelling forge choice did not return to shop action bar on forge");
        step(world, InputAction::Cancel);
        check(!ui(world).active(), "The upgrade flow did not close the shop");
        // At Lv.1 the party soft cap is +1, so a +1 candidate cannot open the payment menu.
        auto capped = session(content, 100000, { { 0, 1050, 1 }, { 1, 137, 1 } });
        enter(*capped);
        const auto starterAccess = capped->shopPresentation().upgradeAccess;
        check(starterAccess && starterAccess->tierCap == 1 && starterAccess->nextRequiredLevel == 1,
              "Lv.1 party did not unlock +1 on the starter weapon");
        for(unsigned i = 0; i < 4; ++i) step(*capped, InputAction::South);
        check(ui(*capped).shopState().row == 4 && ui(*capped).shopState().stage == ShopStage::UpgradeList,
              "The capped fixture row was not selected");
        step(*capped, InputAction::Confirm);
        check(ui(*capped).shopState().stage == ShopStage::UpgradeList && gold(*capped) == 100000 &&
                  capped->bagEntry(0).item == 1050,
              "A tier-capped candidate opened a payment menu");
        step(*capped, InputAction::South);
        const auto endgame = capped->shopPresentation();
        check(endgame.upgradeAccess && endgame.upgradeAccess->tierCap == 1 && endgame.upgradeAccess->nextTier == 1 &&
                  endgame.upgradeAccess->nextRequiredLevel == 1,
              "The endgame weapon did not offer its +1 at Lv.1");
        step(*capped, InputAction::Confirm);
        check(ui(*capped).shopState().stage == ShopStage::UpgradeMenu,
              "An unlocked +0 endgame weapon did not open its payment menu");
        step(*capped, InputAction::Confirm);
        check(ui(*capped).shopState().stage == ShopStage::UpgradeDirect,
              "The endgame weapon did not reach its silver preview");
        const auto endgameDirect = capped->shopPresentation();
        check(endgameDirect.upgradeQuote && endgameDirect.upgradeQuote->rawCost == 4800 && endgameDirect.upgradeNext &&
                  endgameDirect.upgradeNext->id == 1137 && endgameDirect.upgradeNext->attack == 347,
              "The endgame weapon +1 did not use the pure power valuation");
        step(*capped, InputAction::Confirm);
        check(capped->bagEntry(1).item == 1137 && gold(*capped) == 100000 - 4800,
              "The endgame weapon +1 did not settle at its valuation");
        for(const unsigned level : { 19u, 20u }) {
            auto early = session(content, 100000, { { 0, 9050, 1 }, { 1, 52, 1 } });
            auto party = early->party();
            party.replaceRecord(1, party.characterAtLevel(1, level));
            early->commitParty(party.snapshot());
            enter(*early);
            for(unsigned i = 0; i < 4; ++i) step(*early, InputAction::South);
            const auto bronze = early->shopPresentation();
            check(bronze.upgradeAccess && bronze.upgradeAccess->nextRequiredLevel == 20 &&
                      bronze.upgradeAccess->tierCap == (level == 20 ? 10 : 9) &&
                      bronze.upgradeQuote.has_value() == (level == 20),
                  "Bronze sword +10 did not unlock exactly at Lv.20");
            step(*early, InputAction::Confirm);
            if(level == 20) {
                step(*early, InputAction::Confirm);
                step(*early, InputAction::Confirm);
                check(early->bagEntry(0).item == 10050 && gold(*early) < 100000,
                      "The blacksmith could not complete bronze sword +10 at Lv.20");
            } else {
                check(early->bagEntry(0).item == 9050 && ui(*early).shopState().stage == ShopStage::UpgradeList,
                      "The blacksmith accepted a locked bronze sword upgrade at Lv.19");
                step(*early, InputAction::South);
                const auto stronger = early->shopPresentation().upgradeAccess;
                check(stronger && stronger->tierCap == 5, "A stronger sword used the starter upgrade curve");
            }
        }
        // Shop comparison arrows for Helmet (magicDefense) and Armor (maxHp): Same / Increase / Decrease.
        auto compare = session(content, 1000, { { 0, 241, 1 }, { 1, 242, 1 }, { 2, 289, 1 }, { 3, 290, 1 } });
        openShop(*compare);
        step(*compare, InputAction::East);
        step(*compare, InputAction::Confirm);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Same,
              "Equipped helmet did not show Same comparison");
        step(*compare, InputAction::South);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Increase,
              "Stronger helmet did not show Increase comparison");
        step(*compare, InputAction::South);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Same,
              "Equipped armor did not show Same comparison");
        step(*compare, InputAction::South);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Increase,
              "Stronger armor did not show Increase comparison");
        step(*compare, InputAction::Cancel);
        step(*compare, InputAction::Cancel);
        equipAuthored(*compare, 242, 2);
        equipAuthored(*compare, 290, 3);
        openShop(*compare);
        step(*compare, InputAction::East);
        step(*compare, InputAction::Confirm);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Decrease,
              "Weaker helmet did not show Decrease comparison");
        step(*compare, InputAction::South);
        step(*compare, InputAction::South);
        check(compare->shopPresentation().actors[0].comparison == ShopComparison::Decrease,
              "Weaker armor did not show Decrease comparison");
    }
    static void selectRecipe(WorldSession& w,const CraftRecipe& recipe){
        selectForge(w);
        const auto first=w.craftingMaterials();
        const auto left=std::find(first.begin(),first.end(),recipe.materials[0].item);
        check(left!=first.end(),"First material is not owned");
        for(unsigned i=0;i<unsigned(left-first.begin());++i)step(w,InputAction::South);
        step(w,InputAction::Confirm);
        check(w.fieldInteraction().shopState().firstMaterial==recipe.materials[0].item,"Cannot lock first material");
        const auto second=w.craftingMaterials(recipe.materials[0].item);
        const auto right=std::find(second.begin(),second.end(),recipe.materials[1].item);
        check(right!=second.end(),"Second material is not owned");
        for(unsigned i=0;i<unsigned(right-second.begin());++i)step(w,InputAction::South);
        step(w,InputAction::Confirm);
        check(w.fieldInteraction().shopState().secondMaterial==recipe.materials[1].item,"Cannot lock second material");
        check(w.fieldInteraction().shopState().stage==ShopStage::CraftConfirm,"Forge operation stage not reached");
    }
    static void prepareRecipe(const Content& content,std::unique_ptr<WorldSession>& world,const CraftRecipe& recipe,bool mounted=false){
        Inventory stock(content);
        if(mounted){
            check(stock.add(351),"Could not prepare mount for forging");
            world=changeStock(content,*world,stock);
            equipAuthored(*world,351,4);
            stock=inventory(content,*world);
        }
        auto inputs=recipe.materials;
        if(mounted)inputs.erase(std::remove_if(inputs.begin(),inputs.end(),[](const auto& item){return item.item==351;}),inputs.end());
        auto cash=gold(*world);
        check(stock.transact({}, inputs, {}, cash) == InventoryResult::Success, "Cannot prepare UI materials");
        world=changeStock(content,*world,stock);
        selectRecipe(*world,recipe);
    }
};

void authoredDropBoundaries(const Content& content) {
    const auto& economy = content.economy();
    const auto catalog = content.combatCatalog();
    // Select an initial LCG state for every integer basis-point interval so
    // each authored row can be checked on both sides of its boundary.
    std::array<std::optional<uint32_t>, 10000> seeds;
    for(uint32_t seed = 0; seed < 20000; ++seed) {
        const uint32_t next = seed * 1664525u + 1013904223u;
        auto& entry = seeds[(uint64_t(next) * seeds.size()) >> 32];
        if(!entry) entry = seed;
    }
    const auto resultFor = [&](unsigned enemy, unsigned bucket) {
        const auto seed = seeds.at(bucket).value();
        auto random = seed;
        auto result = economy.roll({ enemy }, random);
        check(random == seed * 1664525u + 1013904223u, "A defeated enemy advanced the drop RNG more than once");
        return result;
    };
    unsigned threeCandidates = 0, firstWinEnemies = 0;
    LootProgress progress;
    for(const auto& enemy : catalog->enemies) {
        if(enemy.drops.size() == 3) {
            ++threeCandidates;
            unsigned start = 0;
            for(const auto& drop : enemy.drops) {
                const auto end = start + drop.chance;
                for(const auto bucket : { start, end - 1 }) {
                    const auto result = resultFor(enemy.id, bucket);
                    check(result.size() == 1 && result.front().item == drop.item &&
                              result.front().quantity == drop.quantity,
                          "An authored three-candidate enemy selected the wrong normal drop");
                }
                start = end;
            }
            check(resultFor(enemy.id, start).empty() && resultFor(enemy.id, 9999).empty(),
                  "An authored three-candidate enemy did not preserve its miss interval");
        }
        if(enemy.firstWin) {
            ++firstWinEnemies;
            const auto result = economy.awardFirstWins({ enemy.id, enemy.id }, progress);
            check(result.size() == 1 && result.front().item == enemy.firstWin->item &&
                      result.front().quantity == enemy.firstWin->quantity &&
                      economy.awardFirstWins({ enemy.id }, progress).empty(),
                  "Two instances of the same enemy did not share their one first-win record");
        }
    }
    check(threeCandidates == 68 && firstWinEnemies == 45, "The authored drop audit did not cover all expected enemies");
}

void explicitEncounterRewards(const Content& production, const tt::fs::path& output) {
    const ResourceBundle source(production);
    auto enemies = source.json("enemies.json");
    auto encounters = source.json("encounters.json");
    auto events = source.json("events.json");
    auto art = source.json("battle_art.json");
    const auto backgroundFile = art.at("background_sprites").get<std::string>();
    auto backgrounds = source.json(backgroundFile);
    auto interface = source.json("interface.json");
    auto ngplus = source.json("ngplus.json");
    const auto& definitions = enemies.at("enemies");
    const auto definition =
        std::find_if(definitions.begin(), definitions.end(), [](const auto& row) { return row.at("id") == 1; });
    check(definition != definitions.end(), "Identity fixture needs the enemy with ID 1");
    const auto baseEnemy = *definition;
    const auto baseArt = art.at("enemies").at("1");
    const auto baseBackground = art.at("backgrounds").at("1");
    const auto baseBackgroundFrame = backgrounds.at("frames").at("1");
    const auto baseName = interface.at("battle").at("enemy_names").at("1");
    const auto opened = test::stableNewGameCheckpoint(production);
    const auto startingMap = std::to_string(opened.at("field").at("map").get<unsigned>());
    const auto baseOverrides = ngplus.at("enemies");
    for(const auto id : { 256u, 255u }) {
        auto enemy = baseEnemy;
        enemy["id"] = id;
        enemy["hp"] = 1;
        enemy["drops"] = Json::array(
            { { { "item", id == 255 ? 177 : 179 }, { "quantity", id == 255 ? 2 : 1 }, { "chance", 10000 } } });
        enemy["first_win"] = { { "item", id == 255 ? 2 : 1 }, { "quantity", 1 } };
        enemies["enemies"].push_back(enemy);
        const auto key = std::to_string(id);
        art["enemies"][key] = baseArt;
        art["backgrounds"][key] = baseBackground;
        backgrounds["frames"][key] = baseBackgroundFrame;
        interface["battle"]["enemy_names"][key] = baseName;
        for(auto row : baseOverrides) {
            if(row.at("id") != 1) continue;
            row["id"] = id;
            row["hp"] = 1;
            ngplus["enemies"].push_back(std::move(row));
        }
        auto members = Json::array({ { { "enemy", id }, { "x", 0 }, { "y", 16 } } });
        auto formations = Json::array({ { { "choice", 0 }, { "members", std::move(members) } } });
        encounters["encounters"].push_back({ { "id", id },
                                             { "music", 6 },
                                             { "can_escape", false },
                                             { "allow_defeat", false },
                                             { "choice_count", 0 },
                                             { "formations", std::move(formations) } });
    }
    encounters["map_encounters"][startingMap] = 255;
    const std::string mapNode = "identity-fixture/map", storyNode = "identity-fixture/story",
                      end = "identity-fixture/end";
    events["nodes"][mapNode] = { { "op", "battle" }, { "next", end } };
    events["nodes"][storyNode] = { { "op", "battle" }, { "value", 256 }, { "next", end } };
    events["nodes"][end] = { { "op", "end" } };
    auto reversed = encounters;
    auto& rows = reversed.at("encounters");
    std::reverse(rows.begin(), rows.end());
    auto& enemyRows = enemies.at("enemies");
    std::reverse(enemyRows.begin(), enemyRows.end());
    const Content content(tt::test::sourceFixtureBundle(production.root, output / "encounter-ids",
                                                        { { "schema", 2 },
                                                          { "resources",
                                                            { { "enemies.json", enemies },
                                                              { "encounters.json", reversed },
                                                              { "events.json", events },
                                                              { "battle_art.json", art },
                                                              { backgroundFile, backgrounds },
                                                              { "interface.json", interface },
                                                              { "ngplus.json", ngplus } } } }));
    const auto catalog = content.combatCatalog();
    check(catalog->enemy(255).id == 255 && catalog->enemy(256).id == 256 && !catalog->hasEnemy(254),
          "Sparse enemy definitions still depended on row order");
    check(catalog->formation(255, 0).members.front().enemy == 255 &&
              catalog->formation(256, 0).members.front().enemy == 256 &&
              content.combatCatalog(5)->enemy(256).targetLevel > content.combatCatalog(2)->enemy(256).targetLevel,
          "Formation or playthrough overrides lost a sparse ID");

    auto world = test::stableNewGameSession(content);
    const auto win = [&](const std::string& node, unsigned id) {
        test::prepareStoryVanguard(*world);
        world->startEvent({ node });
        bool sawBattle = false;
        for(unsigned frame = 0; frame < 12000; ++frame) {
            if(world->battling()) {
                const auto& runtime = world->battle();
                check(runtime.state.kind == id && runtime.state.units[4].enemyId == id,
                      ("Battle expected encounter/enemy " + std::to_string(id) + " but selected " +
                       std::to_string(runtime.state.kind) + "/" + std::to_string(runtime.state.units[4].enemyId))
                          .c_str());
                sawBattle = true;
                for(const auto actor : runtime.readyAllies()) world->battleCommand({ actor, BattleAttack{ 4 } });
            }
            world->step(frame % 17 ? InputActions{} : InputAction::Confirm);
            if(sawBattle && world->canSave()) break;
        }
        check(sawBattle && world->canSave() && world->battle().outcome == BattlePhase::Victory,
              "Sparse-ID battle did not settle as a victory");
    };
    const auto startOne = EconomyFixture::quantity(*world, 1);
    const auto startTwo = EconomyFixture::quantity(*world, 2);
    win(mapNode, 255);
    win(storyNode, 256);
    check(EconomyFixture::quantity(*world, 177) == 2 && EconomyFixture::quantity(*world, 179) == 1 &&
              EconomyFixture::quantity(*world, 1) == startOne + 1 &&
              EconomyFixture::quantity(*world, 2) == startTwo + 1,
          "Regular and first-win drops did not follow their explicit enemy IDs");
    const auto save = output / "encounter-ids-save.json";
    world->saveFile(save);
    world = WorldSession::fromSave(content, save);
    check(EconomyFixture::loot(content, *world).firstWins == std::set<unsigned>{ 255, 256 },
          "First-win IDs did not round trip");
    std::string next;
    check(world->executeEventAction(test::event({ { "op", "ending_card" } }), next), "Could not enter the next cycle");
    world->startNextCycle();
    for(unsigned frame = 0; frame < 8000 && !world->freeToMove(); ++frame)
        world->step(frame % 17 ? InputActions{} : InputAction::Confirm);
    check(world->playthrough() == 2 && world->canSave(), "Second cycle did not become playable");
    const auto cycleOne = EconomyFixture::quantity(*world, 1);
    const auto cycleTwo = EconomyFixture::quantity(*world, 2);
    win(mapNode, 255);
    win(storyNode, 256);
    check(EconomyFixture::quantity(*world, 177) == 4 && EconomyFixture::quantity(*world, 179) == 2 &&
              EconomyFixture::quantity(*world, 1) == cycleOne && EconomyFixture::quantity(*world, 2) == cycleTwo &&
              EconomyFixture::loot(content, *world).firstWins == std::set<unsigned>{ 255, 256 },
          "A second playthrough lost regular drops or repeated first-win rewards");
}

void lousangTradeAndSave(const Content& content, const tt::fs::path& output) {
    using A = EconomyFixture;
    constexpr unsigned woodenSword = 49, medicine = 1;
    auto world = A::session(content, 9999999, { { 0, woodenSword, 1 } });
    world->startEvent({ u8"主线/楼桑村-主街·前往楼桑村-道具店" });
    for(unsigned frame = 0; frame < 1000 && !world->canSave(); ++frame) world->step();
    check(world->canSave() && world->checkpoint().at("field").at("map") == 257,
          "The Lousang item shop could not be reached");
    world = WorldSession::fromCheckpoint(content, test::faceLeader(world->checkpoint(), 160, 192, 0));

    const auto openShop = [&] {
        for(unsigned frame = 0; frame < 1000 && world->interaction().kind != WorldInteractionKind::Shop; ++frame)
            world->step(frame % 17 ? InputActions{} : InputAction::Confirm);
        check(world->interaction().kind == WorldInteractionKind::Shop &&
                  A::ui(*world).shopState().shelfId == "shop_000",
              "The Lousang merchant did not open its authored stock");
    };
    const auto press = [&](InputAction action) { A::step(*world, action); };
    const auto tradeOne = [&] {
        press(InputAction::Confirm);
        press(InputAction::Confirm);
        check(A::ui(*world).shopState().stage == ShopStage::Quantity, "Lousang shop item cannot be selected");
        press(InputAction::East);
        check(A::ui(*world).shopState().quantity == 1, "Lousang shop cannot trade one item");
        press(InputAction::Confirm);
    };
    const auto roundTrip = [&](const char* filename, GoldBalance balance, unsigned swords, unsigned medicines) {
        press(InputAction::Cancel);
        press(InputAction::Cancel);
        for(unsigned frame = 0; frame < 200 && !world->canSave(); ++frame) world->step();
        const auto verify = [&] {
            check(A::gold(*world) == balance && A::quantity(*world, woodenSword) == swords &&
                      A::quantity(*world, medicine) == medicines,
                  "Lousang trade changed the expected balance or inventory");
        };
        verify();
        const auto path = output / filename;
        world->saveFile(path);
        world = WorldSession::fromSave(content, path);
        verify();
    };

    openShop();
    press(InputAction::East);
    check(A::ui(*world).shopState().sell, "The Lousang merchant did not enter sell mode");
    tradeOne();
    roundTrip("lousang-sold-save.json", 10000034, 0, 0);
    openShop();
    check(!A::ui(*world).shopState().sell, "The reopened Lousang merchant did not enter buy mode");
    tradeOne();
    roundTrip("lousang-bought-save.json", 10000019, 0, 1);
}
}
void wideEnemyGold(const Content& original, const tt::fs::path& output) {
    using A = EconomyFixture;
    const tt::ResourceBundle resources(original);
    auto enemies = resources.json("enemies.json");
    auto playthroughs = resources.json("ngplus.json");
    constexpr uint64_t largeReward = UINT64_MAX / 2;
    const auto rewardFor = [](unsigned id) { return id == 1 ? largeReward : uint64_t(id == 3); };
    for(auto& row : enemies.at("enemies")) row["gold_reward"] = rewardFor(row.at("id"));
    for(auto& row : playthroughs.at("enemies")) row["gold_reward"] = rewardFor(row.at("id"));
    const auto bundle = [&](const tt::fs::path& target) {
        return tt::test::sourceFixtureBundle(
            original.root, target,
            { { "schema", 2 }, { "resources", { { "enemies.json", enemies }, { "ngplus.json", playthroughs } } } });
    };
    const tt::Content content(bundle(output / "wide-enemy-gold"));
    check(content.combatCatalog()->enemy(1).goldReward == largeReward &&
              content.combatCatalog(5)->enemy(1).goldReward == largeReward,
          "A published per-enemy gold reward was narrowed");

    unsigned seed = 0;
    while(seed <= UINT16_MAX && tt::CombatRandom(seed).formationChoice(8) != 2) ++seed;
    check(seed <= UINT16_MAX, "Could not select the exact-maximum gold formation");
    auto world = A::session(content, 0);
    check(A::finishBattle(content, world, tt::BattlePhase::Victory, 0, seed, std::nullopt, false, true) == 3 &&
              world->battle().goldReward == UINT64_MAX && A::gold(*world) == UINT64_MAX,
          "Battle settlement did not preserve the exact maximum gold reward");
    tt::BattleView banner(content);
    const tt::CombatSetup empty;
    banner.begin(empty);
    banner.resultNotice(tt::BattleNotice::Gold, 0, 25);
    const auto shortAmount = banner.render(empty);
    banner.resultNotice(tt::BattleNotice::Gold, 0, UINT64_MAX);
    const auto fullAmount = banner.render(empty);
    const auto ink = banner.colors().at(3);
    constexpr unsigned amountX = 200, amountY = 16, advance = 4;
    for(unsigned digit = 0; digit < 20; ++digit) {
        bool visible = false;
        for(unsigned y = amountY; y < amountY + 16; ++y)
            for(unsigned x = amountX + digit * advance; x < amountX + digit * advance + 3; ++x)
                visible |= fullAmount.at(y * 320 + x) == ink;
        check(visible, "Full-width battle gold notice hid a digit");
    }
    banner.resultNotice(tt::BattleNotice::Gold, 0, UINT64_MAX - 1);
    check(banner.render(empty) != fullAmount, "The battle gold notice clipped its last digit");
    banner.resultNotice(tt::BattleNotice::Gold, 0, 25);
    check(banner.render(empty) == shortAmount, "The battle gold notice left digits from a previous larger value");
    A::closeReceipt(*world);
    const auto file = output / "wide-enemy-gold-save.json";
    world->saveFile(file);
    check(A::gold(*tt::WorldSession::fromSave(content, file)) == UINT64_MAX,
          "Save and load changed a full-width battle gold award");

    tt::BattleSession battle(content);
    tt::PartyRoster party(battle.runtime().rules);
    party.recruit(1);
    tt::BattlePrepared prepared;
    prepared.random = tt::CombatRandom(seed);
    prepared.setup = battle.runtime().rules.prepareBattle(512, tt::FormationBattle{ 0 },
                                                          { { party.character(1), 0, false } }, prepared.random);
    prepared.setup.units[6].enemyId = 1;
    rejects([&] { battle.beginPrepared(party, prepared); });

    for(auto& row : enemies.at("enemies"))
        if(row.at("id") == 3) row["gold_reward"] = 2;
    const tt::Content invalid(bundle(output / "overflowing-enemy-gold"));
    bool rejectedOverflow = false;
    try {
        static_cast<void>(tt::CombatCatalog(invalid));
    } catch(const std::runtime_error& error) {
        rejectedOverflow =
            std::string(error.what()).find("total gold reward exceeds 64-bit range") != std::string::npos;
    }
    check(rejectedOverflow, "A compiled formation with overflowing gold rewards was accepted");
}

int main(int argc,char** argv){try{
    check(argc==3,"Expected content and isolated output");const auto base=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[2]);
    tt::fs::create_directories(output);
    {
        tt::Content content(base);
        EconomyFixture::captureShop(content,output);
        EconomyFixture::upgradeShop(content, output);
        authoredDropBoundaries(content);
        lousangTradeAndSave(content, output);
        wideEnemyGold(content, output);
        explicitEncounterRewards(content, output);
    }
    // Production definitions and per-enemy probabilities, with controlled victory/outcome and RNG fixtures.
    // No replacement recipe or drop table is used in this linked flow.
    {
        tt::Content production(base);tt::Economy catalog(production);tt::CombatRules rules(production.combatCatalog());
        using A=EconomyFixture;
        auto playable=A::session(production);
        const auto enemies=tt::ResourceBundle(base).json("enemies.json");
        for(unsigned material:{181u,205u}){
            unsigned enemy=0;for(const auto& row:enemies.at("enemies")){
                if(!row.contains("drops"))continue;
                for(const auto& entry:row.at("drops"))if(entry.at("item")==material){enemy=row.at("id");break;}
                if(enemy)break;
            }
            check(enemy!=0,"Production forging material lacks a repeatable drop source");
            bool supplied=false;
            for(const auto& formation:rules.definitions().formations){
                for(uint16_t battleSeed = 0; battleSeed < 256 && !supplied; ++battleSeed) {
                    const auto enemies = A::battleEnemies(production, *playable, formation.kind, battleSeed);
                    if(std::find(enemies.begin(), enemies.end(), enemy) == enemies.end()) continue;
                    for(uint32_t lootSeed = 0; lootSeed < 100000 && !supplied; ++lootSeed) {
                        auto random = lootSeed;
                        const auto loot = catalog.roll(enemies, random);
                        if(std::none_of(loot.begin(), loot.end(),
                                        [material](const auto& item) { return item.item == material; }))
                            continue;
                        A::finishBattle(production, playable, tt::BattlePhase::Victory, formation.kind, battleSeed,
                                        lootSeed, false, true);
                        check(!A::lastLootImage.empty(),
                              "Production battle did not show loot in the normal result sequence");
                        tt::test::writePpm(output / "production-battle-loot.ppm", A::lastLootImage);
                        check(A::quantity(*playable, material) > 0,
                              "Authored encounter/seed did not deliver required material");
                        A::closeReceipt(*playable);
                        supplied = true;
                    }
                }
                if(supplied)break;
            }
            check(supplied,"Could not establish an authored material drop scenario");
        }
        auto funded = playable->checkpoint();
        funded.at("field")["gold"] = UINT64_MAX;
        playable=tt::WorldSession::fromCheckpoint(production,funded);
        const auto stock=A::stock(*playable);const auto cash=A::gold(*playable);
        const auto iron=std::find_if(catalog.recipes().begin(),catalog.recipes().end(),[](const auto& recipe){return recipe.id=="V4-369";});
        check(iron!=catalog.recipes().end(),"Production iron-ridge shield recipe missing");
        A::selectRecipe(*playable,*iron);tt::test::writePpm(output/"production-confirm.ppm",playable->render());
        A::step(*playable,tt::InputAction::South);A::step(*playable,tt::InputAction::Confirm);
        check(A::stock(*playable)==stock,"Production craft cancellation changed inventory");
        A::step(*playable,tt::InputAction::Confirm);A::step(*playable,tt::InputAction::Confirm);
        check(A::quantity(*playable,369)==1&&A::gold(*playable)==cash-iron->gold,"Production shop recipe did not create iron-ridge shield");
        tt::test::writePpm(output/"production-success.ppm",playable->render());
        for(unsigned i=0;i<6;++i)A::step(*playable,tt::InputAction::Cancel);
        A::equipAuthored(*playable,369,1);playable->saveFile(output/"production-crafted-save.json");
        auto loaded=tt::WorldSession::fromSave(production,output/"production-crafted-save.json");
        check(loaded->party().character(1).equipment[1]==369&&A::lootState(*loaded)==A::lootState(*playable),"Production crafted equipment/RNG failed save/load");
        check(rules.equipmentEffect(loaded->party().character(1),tt::EquipmentPassive::Physical)==5,"Loaded production armor passive is not active");
        auto findRecipe=[&](const std::string& id)->const tt::CraftRecipe&{
            const auto found=std::find_if(catalog.recipes().begin(),catalog.recipes().end(),[&](const auto& recipe){return recipe.id==id;});
            check(found!=catalog.recipes().end(),"Required production UI recipe missing");return *found;
        };
        A::prepareRecipe(production,playable,findRecipe("V4-396"));
        tt::test::writePpm(output/"production-two-materials.ppm",playable->render());
        for(unsigned i = 0; i < 6; ++i) A::step(*playable, tt::InputAction::Cancel);
        A::prepareRecipe(production,playable,findRecipe("V4-381"),true);
        const auto mount=playable->party().encode(),materials=A::stock(*playable);
        tt::test::writePpm(output/"production-mounted-confirm.ppm",playable->render());
        A::step(*playable,tt::InputAction::Cancel);
        check(playable->party().encode()==mount&&A::stock(*playable)==materials,"Cancelling mounted recipe changed mount or bag");
        A::step(*playable,tt::InputAction::Confirm);A::step(*playable,tt::InputAction::Confirm);
        check(A::quantity(*playable,381)==1&&!playable->party().character(1).equipment[4],"Confirmed shop recipe failed to consume equipped mount");
    }
    auto data=tt::ResourceBundle(base).json("economy.json");
    data["recipes"]=tt::Json::array({{{"id","isolated-test-shield"},{"product",{{"item",178},{"quantity",1}}},
        {"materials",tt::Json::array({{{"item",177},{"quantity",1}},{{"item",179},{"quantity",1}}})},{"gold",40}}});
    tt::Json rulesDoc,enemiesDoc,itemsDoc;
    try{
        rulesDoc=tt::ResourceBundle(base).json("combat_rules.json");
        enemiesDoc=tt::ResourceBundle(base).json("enemies.json");
        itemsDoc=tt::ResourceBundle(base).json("items.json");
        for(auto& band:rulesDoc.at("accuracy").at("level_bands")){band["party_hit_percent"]=100;band["enemy_hit_percent"]=100;}
        for(auto& item:itemsDoc.at("items")){
            if(item.contains("hit_rate")){
                const auto& type=item.at("type").get_ref<const std::string&>();
                if(type=="sword"||type=="bow"||type=="blade"||type=="spear"){
                    item["hit_rate"]=100;item["critical_rate"]=0;
                }
            }
        }
        for(auto& enemy:enemiesDoc.at("enemies")){
            enemy["hp"] = 1;
            enemy["attack"] = 1000;
            enemy["defense"] = 0;
            enemy["level"] = 1;
            enemy["intelligence"] = 0;
            enemy["gold_reward"] = 25;
            enemy["hit_rate"]=100;enemy["critical_rate"]=0;
            enemy["ai"]={{"attack",100},{"wait",0},{"escape",0},{"cast",0}};
            const auto id=enemy.at("id").get<unsigned>();
            // Isolated drop fixture: enemy 1 always drops 177 and yields 2 once, enemy 2 splits 1/2, enemy 3 almost never.
            if(id==1)enemy["drops"]=tt::Json::array({{{"item",177},{"quantity",1},{"chance",10000}}});
            if(id==2)enemy["drops"]=tt::Json::array({{{"item",1},{"quantity",1},{"chance",5000}},{{"item",2},{"quantity",1},{"chance",5000}}});
            if(id==3)enemy["drops"]=tt::Json::array({{{"item",1},{"quantity",1},{"chance",1}}});
            if(id==1)enemy["first_win"]={{"item",2},{"quantity",1}};
        }
    }catch(const tt::Json::exception& error){
        throw std::runtime_error(std::string("Isolated combat transform: ")+error.what());
    }
    tt::fs::path root;
    try{
        root=tt::test::sourceFixtureBundle(base,output/"content",
            {{"schema",2},{"resources",{{"economy.json",data},{"combat_rules.json",rulesDoc},{"enemies.json",enemiesDoc},{"items.json",itemsDoc}}}});
    }catch(const std::exception& error){
        throw std::runtime_error(std::string("Isolated content bundle: ")+error.what());
    }
    tt::Content content(root);const auto& economy=content.economy();uint32_t random=0;
    tt::Inventory fallback(content);
    uint64_t fallbackGold = 0;
    check(fallback.transact({}, { { 1, 1 }, { 2, 1 } }, {}, fallbackGold) == tt::InventoryResult::Success,
          "Fallback materials unavailable");
    check(economy.craftPair(1,2,fallback,fallbackGold)==tt::InventoryResult::Success&&
        fallback.quantity(1)==0&&fallback.quantity(2)==0&&fallback.quantity(12)==2,"Fallback recovery medicine transaction failed");
    check(economy.craftPair(1,2,fallback,fallbackGold)==tt::InventoryResult::MissingItems&&fallback.quantity(12)==2,
        "Repeated fallback duplicated output");
    tt::LootProgress firstProgress;const auto firstAward=economy.awardFirstWins({4,4},firstProgress);
    check(firstAward.size()==1&&firstAward.front().item==177&&economy.awardFirstWins({4},firstProgress).empty(),
        "Boss first-win reward was not unique");
    tt::LootProgress restoredProgress;restoredProgress.restore(firstProgress.encode(),fallback);
    check(restoredProgress.encode()==firstProgress.encode()&&economy.awardFirstWins({4},restoredProgress).empty(),
        "Boss first-win record did not survive save state");
    const auto multi=economy.roll({2,2,2},random);check(multi.size()==3,"Mutually exclusive rolls awarded wrong count");
    random=0;check(economy.roll({3},random).empty()&&random==1013904223u,"Miss chance/independent RNG state incorrect");
    const auto unchanged=random;check(economy.roll({999},random).empty()&&random==unchanged,"Unknown/no-drop enemy consumed RNG");
    using A=EconomyFixture;
    auto world=A::session(content);
    const auto defeated=A::finishBattle(content,world,tt::BattlePhase::Victory);
    check(A::quantity(*world,177)==defeated&&!world->fieldInteraction().active(),"Victory did not deliver per-enemy rewards through battle settlement");
    check(A::loot(content,*world).firstWins.count(1)==1&&A::quantity(*world,2)==1,"First victory did not commit its one-time reward");
    for(const uint64_t startingGold : { uint64_t(UINT32_MAX), uint64_t(INT64_MAX), UINT64_MAX - 1 }) {
        auto wealthy = A::session(content, startingGold);
        const auto count = A::finishBattle(content, wealthy, tt::BattlePhase::Victory);
        const auto expected = startingGold == UINT64_MAX - 1 ? UINT64_MAX : startingGold + 25 * count;
        check(A::gold(*wealthy) == expected && A::quantity(*wealthy, 177) == count &&
                  A::loot(content, *wealthy).pending.empty(),
              "Victory lost gold or loot at a large balance");
        A::closeReceipt(*wealthy);
        wealthy->saveFile(output / "wealthy-save.json");
        auto loaded = tt::WorldSession::fromSave(content, output / "wealthy-save.json");
        check(A::gold(*loaded) == expected && A::stock(*loaded) == A::stock(*wealthy),
              "Large balance or battle loot changed on file round trip");
    }
    world=A::session(content);A::finishBattle(content,world,tt::BattlePhase::Victory);
    tt::test::writePpm(output/"loot.ppm",A::lastLootImage);
    const auto state=A::lootState(*world),stock=A::stock(*world);A::rejectReplay(*world);
    check(A::lootState(*world)==state&&A::stock(*world)==stock,"Repeated commit changed drops");
    A::closeReceipt(*world);
    auto materials=A::inventory(content,*world);
    check(materials.add(179),"Second fixture material unavailable");
    world=A::changeStock(content,*world,materials);
    const auto stocked=A::stock(*world);
    const auto beforeForge = A::gold(*world);
    const auto afterForge = beforeForge - 40;
    A::selectRecipe(*world,economy.recipes().front());tt::test::writePpm(output/"craft-confirm.ppm",world->render());
    check(!world->canSave(),"Shop forge allowed an unstable save");
    A::step(*world,tt::InputAction::South);A::step(*world,tt::InputAction::Confirm);
    check(A::stock(*world) == stocked && A::gold(*world) == beforeForge,
          ("Craft cancel charged materials or gold; stage=" +
           std::to_string(unsigned(world->fieldInteraction().shopState().stage)) +
           ", operation=" + std::to_string(world->fieldInteraction().shopState().operation) +
           ", notice=" + world->fieldInteraction().shopState().notice + ", gold=" + std::to_string(A::gold(*world)))
              .c_str());
    A::step(*world,tt::InputAction::Confirm);A::step(*world,tt::InputAction::Confirm);
    check(A::quantity(*world, 177) == defeated - 1 && A::quantity(*world, 179) == 0 && A::quantity(*world, 178) == 1 &&
              A::gold(*world) == afterForge,
          "Shop forging did not commit recipe");
    tt::test::writePpm(output/"craft-success.ppm",world->render());
    A::step(*world, tt::InputAction::Confirm);
    check(A::quantity(*world, 178) == 1 && A::gold(*world) == afterForge, "Receipt confirm repeated crafting");
    const auto made=A::stock(*world);
    check(world->craftAtMerchant(177, 179) == tt::InventoryResult::MissingItems && A::stock(*world) == made &&
              A::gold(*world) == afterForge,
          "Missing material craft did not reject atomically");
    for(unsigned i=0;i<6;++i)A::step(*world,tt::InputAction::Cancel);
    check(!A::ui(*world).active()&&world->canSave(),"Forge did not return to stable field");
    A::equipAuthored(*world,178,1);
    world->saveFile(output/"crafted-save.json");auto restored=tt::WorldSession::fromSave(content,output/"crafted-save.json");
    check(A::stock(*restored)==A::stock(*world)&&A::lootState(*restored)==A::lootState(*world),"Crafted inventory/RNG did not survive file roundtrip");
    check(restored->party().character(1).equipment[1]==178,"Equipped crafted shield did not survive save/load");
    auto invalid=world->checkpoint();invalid["loot"]["random"]=-1;
    rejects([&]{tt::WorldSession::fromCheckpoint(content,invalid);});
    invalid=world->checkpoint();invalid["loot"]["pending"]=tt::Json::array({{{"item",65535},{"quantity",1}}});
    rejects([&]{tt::WorldSession::fromCheckpoint(content,invalid);});
    invalid = world->checkpoint();
    invalid["version"] = tt::worldSaveVersion + 1;
    rejects([&] { tt::WorldSession::fromCheckpoint(content, invalid); });
    for(bool full:{false,true}){
        world=A::session(content,full?100:0,{{0,177,full?99u:2u},{1,179,full?99u:1u}},full);
        const auto before=A::stock(*world);const auto cash=A::gold(*world);
        A::selectRecipe(*world,economy.recipes().front());A::step(*world,tt::InputAction::Confirm);
        check(A::ui(*world).shopState().notice==(full?"full":"poor"),"Craft failure reason incorrect");
        check(A::stock(*world)==before&&A::gold(*world)==cash,"Failed shop crafting changed state");
        tt::test::writePpm(output/(full?"craft-full.ppm":"craft-poor.ppm"),world->render());
    }
    world=A::session(content,100,{{0,177,1},{1,179,1}});
    A::selectRecipe(*world,economy.recipes().front());
    world->discardBagEntry(0);
    const auto afterDiscard=A::stock(*world),party=world->party().encode();
    const auto cash=A::gold(*world);
    A::step(*world,tt::InputAction::Confirm);
    check(A::ui(*world).shopState().notice=="missing"&&A::stock(*world)==afterDiscard&&
          world->party().encode()==party&&A::gold(*world)==cash,"Forge did not reject removed material atomically");
    {
        tt::Inventory inventory(content);
        uint64_t cash = 100;
        tt::test::installInventorySlots(inventory,{{0,{177,2}},{1,{179,1}}});
        const auto reservation=inventory.reserve(0);
        check(bool(reservation),"Could not reserve forge material");
        const auto before=inventory.snapshot();
        check(economy.craftPair(177,179,inventory,cash)==tt::InventoryResult::Reserved&&
              inventory.snapshot()==before&&cash==100,"Forge accepted a reserved ingredient");
    }
    world=A::session(content,100,{{1,2,99}},true);
    uint32_t expectedRandom=7;
    for(unsigned i=0;i<defeated;++i)expectedRandom=expectedRandom*1664525u+1013904223u;
    A::finishBattle(content, world, tt::BattlePhase::Victory, 0, 1, 7);
    const auto deferred=A::loot(content,*world).pending;
    check(deferred.size()==2&&deferred[0].item==177&&deferred[0].quantity==defeated&&
          deferred[1].item==2&&deferred[1].quantity==1&&A::loot(content,*world).firstWins.count(1)==1,
          "Full bag lost deferred drops or the first-win reward");
    check(A::loot(content,*world).random==expectedRandom,"Full bag did not publish the prepared random state");
    A::rejectReplay(*world);
    tt::test::writePpm(output/"loot-full.ppm",A::lastLootImage);A::closeReceipt(*world);
    world->saveFile(output/"pending-save.json");restored=tt::WorldSession::fromSave(content,output/"pending-save.json");
    check(A::lootState(*restored)==A::lootState(*world),"Pending rewards did not survive save/load");
    auto freed=A::inventory(content,*restored);
    freed.discard(0);
    check(freed.consume(1),"Could not make room for the deferred first-win reward");
    restored=A::changeStock(content,*restored,freed);
    A::finishBattle(content,restored,tt::BattlePhase::Victory);
    check(A::loot(content,*restored).pending.empty()&&A::quantity(*restored,177)==defeated*2,"Next victory did not deliver deferred and current loot");
    A::rejectReplay(*restored);
    check(A::quantity(*restored,177)==defeated*2,"Battle claim replay duplicated loot");
    world=A::session(content);A::finishBattle(content,world,tt::BattlePhase::Victory,0,0,std::nullopt,true);
    check(A::quantity(*world,177)==defeated-1,"Escaped enemy incorrectly received a defeated-enemy roll");
    for(auto outcome:{tt::BattlePhase::Defeat,tt::BattlePhase::Escaped}){
        world=A::session(content);const auto before=A::lootState(*world),stock=A::stock(*world);
        const auto gold=A::gold(*world);A::finishBattle(content,world,outcome);
        check(A::stock(*world)==stock&&A::lootState(*world)==before&&A::gold(*world)==gold,
              "Non-victory awarded loot or advanced RNG");
    }
    A::settlementReplay(content,true);
    A::settlementReplay(content,false);
    A::settlementReplay(content,std::nullopt);
    world=A::session(content,0,{{0,1,1},{1,2,1}});
    A::selectForge(*world);const auto first=world->craftingMaterials();
    check(first.size()==2&&first[0]==1&&first[1]==2,"Zero-quantity items leaked into forge list");
    A::step(*world,tt::InputAction::Confirm);check(A::ui(*world).shopState().firstMaterial==1,"Fallback first material not selectable");
    const auto second=world->craftingMaterials(1);
    check(second.size()==1&&second[0]==2,"Fallback second material not selectable");
    A::step(*world,tt::InputAction::Confirm);check(A::ui(*world).shopState().stage==tt::ShopStage::CraftConfirm,"Fallback preview not reached");
    tt::test::writePpm(output/"fallback-confirm.ppm",world->render());
    A::step(*world,tt::InputAction::Confirm);
    check(A::quantity(*world,12)==2&&A::quantity(*world,1)==0&&A::quantity(*world,2)==0,
        "Fallback UI did not create two recovery medicines");
    std::cout<<"PASS drop-to-shop-crafting, cancel/failure/replay, deferred reward claim and file save/load; isolated recipe/outcome fixtures\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
