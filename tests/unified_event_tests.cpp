#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/story/event_schema.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <functional>
#include <iostream>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool bad=false;try{action();}catch(const std::exception&){bad=true;}check(bad,"Invalid linked campaign accepted");}
unsigned value(const tt::WorldSession& world,const std::string& key){return world.storyProgress().variable(key);}
unsigned quantity(const tt::WorldSession& world,unsigned id){return tt::test::inventoryQuantity(world,id);}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content unified-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]);
    const auto definition=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    const auto& nodes=definition.at("resources").at("original_events.json").at("nodes");
    const auto& move=nodes.at(u8"主线/主线扩展/并行");
    check(move.at("op")=="move_actors"&&tt::eventExecutor("move_actors")==tt::EventExecutor::Event,
          "Generated movement contract did not match the compiled story");
    const auto output=tt::fs::u8path(argv[3]);
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",definition);
    auto defeatDefinition=definition;
    auto combat=tt::ResourceBundle(source).json("original_combat.json");
    for(auto& enemy:combat.at("enemies")){enemy["attack"]=30000;enemy["hp"]=1000000000000ull;}
    defeatDefinition["resources"]["original_combat.json"]=combat;
    const auto defeatRoot=tt::test::sourceFixtureBundle(source,output/"defeat-content",defeatDefinition);
    const auto originalNodes=tt::ResourceBundle(source).json("original_events.json").at("nodes");
    tt::Content content(root),defeatContent(defeatRoot);
    unsigned castFrames=0,totalFrames=0;
    for(unsigned scenario=0;scenario<3;++scenario){
        const bool chooseNo=scenario==1,lose=scenario==2;
        std::unique_ptr<tt::WorldSession> world=std::make_unique<tt::WorldSession>(lose?defeatContent:content);
        world->newGame();
        if(!chooseNo)tt::test::prepareStoryVanguard(*world,lose);
        bool choice=false,cast=false,battle=false,imported=false,done=false;
        tt::Json permanent;
        for(unsigned frame=0;frame<60000;++frame){
            if(world->message().choice){
                world->step(tt::InputActions{});world->step(chooseNo?tt::InputAction::South:tt::InputAction::North);
                world->step(tt::InputActions{});world->step(tt::InputAction::Confirm);choice=true;totalFrames+=4;
            }else{
                world->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});++totalFrames;
            }
            if(world->sceneActors().contains("主线/actors/领军")){
                check(world->sceneActors().contains("主线/actors/来客"),"Mainline cast lost second actor");
                if(!cast)permanent=world->party().encode();
                check(world->party().encode()==permanent,"Mainline cast/movement changed permanent records");cast=true;++castFrames;
            }
            if(originalNodes.contains(world->eventNode()))imported=true;
            if(world->battling())battle=true;
            if(world->canSave()&&((chooseNo&&value(*world,"主线/入口")==3)||(!chooseNo&&value(*world,"主线/战果")!=0))){done=true;break;}
        }
        check(done&&cast&&choice&&imported,"Configured mainline/task round trip did not finish");
        check(!world->sceneActors().contains("主线/actors/领军")&&!world->sceneActors().contains("主线/actors/来客"),"Linked event retained temporary cast");
        check(value(*world,"接续/到达")==unsigned(!chooseNo)&&value(*world,"回访/到达")==unsigned(!chooseNo),"Cross-package handoff skipped or repeated a module");
        check(quantity(*world,45)==unsigned(!chooseNo),"Linked source reward changed or duplicated");
        check(battle==!chooseNo,"Named mainline battle trigger mismatch");
        if(!chooseNo)check(value(*world,"主线/战果")==unsigned(lose?2:1)&&value(*world,"主线/复核")==1,"Mainline battle/ready-trigger branch failed");
        const auto checkpoint=world->checkpoint();
        check(checkpoint.at("version")==tt::worldSaveVersion,"Unified progress did not use the current checkpoint version");
        const auto save=output/("scenario-"+std::to_string(scenario)+".json");
        world->saveFile(save);
        auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
        check(restored->canSave()&&restored->storyProgress().encode()==checkpoint.at("campaign"),"Restored linked event repeated triggers or lost progress");
        check(quantity(*restored,45)==unsigned(!chooseNo),"Restored linked event repeated its reward");
    }
    const auto missing=tt::test::sourceFixtureBundle(source,output/"missing-events",definition);
    tt::fs::remove(missing/"original_events.json");
    rejects([&]{tt::Content badContent(missing);tt::WorldSession candidate(badContent);});
    std::cout<<"PASS unified mainline/two-module round trip through checkpoint setup, normal input, actual yes/no, cast/move, reward, victory/defeat and restoration; not a full natural route\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
