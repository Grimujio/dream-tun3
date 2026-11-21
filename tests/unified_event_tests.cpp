#include "tt/world/session.hpp"
#include "tt/story/event_schema.hpp"
#include "source_fixture_bundle.hpp"
#include <functional>
#include <iostream>

namespace tt {
struct WorldScenarioTestAccess {
    static Json state(const WorldSession& w){return w.campaign.encode();}
    static unsigned quantity(const WorldSession& w,unsigned id){return w.inventory.quantity(id);}
    static void defeatFixture(WorldSession& w){
        // Explicit losing-battle fixture only; no progress, rules or opponents changed.
        auto& battle=const_cast<OriginalBattle&>(w.battle());
        for(unsigned i=0;i<4;++i)if(battle.state.party[i].id){battle.state.units[i].knockOut();}
    }
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool bad=false;try{action();}catch(const std::exception&){bad=true;}check(bad,"Invalid linked campaign accepted");}
unsigned value(const tt::WorldSession& world,const std::string& key){return tt::WorldScenarioTestAccess::state(world).at("state").at(key);}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content unified-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]);const auto definition=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    const auto& nodes=definition.at("resources").at("original_events.json").at("nodes");
    const auto& move=nodes.at(u8"主线/主线扩展/并行");
    check(tt::validateEventNodeShape(move)=="move_actors"&&tt::eventExecutor("move_actors")==tt::EventExecutor::Event,
          "Generated movement contract did not match the compiled story");
    auto invalid=move;invalid["targets"]=true;
    rejects([&]{tt::validateEventNodeShape(invalid);});
    invalid=move;invalid.erase("speed");
    rejects([&]{tt::validateEventNodeShape(invalid);});
    invalid=move;invalid["unexpected"]=0;
    rejects([&]{tt::validateEventNodeShape(invalid);});
    const auto output=tt::fs::u8path(argv[3]);
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",definition);
    const auto originalNodes=tt::ResourceBundle(source).json("original_events.json").at("nodes");
    tt::Content content(root);unsigned castFrames=0,totalFrames=0;
    for(unsigned scenario=0;scenario<3;++scenario){
        const bool chooseNo=scenario==1,lose=scenario==2;tt::WorldSession world(content);world.newGame();
        bool choice=false,cast=false,battle=false,imported=false,injected=false,done=false;tt::Json permanent;
        for(unsigned frame=0;frame<60000&&world.failure().empty();++frame){
            if(world.message().choice){world.step(tt::InputActions{});world.step(chooseNo?tt::InputAction::South:tt::InputAction::North);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);choice=true;totalFrames+=4;}
            else {world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});++totalFrames;}
            if(world.sceneActors().contains("主线/actors/领军")){
                check(world.sceneActors().contains("主线/actors/来客"),"Mainline cast lost second actor");
                if(!cast)permanent=world.party().encode();
                check(world.party().encode()==permanent,"Mainline cast/movement changed permanent records");cast=true;++castFrames;
            }
            if(originalNodes.contains(world.eventNode()))imported=true;
            if(world.battling()){
                battle=true;
                if(lose&&!injected){tt::WorldScenarioTestAccess::defeatFixture(world);injected=true;}
            }
            if(world.canSave()&&((chooseNo&&value(world,"主线/入口")==3)||(!chooseNo&&value(world,"主线/战果")!=0))){done=true;break;}
        }
        check(world.failure().empty(),world.failure());check(done&&cast&&choice&&imported,"Configured mainline/task round trip did not finish");
        check(!world.sceneActors().contains("主线/actors/领军")&&!world.sceneActors().contains("主线/actors/来客"),"Linked event retained temporary cast");
        check(value(world,"接续/到达")==unsigned(!chooseNo)&&value(world,"回访/到达")==unsigned(!chooseNo),"Cross-package handoff skipped or repeated a module");
        check(tt::WorldScenarioTestAccess::quantity(world,45)==unsigned(!chooseNo),"Linked source reward changed or duplicated");
        check(battle==!chooseNo,"Named mainline battle trigger mismatch");
        if(!chooseNo)check(value(world,"主线/战果")==unsigned(lose?2:1)&&value(world,"主线/复核")==1,"Mainline battle/ready-trigger branch failed");
        const auto checkpoint=world.checkpoint();check(checkpoint.at("version")==7,"Unified progress not saved as version 7");
        const auto save=output/("scenario-"+std::to_string(scenario)+".json");world.saveFile(save);auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
        check(restored->failure().empty()&&restored->canSave()&&tt::WorldScenarioTestAccess::state(*restored)==checkpoint.at("campaign"),"Restored linked event repeated triggers or lost progress");
        check(tt::WorldScenarioTestAccess::quantity(*restored,45)==unsigned(!chooseNo),"Restored linked event repeated its reward");
    }
    const auto missing=tt::test::sourceFixtureBundle(source,output/"missing-campaign",definition);
    tt::fs::remove(missing/"story_campaign.json");
    rejects([&]{tt::Content badContent(missing);tt::WorldSession candidate(badContent);});
    std::cout<<"PASS unified mainline/two-module round trip through normal newGame/input, actual yes/no, native cast/move, reward, normal battle victory and explicit defeat fixture, v7 saves; "<<castFrames<<" cast observations, "<<totalFrames<<" input updates; not a full natural route\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
