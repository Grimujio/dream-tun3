#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>

namespace tt {
struct WorldScenarioTestAccess {
    static void prepare(WorldSession& w){
        w.newGame();w.eventRunning=false;w.eventReady=true;w.fadeMode=0;w.pendingEvent.reset();w.delay=0;
        w.livePalette=w.targetPalette;
    }
    static void action(WorldSession& w,const Json& ins){std::string next;if(!w.executeEventAction(ins,0,next))throw std::runtime_error("Unknown fixture action");}
    static void dialogueThenBattle(WorldSession& world){
        world.node="flow.dialogue";
        world.eventRunning=world.eventReady=true;
    }
    static void map(WorldSession& world,unsigned map,unsigned visual){
        action(world,{{"op","prepare_scene"},{"map",map},{"visual",visual}});
        action(world,{{"op","commit_scene"}});
    }
    static void placeLeader(WorldSession& world,int x,int y){
        const auto actor=world.leader();
        auto position=actor.position;
        position.x=x*32;position.y=y*32;
        world.instances.setPosition(actor.name,position);
    }
    static void mapFlag(WorldSession& world,const std::string& flag){
        bool immediate=false;
        if(!world.executeSceneAction({{"op","set_progress"},{"flag",flag}},immediate))
            throw std::runtime_error("Missing progress action");
    }
    static Json live(const WorldSession& w){return {{"world",w.observe()},{"scene",w.scene.metadata},{"layout",w.scene.layout},{"attributes",w.terrain.sourceAttributes()},{"generation",w.instances.generation()},{"party",w.roster.encode()},{"cast",bool(w.nativeCastBase)}};}
    static auto& pending(WorldSession& w){return w.preparedScene;}
    static void cast(WorldSession& w){w.stageNativeCast(Json::array({{{"op","place_actor"},{"actor","fixture.cast"},{"reference",{{"kind","character"},{"id",1}}},{"position",{96,128,0}}}}));}
    static Json metadata(const WorldSession& w){return w.scene.metadata;}
    static Json position(const WorldSession& w){return {w.leader().position.x,w.leader().position.y};}
    static void moving(WorldSession& w,bool value){if(value)w.scriptedWalk.emplace();else w.scriptedWalk.reset();}
};
}
namespace {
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
    tt::Content content(root);tt::WorldSession world(content);using Access=tt::WorldScenarioTestAccess;Access::prepare(world);
    Access::action(world,{{"op","scene_overlay"},{"kind","door"}});Access::cast(world);
    const auto before=Access::live(world);const auto pixels=world.render();
    rejects([&]{Access::action(world,{{"op","prepare_scene"},{"map",65535},{"visual",65535}});});
    check(!Access::pending(world)&&Access::live(world)==before,"Failed preparation changed live state");
    Access::action(world,{{"op","prepare_scene"},{"map",512},{"visual",512}});
    check(Access::pending(world).has_value()&&!world.canSave(),"Prepared transition did not hold the save gate");
    check(Access::live(world)==before&&world.render()==pixels,"Preparation published part of the destination");
    rejects([&]{Access::action(world,{{"op","prepare_scene"},{"map",512},{"visual",512}});});
    const auto metadata=Access::pending(world)->scene.metadata;
    Access::pending(world)->scene.metadata.clear();
    rejects([&]{Access::action(world,{{"op","commit_scene"}});});
    check(Access::pending(world)&&Access::live(world)==before&&world.render()==pixels,"Metadata failure partially published transition");
    Access::pending(world)->scene.metadata=metadata;
    {
        auto npcScenes=tt::ResourceBundle(root).json("npc_scenes.json");
        check(npcScenes.at("maps").erase("512")==1,"Missing NPC setup fixture");
        const auto invalid=tt::test::sourceFixtureBundle(root,output/"missing-npc",
            {{"schema",2},{"resources",{{"npc_scenes.json",std::move(npcScenes)}}}});
        tt::Content invalidContent(invalid);tt::WorldSession candidate(invalidContent);Access::prepare(candidate);
        Access::action(candidate,{{"op","prepare_scene"},{"map",512},{"visual",512}});
        const auto beforeNpc=Access::live(candidate);
        const auto beforeNpcPixels=candidate.render();
        rejects([&]{Access::action(candidate,{{"op","commit_scene"}});});
        check(Access::pending(candidate)&&Access::live(candidate)==beforeNpc&&candidate.render()==beforeNpcPixels,
              "NPC failure partially published transition");
    }
    Access::moving(world,true);const auto moving=Access::live(world);
    rejects([&]{Access::action(world,{{"op","commit_scene"}});});
    check(Access::live(world)==moving&&Access::pending(world),"Movement refusal altered transition");Access::moving(world,false);
    Access::action(world,{{"op","commit_scene"}});
    const auto after=world.observe();
    check(!Access::pending(world)&&after.at("map")==512&&after.at("visual")==512,"Commit did not publish destination identity");
    check(Access::metadata(world)==tt::Json(metadata)&&Access::position(world)==tt::Json::array({int(metadata[6])*256+metadata[7],int(metadata[8])*256+metadata[9]}),"Commit did not place restored leader from destination metadata");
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
    tt::WorldSession flow(base);Access::prepare(flow);
    const auto origin=Access::position(flow);
    flow.step(tt::InputAction::Menu);
    check(flow.interaction().kind==tt::WorldInteractionKind::Menu&&!flow.freeToMove(),"Field did not transfer input to the menu");
    flow.step(tt::InputAction::East);
    flow.step(tt::InputAction::Cancel);
    check(flow.freeToMove()&&Access::position(flow)==origin,"Menu cancel did not return control to the field");
    flow.step(tt::InputActions{});
    Access::dialogueThenBattle(flow);
    flow.step(tt::InputActions{});
    check(flow.talking()&&!flow.battling()&&!flow.freeToMove(),"Authored dialogue did not acquire input");
    flow.step(tt::InputAction::Menu);
    check(flow.talking()&&!flow.fieldInteraction().active()&&Access::position(flow)==origin,"Menu input escaped dialogue ownership");
    for(unsigned frame=0;frame<300&&!flow.battling();++frame)flow.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(flow.battling()&&!flow.talking()&&!flow.freeToMove(),"Dialogue completion did not transfer input to battle");
    tt::WorldSession walking(base);Access::prepare(walking);
    Access::map(walking,262,268);
    Access::placeLeader(walking,4,3);
    check(walking.terrainCell(5,3)->walkable()&&walking.npcOccupiesCell(5,3),"NPC fixture needs open occupied terrain");
    walking.step(tt::InputAction::East);
    check(Access::position(walking)==tt::Json::array({128,96}),"Player crossed an occupied NPC cell");
    Access::placeLeader(walking,0,0);
    check(!walking.terrainCell(-1,0),"Map queried terrain beyond its boundary");
    walking.step(tt::InputAction::West);
    check(Access::position(walking)==tt::Json::array({0,0}),"Player crossed the west map boundary");

    Access::map(walking,0x2804,0x2811);
    Access::placeLeader(walking,4,3);
    const auto gate=walking.terrainCell(4,4);
    check(gate&&!gate->walkable()&&gate->walkable(tt::TravelMode::AllowConditional),"Conditional passage was decoded incorrectly");
    walking.step(tt::InputAction::South);
    check(Access::position(walking)==tt::Json::array({128,96}),"Player crossed the gate before opening it");
    walking.step(tt::InputAction::South|tt::InputAction::Cancel);
    for(unsigned frame=0;frame<32&&!walking.freeToMove();++frame)walking.step();
    check(Access::position(walking)==tt::Json::array({128,128}),"Allowed conditional passage did not move the player");
    Access::placeLeader(walking,4,3);
    Access::mapFlag(walking,u8"进度·区域40事件113·步骤003");
    check(walking.terrainCell(4,4)->walkable(),"Progress did not rebuild gate collision");
    walking.step(tt::InputAction::South);
    for(unsigned frame=0;frame<32&&!walking.freeToMove();++frame)walking.step();
    check(Access::position(walking)==tt::Json::array({128,128}),"Normal walking could not cross the opened gate");
    const tt::MapTerrain wall(1,1,{255});
    check(!wall.at(0,0)->walkable(tt::TravelMode::AllowConditional),"Conditional passage treated a wall as passable");
    std::cout<<"Scene transition checks passed (constructed component, no natural-route claim)\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
