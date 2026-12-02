#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
#include <iostream>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
bool learned(const tt::WorldSession& world,unsigned tactic){const auto& slots=world.party().character(1).tactics;return std::find(slots.begin(),slots.end(),tactic)!=slots.end();}
tt::Json inventorySnapshot(const tt::WorldSession& world){return world.observe().at("inventory");}
unsigned gold(const tt::WorldSession& world){return world.observe().at("gold").get<unsigned>();}
void fullBag(tt::WorldSession& world){
    for(const auto item:world.merchantStock("shop_000")){
        if(world.buyFromMerchant("shop_000",item,99)!=tt::InventoryResult::Success)
            throw std::runtime_error("Free merchant fixture could not fill the bag; item="+std::to_string(item));
    }
}
std::vector<std::uint32_t> keyPage(tt::WorldSession& world){
    world.step(tt::InputAction::Menu);
    for(unsigned step=0;step<4;++step)world.step(tt::InputAction::South);
    world.step(tt::InputAction::Confirm);
    auto pixels=world.render();
    world.step(tt::InputAction::Cancel);
    world.step(tt::InputAction::Cancel);
    return pixels;
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content reward-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);
    auto definition=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    const auto& graph=definition.at("resources").at("original_events.json");
    unsigned cash=0;
    for(const auto& node:graph.at("nodes"))
        if(node.at("op")=="reward"&&node.at("reward").at("kind")=="cash")cash=node.at("reward").at("amount").get<unsigned>();
    check(cash,"Authored cash reward is missing");
    // Explicit chest collision fixture, part of this scenario's resource identity.
    auto inventory=tt::ResourceBundle(source).json("original_inventory.json");
    inventory["treasures"]["objects"].push_back({{"map",graph.at("start").at("map")},{"cell",0},{"flag",42*32+31},{"reward",{{"kind","item"},{"id",9}}}});
    auto itemsDoc=tt::ResourceBundle(source).json("items.json");
    auto shopsDoc=tt::ResourceBundle(source).json("shops.json");
    // Free merchant fixture: 254 distinct items at no cost, leaving out the reward item so that it
    // is still a new kind when the bag is full.
    tt::Json freeItems=tt::Json::array();
    for(auto& item:itemsDoc.at("items")){
        if(freeItems.size()>=254)break;
        const auto id=item.at("id").get<unsigned>();
        if(id!=9){
            freeItems.push_back(id);
            item.at("price")=0;
        }
    }
    check(freeItems.size()==254,"Free merchant fixture lacks distinct stock");
    shopsDoc["shops"].at("shop_000")=std::move(freeItems);
    definition["resources"]["original_inventory.json"]=inventory;
    definition["resources"]["items.json"]=itemsDoc;
    definition["resources"]["shops.json"]=shopsDoc;
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",definition);
    tt::Content content(root);const unsigned tactic=definition.at("rewards").at("新计策").at("id");
    tt::WorldSession withoutKey(content);withoutKey.newGame();
    const auto emptyKeyPage=keyPage(withoutKey);
    unsigned observations=0;
    for(unsigned scenario=0;scenario<3;++scenario){
        const bool cancel=scenario==1,full=scenario==2;
        tt::WorldSession world(content);world.newGame();
        if(full)fullBag(world);
        const auto before=inventorySnapshot(world);const auto cashBefore=gold(world);
        bool done=false,sawTactic=false;
        for(unsigned frame=0;frame<5000;++frame){
            const auto& ui=world.fieldInteraction();
            if(ui.active()){
                ++observations;
                if(ui.current().reward.kind==tt::RewardKind::Tactic){sawTactic=true;check(!world.canSave(),"Reward recipient selection allowed an unstable save");}
            }
            const auto pressed=(frame%4==0&&ui.active())?(cancel&&ui.current().reward.kind==tt::RewardKind::Tactic?tt::InputAction::Cancel:tt::InputAction::Confirm):tt::InputActions{};
            world.step(pressed);
            if(world.canSave()&&world.storyProgress().encode().at("state").at("主线/领取")==1){done=true;break;}
        }
        check(done&&sawTactic,"Authored reward route did not finish");
        const auto after=inventorySnapshot(world);
        check(tt::test::inventoryQuantity(world,9)==unsigned(!full),"Reward full-bag behavior changed");
        check(gold(world)==cashBefore+cash,"Authored cash reward changed amount");
        const auto keys=world.menuPresentation().keyItems;
        check(keys.size()==36&&!keys.front().empty()&&keys.front().id==1,"Authored key reward missing from the key-item view");
        const auto authoredKeyPage=keyPage(world);
        check(authoredKeyPage.size()==emptyKeyPage.size()&&std::mismatch(emptyKeyPage.begin(),emptyKeyPage.end(),authoredKeyPage.begin()).first!=emptyKeyPage.end(),
              "Key-item page did not display the authored key");
        check(learned(world,tactic)==!cancel,"Tactic recipient accept/cancel behavior changed");
        check(after.at("collected")==before.at("collected"),"Task reward consumed an unrelated world treasure");
        const auto checkpoint=world.checkpoint();const auto save=output/("reward-"+std::to_string(scenario)+".json");
        world.saveFile(save);auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
        check(restored->canSave(),"Reward save did not remain stable");
        check(inventorySnapshot(*restored)==after&&gold(*restored)==cashBefore+cash&&learned(*restored,tactic)==!cancel,"Reward replayed or was lost after restoring");
        check(restored->storyProgress().encode()==checkpoint.at("campaign"),"Reward progress changed on restoration");
    }
    std::cout<<"PASS source-authored mainline/task item, cash, key and tactic rewards, real recipient/cancel input, full-bag fixture, synthetic chest collision isolation and checkpoint restoration; "<<observations<<" UI observations; not a natural full route\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
