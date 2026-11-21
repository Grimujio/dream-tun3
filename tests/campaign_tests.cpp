#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "inventory_fixture.hpp"
#include <functional>
#include <iostream>

namespace tt {
struct WorldScenarioTestAccess {
    static void prepare(WorldSession& w,bool full=false){
        // Explicit component party/bag setup, before the source opening runs.
        w.newGame();
        auto party=w.roster;
        for(unsigned id:{2u,3u})party.recruit(id);
        w.commitPartyChange(party.snapshot());w.audioRequests.clear();
        if(full)tt::test::fillInventorySlots(w.inventory,1,255);
    }
    static unsigned quantity(const WorldSession& w,unsigned id){return w.inventory.quantity(id);}
    static void faceEntry(WorldSession& w){const auto actor=w.leader();auto position=actor.position;position.x=32;position.y=0;position.direction=1;position.pose=4;w.instances.setPosition(actor.name,position);}
    static bool consumedEvenWhenEligible(WorldSession& w){
        const auto setClaimed=[&](unsigned value){
            std::string next;
            w.executeEventAction({{"op","set_variable"},{"key",u8"补给任务/领取"}},value,next);
        };
        setClaimed(0);
        const bool skipped=w.campaign.trigger("ready",262,0,0,w.roster,w.inventory).empty();
        setClaimed(1);
        return skipped;
    }
    static bool characterCondition(WorldSession& w,bool recruit){
        if(recruit){
            w.roster.recruit(8);
            auto party=w.roster.snapshot();party.formation={1,0,0,0,8,0,0,0};w.commitPartyChange(std::move(party));
        }
        return w.campaign.matches({{"all",Json::array({Json{{"in_party",1}},Json{{"in_party",8}},Json{{"not",Json{{"active",8}}}}})}},w.roster,w.inventory);
    }
    static void battleCase(WorldSession& w,bool defeated){
        // A separate explicit defeat fixture; production opponents and rules stay intact.
        auto& battle=const_cast<OriginalBattle&>(w.battle());
        if(defeated)for(unsigned i=0;i<4;++i)if(battle.state.party[i].id){battle.state.units[i].knockOut();}
    }
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Operation>void rejects(Operation action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid campaign state accepted");}
unsigned value(const tt::WorldSession& world,const std::string& key){return world.storyProgress().variable(u8"补给任务/"+key);}
void finishTask(tt::WorldSession& world){
    for(unsigned frame=0;frame<5000&&world.failure().empty();++frame){
        world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        if((value(world,"领取")||value(world,"失败"))&&world.canSave())return;
    }
    throw std::runtime_error("Independent task did not return to stable field: "+world.failure());
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content compiled-campaign isolated-output");const auto source=tt::fs::u8path(argv[1]),compiled=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    const auto fixture=tt::readJson(compiled);const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    const auto originalRegistry=tt::readJson(root/"character_packages.json");
    tt::Content content(root);tt::WorldSession world(content);tt::WorldScenarioTestAccess::prepare(world);const auto party=world.party().encode();
    finishTask(world);check(value(world,"领取")==1&&value(world,"失败")==0,"Named condition/reward branch failed");
    check(tt::WorldScenarioTestAccess::quantity(world,45)==1,"Task reward was lost or duplicated");check(world.party().encode()==party,"Task altered permanent formation/records");
    const auto checkpoint=world.checkpoint();check(checkpoint.at("version")==7&&checkpoint.at("campaign").at("consumed").size()==1,"Campaign checkpoint version/once trigger missing");
    const auto consumed=checkpoint.at("campaign").at("consumed").at(0).get<std::string>();
    check(world.storyProgress().triggerConsumed(consumed),"Ready event did not consume its named trigger");
    world.saveFile(output/"task.json");auto restored=tt::WorldSession::fromSave(content,output/"task.json");
    for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
    check(restored->checkpoint().at("campaign")==checkpoint.at("campaign")&&tt::WorldScenarioTestAccess::quantity(*restored,45)==1,"Loaded task replayed reward or lost progress");
    check(restored->storyProgress().triggerConsumed(consumed),"Named trigger consumption was not restored");
    check(tt::WorldScenarioTestAccess::consumedEvenWhenEligible(*restored),"Loaded once-trigger relied only on its progress condition");
    auto bad=checkpoint;bad["campaign"]["state"]["不存在"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back("不存在");rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back(bad["campaign"]["consumed"][0]);rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["state"]["补给任务/领取"]=-1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["version"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    // Stable input activates the spatial interaction trigger, then ordinary combat runs.
    tt::WorldScenarioTestAccess::faceEntry(*restored);restored->step(tt::InputActions{});restored->step(tt::InputAction::Confirm);restored->step(tt::InputActions{});check(restored->battling(),"Named battle event did not enter battle");
    for(unsigned frame=0;frame<30000&&(!restored->canSave()||!value(*restored,"战果"))&&restored->failure().empty();++frame)restored->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(restored->failure().empty()&&restored->canSave()&&value(*restored,"战果")==1,"Normal-clock task battle did not follow victory branch: "+restored->failure());
    auto defeat=tt::WorldSession::fromCheckpoint(content,checkpoint);tt::WorldScenarioTestAccess::faceEntry(*defeat);defeat->step(tt::InputActions{});defeat->step(tt::InputAction::Confirm);defeat->step(tt::InputActions{});check(defeat->battling(),"Defeat fixture did not enter battle");
    tt::WorldScenarioTestAccess::battleCase(*defeat,true);
    for(unsigned frame=0;frame<5000&&!defeat->canSave()&&defeat->failure().empty();++frame)defeat->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(defeat->failure().empty()&&defeat->canSave()&&value(*defeat,"战果")==2&&!defeat->finished(),"Explicit task defeat did not resume configured branch");
    tt::WorldSession full(content);tt::WorldScenarioTestAccess::prepare(full,true);finishTask(full);
    check(value(full,"领取")==0&&value(full,"失败")==1&&tt::WorldScenarioTestAccess::quantity(full,45)==0,"Full bag incorrectly completed/rewarded task");
    tt::WorldSession conditions(content);tt::WorldScenarioTestAccess::prepare(conditions);
    check(!tt::WorldScenarioTestAccess::characterCondition(conditions,false)&&tt::WorldScenarioTestAccess::characterCondition(conditions,true),"Campaign two-character ownership/active conditions bypassed permanent roster");
    check(tt::readJson(root/"character_packages.json")==originalRegistry,"Independent task changed character-package manifest");
    world.newGame();check(value(world,"领取")==0&&!world.storyProgress().triggerConsumed(consumed),"New game retained task progress");
    std::cout<<"PASS constructed named task, dialogue, scene transition, rewards/failure, normal battle victory, explicit defeat, v7 save and once-trigger restoration; no natural-route claim\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
