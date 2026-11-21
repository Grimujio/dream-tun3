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
const tt::Json& declaration(const tt::Json& instruction,const std::string& program){
    for(const auto& action:instruction.at("scene_actions"))if(action.at("program")==program)return action;
    throw std::runtime_error("Missing compiled scene participants: "+program);
}
std::string instructionFor(const tt::Json& events,const std::string& op){
    for(const auto& row:events.at("nodes").items())if(row.value().at("op")==op&&row.value().contains("scene_actions"))
        for(const auto& action:row.value().at("scene_actions"))if(action.at("program")=="probe")return row.key();
    throw std::runtime_error("Missing probe instruction: "+op);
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
    const auto program=resources.at("jiangwei_story.json"),probe=resources.at("story/fixture_probe.json");
    check(program.at("schema")==4&&probe.at("schema")==4&&!program.contains("hooks")&&!program.contains("scene_actions"),"Story descriptor retained scene action copies");
    const auto castKey=instructionFor(events,"stage_roles"),moveKey=instructionFor(events,"move_roles");
    const auto& cast=events.at("nodes").at(castKey);const auto& move=events.at("nodes").at(moveKey);
    const auto& primaryPlacement=declaration(cast,"jiangwei").at("operations").at(0);
    const auto& guestPlacement=declaration(cast,"probe").at("operations").at(0);
    const auto& primaryPath=declaration(move,"jiangwei").at("operations").at(0);
    const auto& guestPath=declaration(move,"probe").at("operations").at(0);
    const auto& guestEdit=probe.at("dialogues").at(0);const auto message=guestEdit.at("dialogue").get<std::string>();
    const auto primaryEdit=std::find_if(program.at("dialogues").begin(),program.at("dialogues").end(),[&](const tt::Json& edit){return edit.at("dialogue")==message;});
    check(primaryEdit!=program.at("dialogues").end()&&primaryEdit->at("mode")=="insert","Probe does not share an insertion dialogue");
    tt::Content content(root);unsigned combinations=0;
    for(bool inParty:{false,true})for(bool guest:{false,true})for(bool reserve:{false,true}){
        if(reserve&&!inParty)continue;
        tt::WorldSession world(content);Access::prepare(world,inParty,guest,reserve);const auto permanent=world.party().encode();
        const bool appears=inParty&&guest;
        Access::sceneAction(world,cast);endpoint(world,primaryPlacement,inParty,false);endpoint(world,guestPlacement,appears,false);
        check(world.sceneActors().actor("fixture.original_guest").reference.id==27,"Participants replaced independent guest");
        check(world.sceneActors().snapshot().actors.size()>16,"Dynamic crowd fixture was lost");
        check(tt::StoryRuntime::matches({{"in_party",8}},world.party())==inParty&&
              tt::StoryRuntime::matches({{"active",8}},world.party())==(inParty&&!reserve),
              "Party/active condition used scene membership");
        Access::sceneAction(world,move);
        for(unsigned frame=0;frame<5000&&Access::moving(world);++frame)Access::tick(world);
        check(!Access::moving(world),"Composed movement did not finish");
        endpoint(world,primaryPath,inParty,move.at("space")=="grid");endpoint(world,guestPath,appears,move.at("space")=="grid");
        Access::message(world,message);const auto ordinary=world.message().profile;
        const auto& actual=ordinary.at("segments");const auto& base=events.at("dialogues").at(message).at("segments");
        check(actual.size()==base.size()+(inParty?primaryEdit->at("segments").size():0)+(appears?guestEdit.at("segments").size():0),"Conditional dialogue count changed");
        if(inParty)check(actual.at(primaryEdit->at("before").get<size_t>()).at("tokens")==primaryEdit->at("segments").at(0).at("tokens"),"Primary insertion order/text changed");
        if(appears){const auto index=guestEdit.at("before").get<size_t>()+primaryEdit->at("segments").size();check(actual.at(index).at("speaker_id")==42&&actual.at(index).at("tokens")==guestEdit.at("segments").at(0).at("tokens"),"Second insertion speaker/order/text changed");}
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
    const auto glyph=program.at("dialogues").at(0).at("segments").at(0).at("tokens").at(0);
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
    const auto before=Access::retained(transaction);auto broken=cast;broken["scene_actions"].back()["operations"][0]["reference"]["kind"]="missing";
    rejects([&]{Access::participants(transaction,broken);});check(Access::retained(transaction)==before,"Failed participants changed prior cast, crowd or geometry");
    Access::participants(transaction,cast);check(!transaction.sceneActors().contains("fixture.old_cast")&&transaction.sceneActors().contains(guestPlacement.at("actor"))&&transaction.sceneActors().actor("fixture.original_guest").position.x==228,"Corrected participants did not retry or rolled back guest");

    tt::OriginalCombatRules rules(content);tt::StoryRuntime runtime;runtime.load(content,rules.characterCatalog(),events);const auto identity=runtime.identities();
    check(identity.contains("8")&&identity.contains("42")&&identity.contains("composition"),"Composition save identity missing");
    const auto patch=[&](const std::string& path,const tt::Json& value){
        tt::test::updateSourceFixtureResources(root,{{"schema",2},{"resources",{{path,value}}}});
        // The fixture root is replaced in place; bind a fresh immutable resource
        // context instead of reading new files through the old manifest.
        content=tt::Content(root);tt::ResourceBundle(content).json(path);
    };
    const auto invalidProgram=[&](const std::function<void(tt::Json&)>& edit){auto bad=probe;edit(bad);patch("story/fixture_probe.json",bad);rejects([&]{runtime.load(content,rules.characterCatalog(),events);});check(runtime.identities()==identity,"Failed reload replaced valid programs");patch("story/fixture_probe.json",probe);};
    invalidProgram([](auto& value){value["schema"]=3;});invalidProgram([](auto& value){value["hooks"]=tt::Json::array();});
    invalidProgram([](auto& value){value["after"]={"missing"};});invalidProgram([](auto& value){value["order"]=100;});
    invalidProgram([](auto& value){value["dialogues"][0]["expected_segments"]=0;});
    invalidProgram([](auto& value){value["dialogues"][0]["segments"][0]["speaker_id"]=250;});
    invalidProgram([](auto& value){value["dialogues"][0]["segments"][0]["end_event"]=78;});
    const auto invalidEvents=[&](const std::function<void(tt::Json&)>& edit){auto bad=events;edit(bad);patch("original_events.json",bad);rejects([&]{runtime.load(content,rules.characterCatalog(),bad);});check(runtime.identities()==identity,"Bad participants replaced valid programs");patch("original_events.json",events);};
    invalidEvents([&](auto& value){value["nodes"][castKey]["scene_actions"][0]["program"]="missing";});
    invalidEvents([&](auto& value){value["nodes"][castKey]["scene_actions"][0]["when"]={{"owned",250}};});
    invalidEvents([&](auto& value){value["nodes"][castKey]["scene_actions"][0]["operations"][0]["reference"]["extra"]=true;});
    invalidEvents([&](auto& value){auto& rows=value["nodes"][castKey]["scene_actions"];rows.push_back(rows[0]);});
    invalidEvents([&](auto& value){value["nodes"][moveKey]["scene_actions"][0]["operations"][0]["actor"]="undeclared";});
    invalidEvents([&](auto& value){value["nodes"][castKey]["op"]="wait";});
    const auto registry=resources.at("story_programs.json");
    for(const std::string fault:{"duplicate","name","path"}){
        auto bad=registry;if(fault=="duplicate")bad["programs"].push_back(bad["programs"][0]);
        else bad["programs"][0][fault=="name"?"program":"story_file"]=fault=="name"?"wrong-program":"../outside.json";
        rejects([&]{patch("story_programs.json",bad);runtime.load(content,rules.characterCatalog(),events);});
        check(runtime.identities()==identity,"Bad registry replaced valid programs");patch("story_programs.json",registry);
    }
    auto reordered=program;reordered["order"]=90;patch("jiangwei_story.json",reordered);runtime.load(content,rules.characterCatalog(),events);
    check(runtime.identities().at("8")!=identity.at("8")&&runtime.identities().at("composition")!=identity.at("composition"),"Priority change lost composition identity");patch("jiangwei_story.json",program);
    auto ownerless=probe;ownerless["identity"]="probe";patch("story/fixture_probe.json",ownerless);runtime.load(content,rules.characterCatalog(),events);
    check(runtime.identities().contains("program:probe")&&!runtime.identities().contains("42"),"Independent program requires character save identity");
    patch("story/fixture_probe.json",probe);runtime.load(content,rules.characterCatalog(),events);check(runtime.identities()==identity,"Valid fixture did not restore identity");
    std::cout<<"PASS constructed schema 4 story composition: "<<combinations<<" ownership/formation combinations, inline actors/paths, speaker/choice input, rollback, reload validation and save identity\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
