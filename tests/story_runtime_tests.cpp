#include "tt/world/session.hpp"
#include "tt/story/event_schema.hpp"
#include "tt/content/audio_requests.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
#include <iostream>

namespace {
using namespace tt;
struct StoryFixture {
    static std::unique_ptr<WorldSession> session(const Content& content,bool primary=true,bool guest=true,bool reserve=false){
        auto world=test::stableNewGameSession(content);
        auto party=world->party();
        if(primary)party.recruit(8);
        if(guest)party.recruit(42);
        if(reserve)party.setFormation({1,guest?42u:0u,0,0,8,0,0,0});
        world->commitParty(party.snapshot());
        auto actors=world->sceneActors();
        actors.place({"fixture.original_guest",SceneActorReference::npc(27),{224,160,0,255,{}}});
        for(unsigned n=0;n<20;++n)
            actors.place({"fixture.crowd."+std::to_string(n),SceneActorReference::npc(2),{64+int(n)*16,128,0,255,{}}});
        auto checkpoint=world->checkpoint();
        checkpoint.at("scene")=actors.encode();
        return WorldSession::fromCheckpoint(content,checkpoint);
    }
    static void sceneAction(WorldSession& world,const Json& instruction){
        bool immediate=false;
        if(!world.executeSceneAction(instruction,immediate))throw std::runtime_error("Missing scene executor");
        world.applySceneParticipants(instruction);
    }
    static void action(WorldSession& world,const Json& instruction){
        std::string next;
        if(!world.executeEventAction(instruction,0,next))throw std::runtime_error("Missing event executor");
    }
    static void transition(WorldSession& world,unsigned map,unsigned visual){
        action(world,{{"op","prepare_scene"},{"map",map},{"visual",visual}});
        action(world,{{"op","commit_scene"}});
    }
    static void message(WorldSession& world,const std::string& id,bool choice=false){
        action(world,{{"op","message"},{"dialogue",id},{"choice",choice}});
    }
    static void cleanup(WorldSession& world){
        world.startEvent({"fixture.end",0});
        world.step();
    }
    static void priorCast(WorldSession& world){
        action(world,{{"op","cast_actors"},{"operations",Json::array({{{"op","place_actor"},
            {"actor","fixture.old_cast"},{"reference",{{"kind","npc"},{"id",3}}},{"position",{96,128,0}}}})}});
        action(world,{{"op","actor_state"},{"targets",Json::array({{{"actor","fixture.original_guest"},
            {"lifetime","layout"},{"reference",{{"kind","npc"},{"id",27}}},{"position",{228,160}}}})}});
    }
    static Json retained(const WorldSession& world){
        return {{"world",world.observe()},{"party",world.party().encode()},{"scene",world.sceneActors().encode()},
            {"generation",world.sceneActors().generation()}};
    }
};
using Access=StoryFixture;
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid story declaration accepted");}
const tt::Json& participant(const tt::Json& instruction,const char* actor){
    for(const auto& row:instruction.at("participants"))
        if(row.at("operation").at("actor")==actor)return row.at("operation");
    throw std::runtime_error("Missing compiled scene participant: "+std::string(actor));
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
    auto fixture=tt::readJson(probeRoot/"definition.json");
    const auto& resources=fixture.at("resources");const auto events=resources.at("original_events.json");
    check(events.at("schema")==tt::compiledStorySchema,"Fixture did not use the chapter event contract");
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
    auto& isolatedEvents=fixture["resources"]["original_events.json"];
    isolatedEvents["nodes"][castKey]["next"]=moveKey;
    isolatedEvents["nodes"][moveKey]["next"]="fixture.hold";
    isolatedEvents["nodes"]["fixture.hold"]={{"op","wait"},{"value",65535},{"next","fixture.end"}};
    isolatedEvents["nodes"]["fixture.end"]={{"op","end"}};
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    tt::Content content(root);unsigned combinations=0;
    for(bool inParty:{false,true})for(bool guest:{false,true})for(bool reserve:{false,true}){
        if(reserve&&!inParty)continue;
        auto session=Access::session(content,inParty,guest,reserve);auto& world=*session;const auto permanent=world.party().encode();
        const bool appears=inParty&&guest;
        world.startEvent({castKey,0});world.step();endpoint(world,primaryPlacement,inParty,false);endpoint(world,guestPlacement,appears,false);
        check(world.sceneActors().actor("fixture.original_guest").reference.id==27,"Participants replaced independent guest");
        check(world.sceneActors().snapshot().actors.size()>16,"Dynamic crowd fixture was lost");
        const auto active=world.party().activeMembers();
        check(world.party().inParty(8)==inParty&&
              (std::find(active.begin(),active.end(),8)!=active.end())==(inParty&&!reserve),
              "Party/active condition used scene membership");
        for(unsigned frame=0;frame<5000&&world.observe().at("last_operation")!="wait";++frame)world.step();
        check(world.observe().at("last_operation")=="wait","Composed movement did not finish");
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
        for(unsigned frame=0;frame<12000&&world.talking();++frame)world.step(frame%2?InputAction::Confirm:InputActions{});
        check(!world.talking(),"Ordinary story dialogue did not finish");
        Access::cleanup(world);check(!world.sceneActors().contains(primaryPlacement.at("actor"))&&!world.sceneActors().contains(guestPlacement.at("actor"))&&world.party().encode()==permanent,"Participants changed permanent records or survived cleanup");++combinations;
    }
    // Two representative map entries use the same progress as the live event handlers.
    auto progressSession=Access::session(content);auto& progress=*progressSession;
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
    const OriginalInventory inventory(content);
    const Json flagQuery = { { "flag", flag } };
    check(!progress.storyProgress().matches(flagQuery, progress.party(), inventory),
          "Missing progress flag did not default to false");
    Access::transition(progress,512,512);
    const auto initialTerrain=progress.observe().at("attributes_crc32");
    Access::sceneAction(progress,{{"op","set_progress"},{"flag",flag}});
    const auto changedTerrain=progress.observe().at("attributes_crc32");
    check(progress.storyProgress().mapFlag(flag)&&changedTerrain!=initialTerrain,
          "Map progress did not update the live terrain");
    check(progress.storyProgress().matches(flagQuery, progress.party(), inventory),
          "Known progress flag did not match");
    Json anyFlag = Json::object();
    anyFlag["any"] = Json::array({ flagQuery, false });
    Json allFlags = Json::object();
    allFlags["all"] = Json::array({ flagQuery, anyFlag });
    check(progress.storyProgress().matches(allFlags, progress.party(), inventory),
          "all/any progress flag condition changed");
    check(!progress.storyProgress().matches({ { "not", flagQuery } }, progress.party(), inventory),
          "not progress flag condition changed");
    auto legacySession = Access::session(content);
    auto legacyCheckpoint = legacySession->checkpoint();
    legacyCheckpoint.at("field").erase("progress_flags");
    auto legacy = WorldSession::fromCheckpoint(content, legacyCheckpoint);
    check(!legacy->storyProgress().matches(flagQuery, legacy->party(), inventory),
          "Old checkpoint without progress flags did not default to false");
    auto unknownCheckpoint = legacyCheckpoint;
    unknownCheckpoint["field"]["progress_flags"] = Json::array({ "__unknown_progress_flag__" });
    rejects([&] { WorldSession::fromCheckpoint(content, unknownCheckpoint); });
    Access::sceneAction(progress,cast);
    Access::cleanup(progress);
    check(!progress.sceneActors().contains(primaryPlacement.at("actor"))&&progress.storyProgress().mapFlag(flag),
          "Scene teardown did not preserve persistent map progress");
    Access::transition(progress,262,268);
    check(progress.sceneActors().actor(npcName).visibility==tt::SceneActorVisibility::Hidden,
          "Map entry did not derive the saved NPC visibility policy");
    Access::transition(progress,512,512);
    check(progress.observe().at("attributes_crc32")==changedTerrain,"Map entry did not reapply the progress terrain");
    Access::sceneAction(progress,{{"op","clear_progress"},{"flag",flag}});
    check(!progress.storyProgress().mapFlag(flag)&&progress.observe().at("attributes_crc32")==initialTerrain,
          "Clearing progress did not rederive the base terrain");

    // Real dialogue input retains explicit speaker reset/inheritance and yes/no.

    const auto glyph=primaryEdit.at("segments").at(0).at("tokens").at(0);
    const std::array<int,7> declared{-1,-1,4,-1,0,-1,8},expected{0,0,4,4,0,0,8};tt::Json turns=tt::Json::array();
    for(size_t i=0;i<declared.size();++i){tt::Json turn={{"end_event",i+1<declared.size()?255:0},{"tokens",tt::Json::array({glyph})}};if(declared[i]>=0)turn["speaker_id"]=declared[i];turns.push_back(turn);}
    isolatedEvents["dialogues"]["fixture.speakers"]={{"segments",turns}};
    const auto dialogueRoot=tt::test::sourceFixtureBundle(source,output/"speakers",fixture);
    tt::Content dialogueContent(dialogueRoot);
    auto dialogueSession=Access::session(dialogueContent,false,false,false);
    auto& dialogueWorld=*dialogueSession;
    Access::message(dialogueWorld,"fixture.speakers");size_t shown=0;
    for(unsigned tick=0;tick<1000&&dialogueWorld.talking();++tick){
        dialogueWorld.step(tick%2?tt::InputAction::Confirm:tt::InputActions{});const auto& dialogue=dialogueWorld.message();if(!dialogueWorld.talking())break;
        check(dialogue.speaker==expected.at(size_t(dialogue.segment)),"Speaker inheritance/reset changed");
        if(size_t(dialogue.segment)==shown&&dialogue.count){check(dialogue.glyphs[0]==glyph.at("value"),"Turn lost its glyph");++shown;}
    }
    check(shown==expected.size()&&!dialogueWorld.talking(),"Speaker dialogue did not finish");
    for(bool no:{false,true}){
        Access::message(dialogueWorld,message,true);
        for(unsigned tick=0;tick<12000&&dialogueWorld.talking()&&!dialogueWorld.message().choice;++tick)dialogueWorld.step(tick%2?tt::InputAction::Confirm:tt::InputActions{});
        check(dialogueWorld.message().choice,"Dialogue did not reach choice");
        dialogueWorld.step(tt::InputActions{});dialogueWorld.step(no?tt::InputAction::South:tt::InputAction::North);dialogueWorld.step(tt::InputActions{});dialogueWorld.step(tt::InputAction::Confirm);
        for(unsigned tick=0;tick<12&&dialogueWorld.talking();++tick)dialogueWorld.step(tt::InputActions{});
        check(!dialogueWorld.talking()&&dialogueWorld.observe().at("selector")==unsigned(no),"Choice did not consume selected input");
    }
    auto transactionSession=Access::session(dialogueContent);auto& transaction=*transactionSession;Access::sceneAction(transaction,cast);Access::priorCast(transaction);
    const auto before=Access::retained(transaction);auto broken=cast;broken["participants"].back()["operation"]["reference"]["kind"]="missing";
    rejects([&]{transaction.applySceneParticipants(broken);});check(Access::retained(transaction)==before,"Failed participants changed prior cast, crowd or geometry");
    transaction.applySceneParticipants(cast);check(!transaction.sceneActors().contains("fixture.old_cast")&&transaction.sceneActors().contains(guestPlacement.at("actor"))&&transaction.sceneActors().actor("fixture.original_guest").position.x==228,"Corrected participants did not retry or rolled back guest");

    auto olderEvents=events;olderEvents["schema"]=tt::compiledStorySchema-1;
    const auto olderRoot=tt::test::sourceFixtureBundle(source,output/"older-schema",
        {{"schema",2},{"resources",{{"original_events.json",std::move(olderEvents)}}}});
    rejects([&]{tt::Content older(olderRoot);tt::WorldSession rejected(older);});
    std::cout<<"PASS chapter events: "<<combinations<<" ownership/formation combinations, dispatched cast/movement, conditional dialogue, rollback and old schema rejection\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
