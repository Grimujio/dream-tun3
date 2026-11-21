#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "world_view_fixture.hpp"
#include "inventory_fixture.hpp"
#include <algorithm>
#include <iostream>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid/repeated settlement accepted");}
}
namespace tt {
struct WorldScenarioTestAccess {
    inline static std::vector<uint32_t> lastLootImage;
    static OriginalInventory& bag(WorldSession& w){return w.inventory;}
    static LootProgress& loot(WorldSession& w){return w.lootProgress;}
    static uint32_t& gold(WorldSession& w){return w.gold;}
    static void equipProduct(WorldSession& w){
        auto record=w.roster.character(1);auto entries=w.inventory.entries();auto found=std::find_if(entries.begin(),entries.end(),[](const auto& entry){return entry.item==178;});
        check(found!=entries.end()&&w.changeEquipment(record.id,1,w.inventory.referenceAt(found->slot))&&
              w.roster.character(record.id).equipment[1]==178,"Crafted shield could not be equipped");
    }
    static void equipAuthored(WorldSession& w,unsigned item,unsigned field){
        auto record=w.roster.character(1);auto entries=w.inventory.entries();auto found=std::find_if(entries.begin(),entries.end(),[item](const auto& entry){return entry.item==item;});
        check(found!=entries.end()&&w.changeEquipment(record.id,field,w.inventory.referenceAt(found->slot)),
              "Authored crafted product cannot be equipped");
    }
    static FieldInteraction& ui(WorldSession& w){return w.interactions;}
    static void step(WorldSession& w,InputAction action){w.stepFieldInteraction({InputActions{},action});}
    static void stabilize(WorldSession& w){
        w.newGame();
        for(unsigned frame=0;frame<4000&&!w.freeToMove()&&w.failure().empty();++frame)w.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
        check(w.freeToMove()&&w.canSave(),"Opening did not stabilize for economy fixture");
        test::installInventorySlots(w.inventory,{});w.gold=100;
    }
    // Explicit outcome fixture: the production world/battle commit path is used.
    static unsigned finishBattle(WorldSession& w,BattlePhase outcome,unsigned kind=0,unsigned choice=0,std::optional<uint32_t> seed=std::nullopt,bool enemyEscaped=false,bool playResult=false){
        if(seed)w.lootProgress.random=*seed;
        w.combat.beginScripted(512,uint16_t(kind),w.roster,{1,0,0,0},CombatRandom::fromRecordedState(uint16_t(choice),0),&w.inventory);w.flow=WorldSession::Flow::Battle;
        auto& runtime=const_cast<OriginalBattle&>(w.battle());
        if(playResult)while(runtime.phase==BattlePhase::Opening)w.combat.step();
        runtime.phase=playResult?BattlePhase::Running:BattlePhase::Finished;runtime.outcome=playResult?BattlePhase::Inactive:outcome;
        if(playResult)for(unsigned slot=0;slot<8;++slot)runtime.state.clock.pause(slot);
        for(unsigned i=0;i<runtime.state.clock.enemyCount;++i){
            auto& enemy=runtime.state.units[i+4];
            if(enemyEscaped&&i+1==runtime.state.clock.enemyCount)enemy.depart();
            else {enemy.knockOut();enemy.active=false;}
        }
        const auto random=runtime.random;const auto count=runtime.state.clock.enemyCount;
        lastLootImage.clear();
        if(!playResult){w.combat.prepareLoot(w.lootProgress);
            if(!w.combat.lootReceipt().empty()){runtime.view.resultLoot(w.combat.lootReceipt().front());lastLootImage=w.render();}}
        w.step(tt::InputActions{});
        if(playResult)for(unsigned frame=0;frame<2000&&w.battling()&&w.failure().empty();++frame){
            if(runtime.view.lootNotice()&&lastLootImage.empty())lastLootImage=w.render();
            w.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
        }
        check(w.failure().empty()&&!w.battling(),"World settlement failed");
        if(!playResult)check(runtime.random.snapshot()==random.snapshot(),"Loot changed combat random");
        return count;
    }
    static void rejectReplay(WorldSession& w){
        const auto stock=w.inventory.snapshot(),party=w.party().encode(),loot=w.lootProgress.encode();
        const auto cash=w.gold;
        rejects([&]{w.settleBattle();});
        check(w.inventory.snapshot()==stock&&w.party().encode()==party&&w.lootProgress.encode()==loot&&w.gold==cash,
              "Repeated settlement changed world state");
    }
    static void rejectStaleLoot(WorldSession& w,bool changeStock){
        stabilize(w);
        w.combat.beginScripted(512,0,w.roster,{1,0,0,0},{},&w.inventory);
        // Controlled finished encounter. Stock and progress are changed through their domain operations.
        auto& runtime=const_cast<OriginalBattle&>(w.battle());
        runtime.phase=BattlePhase::Finished;runtime.outcome=BattlePhase::Victory;runtime.goldReward=27;
        for(unsigned i=0;i<runtime.state.clock.enemyCount;++i)runtime.state.units[i+4].hp=0;
        w.combat.prepareLoot(w.lootProgress);
        check(!w.combat.lootReceipt().empty(),"Stale loot fixture did not prepare a receipt");
        if(changeStock){
            // The same contents at a different bag revision still invalidate the prepared plan.
            const auto before=w.inventory.snapshot();
            check(w.inventory.add(1),"Could not edit stock after loot planning");
            w.inventory.discard(0);
            check(w.inventory.snapshot()==before,"Stock fixture did not restore the original contents");
        }else w.lootProgress.defer({1,1});
        const auto stock=w.inventory.snapshot(),party=w.party().encode(),loot=w.lootProgress.encode();
        const auto cash=w.gold;
        rejects([&]{w.settleBattle();});
        check(w.inventory.snapshot()==stock&&w.party().encode()==party&&w.lootProgress.encode()==loot&&w.gold==cash,
              "Stale reward plan partially published");
    }
    static void closeReceipt(WorldSession& w){check(w.interaction().kind!=WorldInteractionKind::Shop,"Battle receipt entered shop");}
    static void selectForge(WorldSession& w,const fs::path& screenshot={}){
        w.openMerchant("shop_000");w.stepFieldInteraction({tt::InputActions{},tt::InputAction::East});w.stepFieldInteraction({tt::InputActions{},tt::InputAction::East});
        check(w.interactions.shopState().forge,"Shop navigation did not select forge");
        if(!screenshot.empty())test::writePpm(screenshot,w.render());
        w.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});check(w.interactions.shopState().stage==ShopStage::Items,"Forge list not entered");
    }
    static void captureShop(WorldSession& world,const fs::path& output){
        stabilize(world);
        check(world.inventory.add(1),"Could not prepare the merchant visual fixture");
        auto press=[&](InputAction action){world.stepFieldInteraction({InputActions{},action});};
        auto capture=[&](const char* filename,ShopStage stage){
            check(world.interactions.shopState().stage==stage,"Unexpected merchant visual fixture state");
            test::writePpm(output/filename,world.render());
        };
        world.openMerchant("shop_000");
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
    static const Economy& catalog(const WorldSession& w){return w.economy;}
    static void selectRecipe(WorldSession& w,const CraftRecipe& recipe){
        selectForge(w);
        const auto& economy=w.economy;
        const auto first=economy.selectableMaterials(w.inventory,&w.roster);
        const auto left=std::find(first.begin(),first.end(),recipe.materials[0].item);
        check(left!=first.end(),"First material is not owned");
        for(unsigned i=0;i<unsigned(left-first.begin());++i)w.stepFieldInteraction({tt::InputActions{},tt::InputAction::South});
        w.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});
        check(w.interactions.shopState().firstMaterial==recipe.materials[0].item,"Cannot lock first material");
        const auto second=economy.selectableMaterials(w.inventory,&w.roster,recipe.materials[0].item);
        const auto right=std::find(second.begin(),second.end(),recipe.materials[1].item);
        check(right!=second.end(),"Second material is not owned");
        for(unsigned i=0;i<unsigned(right-second.begin());++i)w.stepFieldInteraction({tt::InputActions{},tt::InputAction::South});
        w.stepFieldInteraction({tt::InputActions{},tt::InputAction::Confirm});
        check(w.interactions.shopState().secondMaterial==recipe.materials[1].item,"Cannot lock second material");
        check(w.interactions.shopState().stage==ShopStage::CraftConfirm,"Forge operation stage not reached");
    }
    static void prepareRecipe(WorldSession& w,const CraftRecipe& recipe,bool mounted=false){
        test::installInventorySlots(w.inventory,{});
        if(mounted)check(w.inventory.add(351)&&w.changeEquipment(1,4,w.inventory.referenceAt(0)),
                         "Could not prepare equipped mount for forging");
        auto inputs=recipe.materials;
        if(mounted)inputs.erase(std::remove_if(inputs.begin(),inputs.end(),[](const auto& item){return item.item==351;}),inputs.end());
        check(w.inventory.transact({},inputs,0,w.gold)==InventoryResult::Success,"Cannot prepare UI material fixture");
        selectRecipe(w,recipe);
    }
};
}
int main(int argc,char** argv){try{
    check(argc==3,"Expected content and isolated output");const auto base=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[2]);
    tt::fs::create_directories(output);
    {
        tt::Content content(base);
        tt::WorldSession world(content);
        tt::WorldScenarioTestAccess::captureShop(world,output);
    }
    // Production definitions and per-enemy probabilities, with controlled victory/outcome and RNG fixtures.
    // No replacement recipe or drop table is used in this linked flow.
    {
        tt::Content production(base);tt::Economy catalog(production);tt::OriginalCombatRules rules(production.combatCatalog());
        tt::WorldSession playable(production);using A=tt::WorldScenarioTestAccess;A::stabilize(playable);
        const auto economy=tt::ResourceBundle(base).json("economy.json");
        for(unsigned material:{181u,205u}){
            unsigned enemy=0;for(const auto& table:economy.at("drops")){
                for(const auto& entry:table.at("entries"))if(entry.at("item")==material){enemy=table.at("enemy");break;}
                if(enemy)break;
            }
            check(enemy!=0,"Production forging material lacks a repeatable drop source");
            bool supplied=false;
            for(const auto& formation:rules.definitions().formations){
                std::vector<unsigned> enemies;bool found=false;
                for(const auto& member:formation.members){enemies.push_back(member.enemy);found|=member.enemy==enemy;}
                if(!found)continue;
                for(uint32_t seed=0;seed<100000&&!supplied;++seed){auto random=seed;const auto loot=catalog.roll(enemies,random);
                    if(std::none_of(loot.begin(),loot.end(),[material](const auto& item){return item.item==material;}))continue;
                    A::finishBattle(playable,tt::BattlePhase::Victory,formation.kind,formation.choice,seed,false,true);
                    check(!A::lastLootImage.empty(),"Production battle did not show loot in the normal result sequence");
                    tt::test::writePpm(output/"production-battle-loot.ppm",A::lastLootImage);
                    check(A::bag(playable).quantity(material)>0,"Authored encounter/seed did not deliver required material");
                    A::closeReceipt(playable);supplied=true;
                }
                if(supplied)break;
            }
            check(supplied,"Could not establish an authored material drop scenario");
        }
        A::gold(playable)=10000;
        const auto stock=A::bag(playable).snapshot();const auto cash=A::gold(playable);
        const auto iron=std::find_if(catalog.recipes().begin(),catalog.recipes().end(),[](const auto& recipe){return recipe.id=="V4-369";});
        check(iron!=catalog.recipes().end(),"Production iron-ridge shield recipe missing");
        A::selectRecipe(playable,*iron);tt::test::writePpm(output/"production-confirm.ppm",playable.render());
        A::step(playable,tt::InputAction::South);A::step(playable,tt::InputAction::Confirm);
        check(A::bag(playable).snapshot()==stock,"Production craft cancellation changed inventory");
        A::step(playable,tt::InputAction::Confirm);A::step(playable,tt::InputAction::Confirm);
        check(A::bag(playable).quantity(369)==1&&A::gold(playable)==cash-iron->gold,"Production shop recipe did not create iron-ridge shield");
        tt::test::writePpm(output/"production-success.ppm",playable.render());
        for(unsigned i=0;i<6;++i)A::step(playable,tt::InputAction::Cancel);
        A::equipAuthored(playable,369,1);playable.saveFile(output/"production-crafted-save.json");
        auto loaded=tt::WorldSession::fromSave(production,output/"production-crafted-save.json");
        check(loaded->party().character(1).equipment[1]==369&&A::loot(*loaded).encode()==A::loot(playable).encode(),"Production crafted equipment/RNG failed save/load");
        check(rules.equipmentEffect(loaded->party().character(1),tt::EquipmentPassive::Physical)==5,"Loaded production armor passive is not active");
        auto findRecipe=[&](const std::string& id)->const tt::CraftRecipe&{
            const auto found=std::find_if(catalog.recipes().begin(),catalog.recipes().end(),[&](const auto& recipe){return recipe.id==id;});
            check(found!=catalog.recipes().end(),"Required production UI recipe missing");return *found;
        };
        A::prepareRecipe(playable,findRecipe("V4-396"));
        tt::test::writePpm(output/"production-two-materials.ppm",playable.render());
        for(unsigned i=0;i<4;++i)A::step(playable,tt::InputAction::Cancel);
        A::prepareRecipe(playable,findRecipe("V4-381"),true);
        const auto mount=playable.party().encode(),materials=A::bag(playable).snapshot();
        tt::test::writePpm(output/"production-mounted-confirm.ppm",playable.render());
        A::step(playable,tt::InputAction::Cancel);
        check(playable.party().encode()==mount&&A::bag(playable).snapshot()==materials,"Cancelling mounted recipe changed mount or bag");
        A::step(playable,tt::InputAction::Confirm);A::step(playable,tt::InputAction::Confirm);
        check(A::bag(playable).quantity(381)==1&&!playable.party().character(1).equipment[4],"Confirmed shop recipe failed to consume equipped mount");
    }
    auto data=tt::ResourceBundle(base).json("economy.json");
    data["recipes"]=tt::Json::array({{{"id","isolated-test-shield"},{"product",{{"item",178},{"quantity",1}}},
        {"materials",tt::Json::array({{{"item",177},{"quantity",1}},{{"item",176},{"quantity",1}}})},{"gold",40}}});
    data["drops"]=tt::Json::array({{{"enemy",1},{"entries",tt::Json::array({{{"item",177},{"quantity",1},{"chance",10000}}})}},
        {{"enemy",2},{"entries",tt::Json::array({{{"item",1},{"quantity",1},{"chance",5000}},{{"item",2},{"quantity",1},{"chance",5000}}})}},
        {{"enemy",3},{"entries",tt::Json::array({{{"item",1},{"quantity",1},{"chance",1}}})}}});
    data["first_wins"].push_back({{"enemy",1},{"item",2},{"quantity",1}});
    const auto root=tt::test::sourceFixtureBundle(base,output/"content",{{"schema",2},{"resources",{{"economy.json",data}}}});
    tt::Content content(root);const auto& economy=content.economy();uint32_t random=0;
    tt::OriginalInventory fallback(content);uint32_t fallbackGold=0;
    check(fallback.transact({},{{1,1},{2,1}},0,fallbackGold)==tt::InventoryResult::Success,"Fallback materials unavailable");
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
    using A=tt::WorldScenarioTestAccess;tt::WorldSession world(content);
    {
        tt::WorldSession second(content);
        check(&A::catalog(world)==&economy && &A::catalog(second)==&economy,"World sessions did not share the Content economy catalog");
    }
    A::stabilize(world);
    const auto defeated=A::finishBattle(world,tt::BattlePhase::Victory);
    check(A::bag(world).quantity(177)==defeated&&!world.fieldInteraction().active(),"Victory did not deliver per-enemy rewards through battle settlement");
    check(A::loot(world).firstWins.count(1)==1&&A::bag(world).quantity(2)==1,"First victory did not commit its one-time reward");
    // Construct an over-limit save to exercise the existing victory cap rule.
    A::stabilize(world);A::gold(world)=UINT32_MAX-9;
    auto rejectedGold=A::gold(world);auto oldTransfer=A::bag(world);
    check(oldTransfer.transact({},{{177,1}},0,rejectedGold)==tt::InventoryResult::GoldLimit,
        "Former loot transfer did not reproduce the gold-limit rejection");
    world.saveFile(output/"overcap-gold-save.json");
    auto overcap=tt::WorldSession::fromSave(content,output/"overcap-gold-save.json");
    const auto overcapDefeated=A::finishBattle(*overcap,tt::BattlePhase::Victory);
    check(A::gold(*overcap)==9999999u&&A::bag(*overcap).quantity(177)==overcapDefeated&&A::loot(*overcap).pending.empty(),
        "Persisted over-limit gold blocked or lost battle loot");
    A::stabilize(world);A::finishBattle(world,tt::BattlePhase::Victory);
    tt::test::writePpm(output/"loot.ppm",A::lastLootImage);
    const auto state=A::loot(world).encode(),stock=A::bag(world).snapshot();A::rejectReplay(world);
    check(A::loot(world).encode()==state&&A::bag(world).snapshot()==stock,"Repeated commit changed drops");
    A::closeReceipt(world);check(A::bag(world).add(176),"Second fixture material unavailable");
    const auto stocked=A::bag(world).snapshot();
    A::selectRecipe(world,economy.recipes().front());tt::test::writePpm(output/"craft-confirm.ppm",world.render());
    check(!world.canSave(),"Shop forge allowed an unstable save");
    A::step(world,tt::InputAction::South);A::step(world,tt::InputAction::Confirm);
    check(A::bag(world).snapshot()==stocked&&A::gold(world)==100,"Craft cancel charged materials or gold");
    A::step(world,tt::InputAction::Confirm);A::step(world,tt::InputAction::Confirm);
    check(A::bag(world).quantity(177)==defeated-1&&A::bag(world).quantity(176)==0&&A::bag(world).quantity(178)==1&&A::gold(world)==60,"Shop forging did not commit recipe");
    tt::test::writePpm(output/"craft-success.ppm",world.render());
    A::step(world,tt::InputAction::Confirm);check(A::bag(world).quantity(178)==1&&A::gold(world)==60,"Receipt confirm repeated crafting");
    const auto made=A::bag(world).snapshot();
    check(economy.craftPair(177,176,A::bag(world),A::gold(world))==tt::InventoryResult::MissingItems&&A::bag(world).snapshot()==made&&A::gold(world)==60,
        "Missing material craft did not reject atomically");
    for(unsigned i=0;i<6;++i)A::step(world,tt::InputAction::Cancel);
    check(!A::ui(world).active()&&world.canSave(),"Forge did not return to stable field");
    A::equipProduct(world);
    world.saveFile(output/"crafted-save.json");auto restored=tt::WorldSession::fromSave(content,output/"crafted-save.json");
    check(A::bag(*restored).snapshot()==A::bag(world).snapshot()&&A::loot(*restored).encode()==A::loot(world).encode(),"Crafted inventory/RNG did not survive file roundtrip");
    check(restored->party().character(1).equipment[1]==178,"Equipped crafted shield did not survive save/load");
    auto invalid=world.checkpoint();invalid["loot"]["random"]=-1;
    rejects([&]{tt::WorldSession::fromCheckpoint(content,invalid);});
    invalid=world.checkpoint();invalid["loot"]["pending"]=tt::Json::array({{{"item",65535},{"quantity",1}}});
    rejects([&]{tt::WorldSession::fromCheckpoint(content,invalid);});
    invalid=world.checkpoint();invalid["version"]=4;rejects([&]{tt::WorldSession::fromCheckpoint(content,invalid);});
    for(bool full:{false,true}){
        A::stabilize(world);
        if(full)tt::test::fillInventorySlots(A::bag(world),1,99);
        tt::test::overlayInventorySlots(A::bag(world),{{0,{177,uint8_t(full?99:2)}},{1,{176,uint8_t(full?99:1)}}});
        A::gold(world)=full?100:0;
        const auto before=A::bag(world).snapshot();const auto cash=A::gold(world);
        A::selectRecipe(world,economy.recipes().front());A::step(world,tt::InputAction::Confirm);
        check(A::ui(world).shopState().notice==(full?"full":"poor"),"Craft failure reason incorrect");
        check(A::bag(world).snapshot()==before&&A::gold(world)==cash,"Failed shop crafting changed state");
        tt::test::writePpm(output/(full?"craft-full.ppm":"craft-poor.ppm"),world.render());
    }
    for(bool reserve:{false,true}){
        A::stabilize(world);
        tt::test::installInventorySlots(A::bag(world),{{0,{177,uint8_t(reserve?2:1)}},{1,{176,1}}});
        A::selectRecipe(world,economy.recipes().front());
        std::optional<tt::ItemReservation> reservation;
        if(reserve){
            reservation=A::bag(world).reserve(0);
            check(bool(reservation),"Could not reserve the selected forge material");
        }else A::bag(world).discard(0);
        const auto before=A::bag(world).snapshot(),party=world.party().encode();
        const auto cash=A::gold(world);
        A::step(world,tt::InputAction::Confirm);
        check(A::ui(world).shopState().notice==(reserve?"invalid":"missing")&&
              A::bag(world).snapshot()==before&&world.party().encode()==party&&A::gold(world)==cash,
              "Forge did not reject unavailable selected materials atomically");
        if(reservation)A::bag(world).release(*reservation);
    }
    A::stabilize(world);tt::test::fillInventorySlots(A::bag(world),1,99);
    tt::test::overlayInventorySlots(A::bag(world),{{1,{2,99}}});
    uint32_t expectedRandom=7;
    for(unsigned i=0;i<defeated;++i)expectedRandom=expectedRandom*1664525u+1013904223u;
    A::finishBattle(world,tt::BattlePhase::Victory,0,0,7);
    const auto& deferred=A::loot(world).pending;
    check(deferred.size()==2&&deferred[0].item==177&&deferred[0].quantity==defeated&&
          deferred[1].item==2&&deferred[1].quantity==1&&A::loot(world).firstWins.count(1)==1,
          "Full bag lost deferred drops or the first-win reward");
    check(A::loot(world).random==expectedRandom,"Full bag did not publish the prepared random state");
    A::rejectReplay(world);
    tt::test::writePpm(output/"loot-full.ppm",A::lastLootImage);A::closeReceipt(world);
    world.saveFile(output/"pending-save.json");restored=tt::WorldSession::fromSave(content,output/"pending-save.json");
    check(A::loot(*restored).encode()==A::loot(world).encode(),"Pending rewards did not survive save/load");
    A::bag(*restored).discard(0);
    check(A::bag(*restored).consume(1),"Could not make room for the deferred first-win reward");
    A::finishBattle(*restored,tt::BattlePhase::Victory);
    check(A::loot(*restored).pending.empty()&&A::bag(*restored).quantity(177)==defeated*2,"Next victory did not deliver deferred and current loot");
    A::rejectReplay(*restored);
    check(A::bag(*restored).quantity(177)==defeated*2,"Battle claim replay duplicated loot");
    A::stabilize(world);A::finishBattle(world,tt::BattlePhase::Victory,0,0,std::nullopt,true);
    check(A::bag(world).quantity(177)==defeated-1,"Escaped enemy incorrectly received a defeated-enemy roll");
    for(auto outcome:{tt::BattlePhase::Defeat,tt::BattlePhase::Escaped}){
        A::stabilize(world);const auto before=A::loot(world).encode(),stock=A::bag(world).snapshot();
        const auto gold=A::gold(world);A::finishBattle(world,outcome);
        check(A::bag(world).snapshot()==stock&&A::loot(world).encode()==before&&A::gold(world)==gold,
              "Non-victory awarded loot or advanced RNG");
    }
    A::rejectStaleLoot(world,true);
    A::rejectStaleLoot(world,false);
    A::stabilize(world);tt::test::installInventorySlots(A::bag(world),{});A::gold(world)=0;
    check(A::bag(world).transact({},{{1,1},{2,1}},0,A::gold(world))==tt::InventoryResult::Success,"Cannot prepare fallback UI materials");
    A::selectForge(world);const auto first=economy.selectableMaterials(A::bag(world),&world.party());
    check(first.size()==2&&first[0]==1&&first[1]==2,"Zero-quantity items leaked into forge list");
    A::step(world,tt::InputAction::Confirm);check(A::ui(world).shopState().firstMaterial==1,"Fallback first material not selectable");
    const auto second=economy.selectableMaterials(A::bag(world),&world.party(),1);
    check(second.size()==1&&second[0]==2,"Fallback second material not selectable");
    A::step(world,tt::InputAction::Confirm);check(A::ui(world).shopState().stage==tt::ShopStage::CraftConfirm,"Fallback preview not reached");
    tt::test::writePpm(output/"fallback-confirm.ppm",world.render());
    A::step(world,tt::InputAction::Confirm);
    check(A::bag(world).quantity(12)==2&&A::bag(world).quantity(1)==0&&A::bag(world).quantity(2)==0,
        "Fallback UI did not create two recovery medicines");
    std::cout<<"PASS drop-to-shop-crafting, cancel/failure/replay, deferred reward claim and file save/load; isolated recipe/outcome fixtures\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
