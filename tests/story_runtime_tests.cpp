#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <algorithm>
#include <functional>
#include <iostream>

namespace tt {
// Constructed component scenarios; no route or original-machine claim.
struct WorldScenarioTestAccess {
    static void prepare(WorldSession& world,bool primary=true,bool guest=true,bool reserve=false){
        world.newGame();world.eventRunning=false;world.eventReady=true;world.fadeMode=0;world.pendingEvent.reset();world.delay=0;
        if(primary)world.roster.recruit(8);
        if(guest)world.roster.recruit(42);
        if(reserve){
            auto party=world.roster.snapshot();party.formation={1,guest?42u:0u,0,0,8,0,0,0};
            world.commitPartyChange(std::move(party));
        }
        world.instances.place({"fixture.original_guest",SceneActorReference::npc(27),{224,160,0,255,{}}});
        for(unsigned n=0;n<20;++n)world.instances.place({"fixture.crowd."+std::to_string(n),SceneActorReference::npc(2),{64+int(n)*16,128,0,255,{}}});
    }
    static void sceneAction(WorldSession& world,const Json& instruction){
        bool immediate=false;if(!world.executeSceneAction(instruction,immediate))throw std::runtime_error("Missing scene executor");
        world.applySceneParticipants(instruction);
    }
    static bool matches(WorldSession& world,const Json& query){return world.campaign.matches(query,world.roster,world.inventory);}
    static void dispatch(WorldSession& world,const std::string& key){
        world.node=key;world.eventRunning=world.eventReady=true;
        world.pollEvent();
        world.eventRunning=false;
    }
    static void transition(WorldSession& world,unsigned map,unsigned visual){
        std::string next;
        world.executeEventAction({{"op","prepare_scene"},{"map",map},{"visual",visual}},0,next);
        world.executeEventAction({{"op","commit_scene"}},0,next);
    }
    static uint8_t terrain(const WorldSession& world,unsigned cell){return world.terrain.sourceAttributes().at(cell);}
    static void participants(WorldSession& world,const Json& instruction){world.applySceneParticipants(instruction);}
    static bool moving(const WorldSession& world){return world.pendingMotion.has_value()||world.motion.busy();}
    static void tick(WorldSession& world){++world.frame;world.updateMotion();}
    static void message(WorldSession& world,const std::string& id,bool choice=false){world.beginMessage(id,choice);}
    static void dialogue(WorldSession& world,const Json& profile){world.startDialogue(profile,true);}
    static void cleanup(WorldSession& world){world.clearStoryActors();}
    static void priorCast(WorldSession& world){
        world.stageNativeCast(Json::array({{{"op","place_actor"},{"actor","fixture.old_cast"},{"reference",{{"kind","npc"},{"id",3}}},{"position",{96,128,0}}}}));
        auto at=world.instances.actor("fixture.original_guest").position;at.x+=4;world.instances.setPosition("fixture.original_guest",at);
    }
    static Json retained(const WorldSession& world){
        Json backup=nullptr,paths=Json::array();
        if(world.nativeCastBase){backup={{"order",world.nativeCastBase->drawOrder},{"actors",Json::array()}};for(const auto& actor:world.nativeCastBase->actors)backup["actors"].push_back({actor.name,unsigned(actor.reference.kind),actor.reference.id,actor.position.x,actor.position.y,actor.position.pose});}
        if(world.pendingMotion)for(const auto& path:world.pendingMotion->targets)paths.push_back({path.actor,path.x,path.y,path.pose});
        return {{"party",world.roster.encode()},{"scene",world.instances.encode()},{"generation",world.instances.generation()},
            {"cast",backup},{"names",world.nativeCastNames},{"pending",paths},{"audio",world.audioRequests}};
    }
};
}
namespace {
using Access=tt::WorldScenarioTestAccess;
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid story declaration accepted");}
const tt::Json& participant(const tt::Json& instruction,const std::string& actor){
    for(const auto& row:instruction.at("participants"))
        if(row.at("operation").at("actor")==actor)return row.at("operation");
    throw std::runtime_error("Missing compiled scene participant: "+actor);
}
std::string instructionFor(const tt::Json& events,const std::string& op){
    for(const auto& row:events.at("nodes").items())if(row.value().at("op")==op&&row.value().contains("participants"))
        for(const auto& action:row.value().at("participants"))
            if(action.at("operation").at("actor")=="fixture.conditional_guest")return row.key();
    throw std::runtime_error("Missing conditional instruction: "+op);
}
void endpoint(const tt::WorldSession& world,const tt::Json& action,bool present,bool grid){
    const auto actor=action.at("actor").get<std::string>();check(world.sceneActors().contains(actor)==present,"Conditional participant presence changed");
    if(present){const auto& at=world.sceneActors().actor(actor).position;const auto& expected=action.at("position");
        check(at.x==expected[0].get<int>()*(grid?32:1)&&at.y==expected[1].get<int>()*(grid?32:1)&&at.pose==expected[2],"Named participant path endpoint changed");}
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, current-source probe and isolated output");
    const auto source=tt::fs::u8path(argv[1]),probeRoot=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    const auto fixture=tt::readJson(probeRoot/"definition.json");
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    const auto& resources=fixture.at("resources");const auto events=resources.at("original_events.json");
    check(events.at("schema")==3,"Fixture did not use the chapter event contract");
    const auto castKey=instructionFor(events,"stage_roles"),moveKey=instructionFor(events,"move_roles");
    const auto& cast=events.at("nodes").at(castKey);const auto& move=events.at("nodes").at(moveKey);
    const auto& primaryPlacement=participant(cast,"story.character.8");
    const auto& guestPlacement=participant(cast,"fixture.conditional_guest");
    const auto& primaryPath=participant(move,"story.character.8");
    const auto& guestPath=participant(move,"fixture.conditional_guest");
    std::string message;
    for(const auto& row:events.at("dialogues").items())
        if(row.value().contains("variants")&&row.value().at("variants").size()==2)message=row.key();
    check(!message.empty(),"Missing jointly authored dialogue");
    const auto& variants=events.at("dialogues").at(message).at("variants");
    const auto& primaryEdit=variants.at(0);const auto& guestEdit=variants.at(1);
    tt::Content content(root);unsigned combinations=0;
    for(bool inParty:{false,true})for(bool guest:{false,true})for(bool reserve:{false,true}){
        if(reserve&&!inParty)continue;
        tt::WorldSession world(content);Access::prepare(world,inParty,guest,reserve);const auto permanent=world.party().encode();
        const bool appears=inParty&&guest;
        Access::dispatch(world,castKey);endpoint(world,primaryPlacement,inParty,false);endpoint(world,guestPlacement,appears,false);
        check(world.sceneActors().actor("fixture.original_guest").reference.id==27,"Participants replaced independent guest");
        check(world.sceneActors().snapshot().actors.size()>16,"Dynamic crowd fixture was lost");
        check(Access::matches(world,{{"in_party",8}})==inParty&&
              Access::matches(world,{{"active",8}})==(inParty&&!reserve),
              "Party/active condition used scene membership");
        Access::dispatch(world,moveKey);
        for(unsigned frame=0;frame<5000&&Access::moving(world);++frame)Access::tick(world);
        check(!Access::moving(world),"Composed movement did not finish");
        endpoint(world,primaryPath,inParty,move.at("space")=="grid");endpoint(world,guestPath,appears,move.at("space")=="grid");
        Access::message(world,message);const auto ordinary=world.message().profile;
        const auto& actual=ordinary.at("segments");const auto& base=events.at("dialogues").at(message).at("segments");
        check(actual.size()==base.size()+(inParty?primaryEdit.at("segments").size():0)+(appears?guestEdit.at("segments").size():0),"Conditional dialogue count changed");
        if(inParty)check(actual.at(primaryEdit.at("before").get<size_t>()).at("tokens")==primaryEdit.at("segments").at(0).at("tokens"),"Primary insertion order/text changed");
        if(appears){const auto index=guestEdit.at("before").get<size_t>()+primaryEdit.at("segments").size();check(actual.at(index).at("speaker_id")==42&&actual.at(index).at("tokens")==guestEdit.at("segments").at(0).at("tokens"),"Second insertion speaker/order/text changed");}
        for(size_t i=0;i<actual.size();++i)check(actual[i].at("end_event")==unsigned(i+1<actual.size()?255:0),"Composed dialogue callback changed");
        Access::message(world,message,true);auto choice=ordinary;choice["segments"].back()["end_event"]=78;
        check(world.message().profile==choice,"Choice changed composed dialogue content");
        Access::message(world,message);check(world.message().profile==ordinary,"Choice callback leaked into ordinary dialogue");
        Access::cleanup(world);check(!world.sceneActors().contains(primaryPlacement.at("actor"))&&!world.sceneActors().contains(guestPlacement.at("actor"))&&world.party().encode()==permanent,"Participants changed permanent records or survived cleanup");++combinations;
    }
    // Two representative map entries use the same progress as the live event handlers.
    tt::WorldSession progress(content);Access::prepare(progress);
    Access::transition(progress,262,268);
    const auto& actors=progress.sceneActors().snapshot().actors;
    const auto npc=std::find_if(actors.begin(),actors.end(),[](const auto& actor){
        return actor.source==tt::SceneActorSource::Map&&actor.visibility==tt::SceneActorVisibility::Visible;
    });
    check(npc!=actors.end(),"Map progress fixture needs a visible NPC");
    const auto npcName=npc->name;
    Access::sceneAction(progress,{{"op","set_npc_visibility"},{"map",262},{"visible",tt::Json::array()}});
    check(!progress.storyProgress().mapNpcVisible(262,npcName,true)&&
          progress.sceneActors().actor(npcName).visibility==tt::SceneActorVisibility::Hidden,
          "NPC progress did not update the active layout");
    const std::string flag=u8"进度·区域02事件002·步骤030";
    constexpr unsigned cell=192;
    Access::transition(progress,512,512);
    const auto initialTerrain=Access::terrain(progress,cell);
    Access::sceneAction(progress,{{"op","set_progress"},{"flag",flag}});
    check(progress.storyProgress().mapFlag(flag)&&initialTerrain!=18&&Access::terrain(progress,cell)==18,
          "Map progress did not update the live terrain");
    Access::sceneAction(progress,cast);
    Access::cleanup(progress);
    check(!progress.sceneActors().contains(primaryPlacement.at("actor"))&&progress.storyProgress().mapFlag(flag),
          "Scene teardown did not preserve persistent map progress");
    Access::transition(progress,262,268);
    check(progress.sceneActors().actor(npcName).visibility==tt::SceneActorVisibility::Hidden,
          "Map entry did not derive the saved NPC visibility policy");
    Access::transition(progress,512,512);
    check(Access::terrain(progress,cell)==18,"Map entry did not reapply the progress terrain");
    Access::sceneAction(progress,{{"op","clear_progress"},{"flag",flag}});
    check(!progress.storyProgress().mapFlag(flag)&&Access::terrain(progress,cell)==initialTerrain,
          "Clearing progress did not rederive the base terrain");

    // Real dialogue input retains explicit speaker reset/inheritance and yes/no.
    tt::WorldSession dialogueWorld(content);Access::prepare(dialogueWorld,false,false,false);
    const auto glyph=primaryEdit.at("segments").at(0).at("tokens").at(0);
    const std::array<int,7> declared{-1,-1,4,-1,0,-1,8},expected{0,0,4,4,0,0,8};tt::Json turns=tt::Json::array();
    for(size_t i=0;i<declared.size();++i){tt::Json turn={{"end_event",i+1<declared.size()?255:0},{"tokens",tt::Json::array({glyph})}};if(declared[i]>=0)turn["speaker_id"]=declared[i];turns.push_back(turn);}
    Access::dialogue(dialogueWorld,{{"segments",turns}});size_t shown=0;
    for(unsigned tick=0;tick<1000&&dialogueWorld.talking()&&dialogueWorld.failure().empty();++tick){
        dialogueWorld.step(tick%2?tt::InputAction::Confirm:tt::InputActions{});const auto& dialogue=dialogueWorld.message();if(!dialogueWorld.talking())break;
        check(dialogue.speaker==expected.at(size_t(dialogue.segment)),"Speaker inheritance/reset changed");
        if(size_t(dialogue.segment)==shown&&dialogue.count){check(dialogue.glyphs[0]==glyph.at("value"),"Turn lost its glyph");++shown;}
    }
    check(shown==expected.size()&&!dialogueWorld.talking()&&dialogueWorld.failure().empty(),"Speaker dialogue did not finish");
    for(bool no:{false,true}){
        Access::message(dialogueWorld,message,true);
        for(unsigned tick=0;tick<12000&&dialogueWorld.talking()&&!dialogueWorld.message().choice;++tick)dialogueWorld.step(tick%2?tt::InputAction::Confirm:tt::InputActions{});
        check(dialogueWorld.message().choice&&dialogueWorld.failure().empty(),"Dialogue did not reach choice");
        dialogueWorld.step(tt::InputActions{});dialogueWorld.step(no?tt::InputAction::South:tt::InputAction::North);dialogueWorld.step(tt::InputActions{});dialogueWorld.step(tt::InputAction::Confirm);
        for(unsigned tick=0;tick<12&&dialogueWorld.talking();++tick)dialogueWorld.step(tt::InputActions{});
        check(!dialogueWorld.talking()&&dialogueWorld.observe().at("selector")==unsigned(no),"Choice did not consume selected input");
    }
    tt::WorldSession transaction(content);Access::prepare(transaction);Access::sceneAction(transaction,cast);Access::priorCast(transaction);
    const auto before=Access::retained(transaction);auto broken=cast;broken["participants"].back()["operation"]["reference"]["kind"]="missing";
    rejects([&]{Access::participants(transaction,broken);});check(Access::retained(transaction)==before,"Failed participants changed prior cast, crowd or geometry");
    Access::participants(transaction,cast);check(!transaction.sceneActors().contains("fixture.old_cast")&&transaction.sceneActors().contains(guestPlacement.at("actor"))&&transaction.sceneActors().actor("fixture.original_guest").position.x==228,"Corrected participants did not retry or rolled back guest");

    const auto invalid=[&](const std::function<void(tt::Json&)>& edit){
        auto bad=events;edit(bad);
        tt::test::updateSourceFixtureResources(root,{{"schema",2},{"resources",{{"original_events.json",bad}}}});
        rejects([&]{tt::Content fresh(root);tt::WorldSession rejected(fresh);});
    };
    invalid([](auto& value){value["schema"]=2;});
    invalid([&](auto& value){value["nodes"][castKey]["scene_actions"]=tt::Json::array();});
    invalid([&](auto& value){value["nodes"][castKey]["participants"][0]["when"]={{"owned",250}};});
    invalid([&](auto& value){value["nodes"][castKey]["participants"][0]["operation"]["reference"]["extra"]=true;});
    invalid([&](auto& value){auto& rows=value["nodes"][castKey]["participants"];rows.push_back(rows[0]);});
    invalid([&](auto& value){value["nodes"][moveKey]["participants"][0]["operation"]["actor"]="undeclared";});
    invalid([&](auto& value){value["nodes"][castKey]["op"]="wait";});
    invalid([&](auto& value){value["dialogues"][message]["variants"][0]["segments"][0]["speaker_id"]=250;});
    invalid([&](auto& value){value["dialogues"][message]["variants"][0]["segments"][0]["end_event"]=78;});
    tt::test::updateSourceFixtureResources(root,{{"schema",2},{"resources",{{"original_events.json",events}}}});
    tt::Content restored(root);tt::WorldSession verified(restored);
    std::cout<<"PASS chapter events: "<<combinations<<" ownership/formation combinations, dispatched cast/movement, conditional dialogue, rollback and malformed graph rejection\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
