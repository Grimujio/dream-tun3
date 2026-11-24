#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>

namespace {
using namespace tt;
struct TransitionFixture {
    static void action(WorldSession& world,const Json& instruction){
        std::string next;
        if(!world.executeEventAction(instruction,0,next))throw std::runtime_error("Unknown fixture action");
    }
    static void map(WorldSession& world,unsigned map,unsigned visual){
        action(world,{{"op","prepare_scene"},{"map",map},{"visual",visual}});
        action(world,{{"op","commit_scene"}});
    }
    static Json live(const WorldSession& world){
        return {{"world",world.observe()},{"metadata",world.map().metadata},{"layout",world.map().layout},
            {"scene",world.sceneActors().encode()},{"generation",world.sceneActors().generation()},
            {"party",world.party().encode()}};
    }
    static const ScenePosition& leader(const WorldSession& world){
        const auto id=world.party().activeMembers().front();
        for(const auto& actor:world.sceneActors().snapshot().actors)
            if(actor.source==SceneActorSource::Party&&actor.reference.id==id)return actor.position;
        throw std::runtime_error("Missing fixture leader");
    }
    static Json position(const WorldSession& world){
        const auto& at=leader(world);
        return {at.x,at.y};
    }
};
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid transition accepted");}
tt::Json flowFixture(const tt::ResourceBundle& resources){
    auto events=resources.json("original_events.json");
    events["dialogues"]["flow.message"]={{"segments",tt::Json::array({{{"end_event",0},{"tokens",tt::Json::array()}}})}};
    events["nodes"]["flow.dialogue"]={{"op","message"},{"next","flow.battle"},{"dialogue","flow.message"}};
    events["nodes"]["flow.battle"]={{"op","battle"},{"value",0},{"next","flow.end"},
        {"outcomes",{{"victory","flow.end"},{"defeat","flow.end"}}}};
    events["nodes"]["flow.end"]={{"op","end"}};
    return {{"schema",2},{"resources",{{"original_events.json",std::move(events)}}}};
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate, current source fixture and isolated output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);
    const auto fixture=tt::readJson(tt::fs::u8path(argv[2]));
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    tt::Content content(root);auto session=test::stableNewGameSession(content);
    auto& world=*session;using Access=TransitionFixture;
    Access::action(world,{{"op","scene_overlay"},{"kind","door"}});Access::action(world,{{"op","cast_actors"},{"operations",Json::array({{{"op","place_actor"},
        {"actor","fixture.cast"},{"reference",{{"kind","npc"},{"id",1}}},{"position",{96,128,0}}}})}});
    const auto before=Access::live(world);const auto pixels=world.render();
    rejects([&]{Access::action(world,{{"op","prepare_scene"},{"map",65535},{"visual",65535}});});
    check(Access::live(world)==before&&world.render()==pixels,"Failed preparation changed live state");
    Access::action(world,{{"op","prepare_scene"},{"map",512},{"visual",512}});
    check(!world.freeToMove(),"Prepared transition did not hold the save gate");
    check(Access::live(world)==before&&world.render()==pixels,"Preparation published part of the destination");
    rejects([&]{Access::action(world,{{"op","prepare_scene"},{"map",512},{"visual",512}});});
    {
        auto npcScenes=tt::ResourceBundle(root).json("npc_scenes.json");
        check(npcScenes.at("maps").erase("512")==1,"Missing NPC setup fixture");
        const auto invalid=tt::test::sourceFixtureBundle(root,output/"missing-npc",
            {{"schema",2},{"resources",{{"npc_scenes.json",std::move(npcScenes)}}}});
        tt::Content invalidContent(invalid);auto badSession=test::stableNewGameSession(invalidContent);
        auto& candidate=*badSession;
        Access::action(candidate,{{"op","prepare_scene"},{"map",512},{"visual",512}});
        const auto beforeNpc=Access::live(candidate);
        const auto beforeNpcPixels=candidate.render();
        rejects([&]{Access::action(candidate,{{"op","commit_scene"}});});
        check(!candidate.canSave()&&Access::live(candidate)==beforeNpc&&candidate.render()==beforeNpcPixels,
              "NPC failure partially published transition");
    }
    {
        auto moving=test::stableNewGameSession(content);
        const auto at=Access::leader(*moving);
        const int x=at.x/32;
        Access::action(*moving,{{"op","walk_leader"},{"x",x==0?1:x-1},{"y",at.y/32},{"speed",2},
            {"followers",{{"kind","party"}}},{"await_arrival",true}});
        Access::action(*moving,{{"op","prepare_scene"},{"map",512},{"visual",512}});
        const auto walking=Access::live(*moving);
        rejects([&]{Access::action(*moving,{{"op","commit_scene"}});});
        check(Access::live(*moving)==walking,"Movement refusal altered transition");
        for(unsigned frame=0;frame<128&&moving->observe().at("motion").at("script_walking");++frame)moving->step();
        Access::action(*moving,{{"op","commit_scene"}});
        check(moving->observe().at("map")==512,"Transition could not retry after movement");
    }
    Access::action(world,{{"op","commit_scene"}});
    const auto after=world.observe();
    check(after.at("map")==512&&after.at("visual")==512,"Commit did not publish destination identity");
    const auto& metadata=world.map().metadata;
    check(Access::position(world)==Json::array({int(metadata[6])*256+metadata[7],int(metadata[8])*256+metadata[9]}),
          "Commit did not place restored leader from destination metadata");
    check(!world.sceneActors().contains("fixture.cast")&&after.at("overlay").is_null(),"Commit retained cast or overlay");
    check(after.at("transitions")==before.at("world").at("transitions").get<unsigned>()+1,"Commit did not count exactly once");
    check(Access::live(world).at("party")==before.at("party")&&world.canSave(),"Transition changed party records or left unstable state");
    const auto saved=world.checkpoint();auto loaded=tt::WorldSession::fromCheckpoint(content,saved);
    check(loaded->checkpoint()==saved,"Committed transition did not round trip");
    // The editable mainline also refreshes the current scene without preparing a destination.
    Access::action(world,{{"op","pan_camera"},{"x",1},{"y",1},{"speed",2},{"asynchronous",true},{"policy","start"}});
    const auto camera=world.observe().at("camera"),position=Access::position(world);
    Access::action(world,{{"op","commit_scene"}});
    check(world.observe().at("camera")==camera&&Access::position(world)==position,"Current-scene refresh reapplied entry placement");
    // The transition fixture has a ready trigger that intentionally outranks menu entry.
    const auto flowRoot=tt::test::sourceFixtureBundle(source,output/"flow",flowFixture(tt::ResourceBundle(source)));
    tt::Content base(flowRoot);
    auto flowSession=test::stableNewGameSession(base);auto& flow=*flowSession;
    auto party=flow.party();
    for(const CharacterId id:{2u,3u}){party.recruit(id);party.replaceRecord(id,party.characterAtLevel(id,5000));}
    flow.commitParty(party.snapshot());
    const auto origin=Access::position(flow);
    flow.step(tt::InputAction::Menu);
    check(flow.interaction().kind==tt::WorldInteractionKind::Menu&&!flow.freeToMove(),"Field did not transfer input to the menu");
    flow.step(tt::InputAction::East);
    flow.step(tt::InputAction::Cancel);
    check(flow.freeToMove()&&Access::position(flow)==origin,"Menu cancel did not return control to the field");
    flow.step(tt::InputActions{});
    flow.startEvent({"flow.dialogue",0});
    flow.step(tt::InputActions{});
    check(flow.talking()&&!flow.battling()&&!flow.freeToMove(),"Authored dialogue did not acquire input");
    flow.step(tt::InputAction::Menu);
    check(flow.talking()&&!flow.fieldInteraction().active()&&Access::position(flow)==origin,"Menu input escaped dialogue ownership");
    for(unsigned frame=0;frame<300&&!flow.battling();++frame)flow.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(flow.battling()&&!flow.talking()&&!flow.freeToMove(),"Dialogue completion did not transfer input to battle");
    auto walking=test::stableNewGameSession(base);
    const auto placeLeader=[&](int x,int y){
        auto checkpoint=test::faceLeader(walking->checkpoint(),x*32,y*32);
        walking=WorldSession::fromCheckpoint(base,checkpoint);
    };
    Access::map(*walking,262,268);
    placeLeader(4,3);
    check(walking->terrainCell(5,3)->walkable()&&walking->npcOccupiesCell(5,3),"NPC fixture needs open occupied terrain");
    walking->step(tt::InputAction::East);
    check(Access::position(*walking)==tt::Json::array({128,96}),"Player crossed an occupied NPC cell");
    placeLeader(0,0);
    check(!walking->terrainCell(-1,0),"Map queried terrain beyond its boundary");
    walking->step(tt::InputAction::West);
    check(Access::position(*walking)==tt::Json::array({0,0}),"Player crossed the west map boundary");

    Access::map(*walking,0x2804,0x2811);
    placeLeader(4,3);
    const auto gate=walking->terrainCell(4,4);
    check(gate&&!gate->walkable()&&gate->walkable(tt::TravelMode::AllowConditional),"Conditional passage was decoded incorrectly");
    walking->step(tt::InputAction::South);
    check(Access::position(*walking)==tt::Json::array({128,96}),"Player crossed the gate before opening it");
    walking->step(tt::InputAction::South|tt::InputAction::Cancel);
    for(unsigned frame=0;frame<32&&!walking->freeToMove();++frame)walking->step();
    check(Access::position(*walking)==tt::Json::array({128,128}),"Allowed conditional passage did not move the player");
    placeLeader(4,3);
    bool immediate=false;
    check(walking->executeSceneAction({{"op","set_progress"},{"flag",u8"进度·区域40事件113·步骤003"}},immediate),"Missing progress action");
    check(walking->terrainCell(4,4)->walkable(),"Progress did not rebuild gate collision");
    walking->step(tt::InputAction::South);
    for(unsigned frame=0;frame<32&&!walking->freeToMove();++frame)walking->step();
    check(Access::position(*walking)==tt::Json::array({128,128}),"Normal walking could not cross the opened gate");
    const tt::MapTerrain wall(1,1,{255});
    check(!wall.at(0,0)->walkable(tt::TravelMode::AllowConditional),"Conditional passage treated a wall as passable");
    std::cout<<"Scene transition checks passed (constructed component, no natural-route claim)\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
