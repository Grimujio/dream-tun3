#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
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
        if(full)for(auto& stack:w.inventory.bag)stack={1,255};
    }
    static Json campaignState(const WorldSession& w){return w.campaign.encode();}
    static unsigned quantity(const WorldSession& w,unsigned id){return w.inventory.quantity(id);}
    static void faceEntry(WorldSession& w){const auto actor=w.leader();auto position=actor.position;position.x=32;position.y=0;position.direction=1;position.pose=4;w.instances.setPosition(actor.name,position);}
    static bool consumedEvenWhenEligible(WorldSession& w){
        w.campaign.set("补给任务/领取",0);
        const bool skipped=w.campaign.trigger("ready",262,0,0,w.roster,w.inventory).empty();
        w.campaign.set("补给任务/领取",1);return skipped;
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
        if(defeated)for(unsigned i=0;i<4;++i)if(battle.state.party[i].id){battle.state.party[i].hp=0;battle.state.units[i].hp=0;battle.state.units[i].flags|=64;}
    }
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Operation>void rejects(Operation action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid campaign state accepted");}
unsigned value(const tt::WorldSession& world,const std::string& key){return tt::WorldScenarioTestAccess::campaignState(world).at("state").at("补给任务/"+key);}
void finishTask(tt::WorldSession& world){
    for(unsigned frame=0;frame<5000&&world.failure().empty();++frame){
        world.step(frame%17==0?64:0);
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
    world.saveFile(output/"task.json");auto restored=tt::WorldSession::fromSave(content,output/"task.json");
    for(unsigned frame=0;frame<60;++frame)restored->step(0);
    check(restored->checkpoint().at("campaign")==checkpoint.at("campaign")&&tt::WorldScenarioTestAccess::quantity(*restored,45)==1,"Loaded task replayed reward or lost progress");
    check(tt::WorldScenarioTestAccess::consumedEvenWhenEligible(*restored),"Loaded once-trigger relied only on its progress condition");
    auto bad=checkpoint;bad["campaign"]["state"]["不存在"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back("不存在");rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back(bad["campaign"]["consumed"][0]);rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["state"]["补给任务/领取"]=-1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["version"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    // Stable input activates the spatial interaction trigger, then ordinary combat runs.
    tt::WorldScenarioTestAccess::faceEntry(*restored);restored->step(0);restored->step(64);restored->step(0);check(restored->battling(),"Named battle event did not enter battle");
    for(unsigned frame=0;frame<30000&&(!restored->canSave()||!value(*restored,"战果"))&&restored->failure().empty();++frame)restored->step(frame%17==0?64:0);
    check(restored->failure().empty()&&restored->canSave()&&value(*restored,"战果")==1,"Normal-clock task battle did not follow victory branch: "+restored->failure());
    auto defeat=tt::WorldSession::fromCheckpoint(content,checkpoint);tt::WorldScenarioTestAccess::faceEntry(*defeat);defeat->step(0);defeat->step(64);defeat->step(0);check(defeat->battling(),"Defeat fixture did not enter battle");
    tt::WorldScenarioTestAccess::battleCase(*defeat,true);
    for(unsigned frame=0;frame<5000&&!defeat->canSave()&&defeat->failure().empty();++frame)defeat->step(frame%17==0?64:0);
    check(defeat->failure().empty()&&defeat->canSave()&&value(*defeat,"战果")==2&&!defeat->finished(),"Explicit task defeat did not resume configured branch");
    tt::WorldSession full(content);tt::WorldScenarioTestAccess::prepare(full,true);finishTask(full);
    check(value(full,"领取")==0&&value(full,"失败")==1&&tt::WorldScenarioTestAccess::quantity(full,45)==0,"Full bag incorrectly completed/rewarded task");
    tt::WorldSession conditions(content);tt::WorldScenarioTestAccess::prepare(conditions);
    check(!tt::WorldScenarioTestAccess::characterCondition(conditions,false)&&tt::WorldScenarioTestAccess::characterCondition(conditions,true),"Campaign two-character ownership/active conditions bypassed permanent roster");
    check(tt::readJson(root/"character_packages.json")==originalRegistry,"Independent task changed character-package manifest");
    auto invalid=fixture;invalid["resources"]["story_campaign.json"]["nodes"]["补给任务/领取补给/检查"]["yes"]="不存在";
    const auto badRoot=tt::test::sourceFixtureBundle(source,output/"bad-edge",invalid);
    tt::ResourceBundle(badRoot).json("story_campaign.json");
    rejects([&]{tt::Content badContent(badRoot);tt::WorldSession candidate(badContent);});
    world.newGame();check(value(world,"领取")==0&&tt::WorldScenarioTestAccess::campaignState(world).at("consumed").empty(),"New game retained task progress");
    std::cout<<"PASS constructed named task, dialogue, scene transition, rewards/failure, normal battle victory, explicit defeat, v7 save and once-trigger restoration; no natural-route claim\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
