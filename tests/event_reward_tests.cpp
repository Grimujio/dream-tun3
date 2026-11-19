#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "inventory_fixture.hpp"
#include <algorithm>
#include <iostream>

namespace tt {
struct WorldScenarioTestAccess {
    static Json state(const WorldSession& w){return w.campaign.encode();}
    static Json inventory(const WorldSession& w){return w.inventory.snapshot();}
    static unsigned gold(const WorldSession& w){return w.gold;}
    static unsigned cash(const WorldSession& w){return w.inventory.definitions.at("cash_rewards").at(0);}
    static void fullBag(WorldSession& w){tt::test::fillInventorySlots(w.inventory,1,99);}
    static unsigned quantity(const WorldSession& w){return w.inventory.quantity(45);}
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
bool learned(const tt::WorldSession& world,unsigned tactic){const auto& slots=world.party().character(1).tactics;return std::find(slots.begin(),slots.end(),tactic)!=slots.end();}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content reward-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);
    auto definition=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    const auto& graph=definition.at("resources").at("original_events.json");
    // Explicit chest collision fixture, part of this scenario's resource identity.
    auto inventory=tt::ResourceBundle(source).json("original_inventory.json");
    inventory["treasures"]["objects"].push_back({{"map_id",graph.at("start").at("map")},{"cell_index",0},{"collection_group",42},{"collection_bit",31}});
    definition["resources"]["original_inventory.json"]=inventory;
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",definition);
    tt::Content content(root);const unsigned tactic=definition.at("rewards").at("新计策").at("id");
    unsigned observations=0;
    for(unsigned scenario=0;scenario<3;++scenario){
        const bool cancel=scenario==1,full=scenario==2;
        tt::WorldSession world(content);world.newGame();
        if(full)tt::WorldScenarioTestAccess::fullBag(world);
        const auto before=tt::WorldScenarioTestAccess::inventory(world);const auto gold=tt::WorldScenarioTestAccess::gold(world);
        const auto cash=tt::WorldScenarioTestAccess::cash(world);bool done=false,sawTactic=false;
        for(unsigned frame=0;frame<5000&&world.failure().empty();++frame){
            const auto& ui=world.fieldInteraction();
            if(ui.active()){
                ++observations;const auto kind=ui.current().value&0xf000;
                if(kind==0x2000){sawTactic=true;check(!world.canSave(),"Reward recipient selection allowed an unstable save");}
            }
            const auto pressed=(frame%4==0&&ui.active())?uint8_t(cancel&&(ui.current().value&0xf000)==0x2000?16:64):uint8_t(0);
            world.step(pressed);
            if(world.canSave()&&tt::WorldScenarioTestAccess::state(world).at("state").at("主线/领取")==1){done=true;break;}
        }
        check(world.failure().empty(),world.failure());check(done&&sawTactic,"Authored reward route did not finish");
        const auto after=tt::WorldScenarioTestAccess::inventory(world);
        check(tt::WorldScenarioTestAccess::quantity(world)==unsigned(!full),"Reward full-bag behavior changed");
        check(tt::WorldScenarioTestAccess::gold(world)==gold+cash,"Authored cash reward changed amount");
        check(after.at("keys")[0]==1,"Authored key reward missing");
        check(learned(world,tactic)==!cancel,"Tactic recipient accept/cancel behavior changed");
        check(after.at("collected")==before.at("collected"),"Task reward consumed an unrelated world treasure");
        const auto checkpoint=world.checkpoint();const auto save=output/("reward-"+std::to_string(scenario)+".json");
        world.saveFile(save);auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(0);
        check(restored->canSave()&&restored->failure().empty(),"Reward save did not remain stable");
        check(tt::WorldScenarioTestAccess::inventory(*restored)==after&&tt::WorldScenarioTestAccess::gold(*restored)==gold+cash&&learned(*restored,tactic)==!cancel,"Reward replayed or was lost after restoring");
        check(tt::WorldScenarioTestAccess::state(*restored)==checkpoint.at("campaign"),"Reward progress changed on restoration");
    }
    for(unsigned bad:{0x1000u|4094u,0x2000u|255u,0x4000u|10u,0x8000u|10u,0x3000u|1u}){
        auto broken=definition;broken["resources"]["story_campaign.json"]["nodes"]["奖励任务/领取/凭证"]["value"]=bad;
        const auto badRoot=tt::test::sourceFixtureBundle(source,output/("invalid-"+std::to_string(bad)),broken);
        tt::ResourceBundle(badRoot).json("story_campaign.json");
        bool rejected=false;try{tt::Content badContent(badRoot);tt::WorldSession candidate(badContent);}catch(const std::exception&){rejected=true;}
        check(rejected,"Invalid compiled reward accepted: "+std::to_string(bad));
    }
    std::cout<<"PASS source-authored mainline/task item, cash, key and tactic rewards, real recipient/cancel input, full-bag fixture, synthetic chest collision isolation, v7 saves and rejected bad resources; "<<observations<<" UI observations; not a natural full route\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
