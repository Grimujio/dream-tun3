#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include "story_test_fixture.hpp"
#include "tt/content/audio_requests.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template <class F> void rejectsAt(F operation, int line) {
    bool rejected=false;try{operation();}catch(const std::exception&){rejected=true;}
    check(rejected, "Invalid named motion policy accepted at line " + std::to_string(line));
}
#define rejects(operation) rejectsAt(operation, __LINE__)
tt::SceneActor actor(std::string name,int x,int y,uint8_t pose=16){
    tt::ScenePosition position;
    position.x = x;
    position.y = y;
    position.setPose(pose);
    tt::SceneActor result{ name, tt::SceneActorReference::npc(1), std::move(position), tt::SceneActorLifetime::Layout };
    result.role=name;return result;
}
}

namespace {
using namespace tt;
struct MotionFixture {
    static void stage(WorldSession& world,const char* role,int x,int y){
        action(world, { { "op", "stage_roles" },
                        { "actors", Json::array({ { { "actor", role },
                                                    { "reference", { { "kind", "npc" }, { "id", 1 } } },
                                                    { "position", { x, y, 16 } },
                                                    { "conversation", "" } } }) } });
    }
    static bool moving(const WorldSession& world){
        const auto state=world.observe().at("motion");
        return state.at("status")==unsigned(SceneMotionStatus::Running)||!state.at("pending").empty();
    }
    static void action(WorldSession& world,const Json& instruction){
        bool immediate = false;
        check(world.executeSceneAction(tt::test::scene(instruction), immediate), "Action has no scene executor");
    }
    static void event(WorldSession& world,const Json& instruction){
        std::string next;
        check(world.executeEventAction(tt::test::event(instruction), next), "Action has no shared executor");
    }
    static auto objects(const WorldSession& world){return world.observe().at("visible_scene_objects").get<std::set<std::string>>();}
    static void participants(WorldSession& world){
        const Json placement={{"op","place_actor"},{"actor","inline.probe"},
            {"reference",{{"kind","npc"},{"id",1}}},{"position",{32,64,0}}};
        const auto declaration=[&](bool when){return Json{{"when",when},{"operation",placement}};};
        world.applySceneParticipants(
            tt::test::participants({ { "participants", Json::array({ declaration(false) }) } }));
        check(!world.sceneActors().contains("inline.probe"),"False inline condition placed an actor");
        world.applySceneParticipants(
            tt::test::participants({ { "participants", Json::array({ declaration(true) }) } }));
        check(world.sceneActors().contains("inline.probe"),"Inline participants were not placed");
        move(world,"grid","hero",5,4,12);
        world.applySceneParticipants(
            tt::test::participants({ { "participants", Json::array({ { { "when", true },
                                                                       { "operation",
                                                                         { { "op", "move_actor" },
                                                                           { "actor", "inline.probe" },
                                                                           { "position", { 3, 2, 4 } } } } } }) } }));
        check(world.observe().at("motion").at("pending").size()==2,"Inline movement did not extend the current batch");
        const auto before=world.sceneActors().encode();const auto count=world.observe().at("motion").at("pending").size();
        auto bad=placement;bad["reference"]["kind"]="missing";
        rejects([&] {
            world.applySceneParticipants(tt::test::participants(
                { { "participants", Json::array({ { { "when", true }, { "operation", bad } } }) } }));
        });
        check(world.sceneActors().encode()==before&&world.observe().at("motion").at("pending").size()==count,"Rejected inline placement changed cast or pending movement");
        finish(world);
        world.startEvent({ "fixture.motion.end" });
        world.step();
        check(!world.sceneActors().contains("inline.probe"),"Inline participants outlived scene cleanup");
    }
    static void counter(WorldSession& world,const Content& content){
        const std::string key=u8"主线/循环通道相遇次数";
        event(world,{{"op","set_variable"},{"key",key},{"value",0}});
        const auto condition = tt::test::condition({ { "state", { { "name", key }, { "at_least", 3 } } } });
        Inventory inventory(content);
        for(unsigned visits=1;visits<=3;++visits){
            event(world,{{"op","increment_variable"},{"key",key},{"value",1}});
            check(world.storyProgress().matches(condition,world.party(),inventory)==(visits>=3),"Named visit counter threshold changed");
        }
        auto campaign = world.storyProgress();
        const auto saved = campaign.checkpoint();
        campaign.restore(saved);
        check(campaign.checkpoint() == saved, "Named counter did not round trip with campaign state");
        event(world,{{"op","set_variable"},{"key",key},{"value",65535}});
        event(world, { { "op", "increment_variable" }, { "key", key }, { "value", 1 } });
        check(world.storyProgress().matches(
                  tt::test::condition({ { "state", { { "name", key }, { "at_least", 65536 } } } }), world.party(),
                  inventory),
              "Named counter did not cross the former 16-bit boundary");
        event(world, { { "op", "set_variable" }, { "key", key }, { "value", UINT64_MAX } });
        const auto before = world.storyProgress().checkpoint();
        rejects([&]{event(world,{{"op","increment_variable"},{"key",key},{"value",1}});});
        check(world.storyProgress().checkpoint() == before, "Rejected counter overflow changed state");
    }
    static void drawingOrder(const Content& content){
        const std::set<std::string> shown={"map-1792-object-160-192-frame-98","map-1792-object-160-192-frame-99"};
        const auto commands=Decorations(content).commands(1792,0,0,shown);
        check(commands.size()==2&&commands[0][2]==98&&commands[1][2]==99,"Named objects changed overlap precedence");
        const auto overlayCommands = Decorations(content).screenCommands(0, true);
        check(!overlayCommands.empty() && overlayCommands[0][0] == 32 && overlayCommands[0][1] == 32 &&
                  overlayCommands[0][2] == 63,
              "Screen overlay commands must stay in viewport coordinates");
        SceneActors actors(content.combatCatalog()->characters);
        actors.place(actor("before",0,0));
        tt::ScenePosition formal;
        formal.x = 32;
        formal.y = 32;
        formal.setPose(4);
        actors.place({ "formal", SceneActorReference::character(1), std::move(formal) });
        actors.place(actor("after",64,64));
        SceneCastBackup backup;
        for(const auto& instance : actors.snapshot().actors) backup.drawOrder.push_back(instance.name);
        backup.actors.push_back(actors.actor("formal"));
        actors.erase("formal");
        ScenePosition hero;
        hero.x = 96;
        hero.y = 96;
        hero.setPose(8);
        actors.place({ "cast.hero", SceneActorReference::character(1), std::move(hero) });
        auto before=actors.actor("before").position;before.x=7;actors.setPosition("before",before);
        actors.place(actor("new.bystander",128,128));
        const auto staged=actors.encode();const auto generation=actors.generation();auto invalid=backup;
        invalid.drawOrder.push_back("before");
        rejects([&]{restoreSceneCast(actors,invalid,{"cast.hero"});});
        check(actors.encode()==staged&&actors.generation()==generation,"Failed cast restoration changed live actors");
        restoreSceneCast(actors,backup,{"cast.hero"});
        std::vector<std::string> order;for(const auto& instance:actors.snapshot().actors)order.push_back(instance.name);
        check(order==std::vector<std::string>{"before","formal","after","new.bystander"},"Cast restoration changed drawing precedence");
        check(actors.actor("before").position.x==7&&actors.actor("formal").position.x==32,"Cast restoration rolled back a bystander or lost displaced geometry");
    }
    static void move(WorldSession& world,const std::string& space,const std::string& role,int x,int y,uint8_t pose){
        action(world,{{"op","move_roles"},{"space",space},{"follow_formation",true},
                      {"paths",Json::array({{{"actor",role},{"position",{x,y,pose}}}})}});
    }
    static void tick(WorldSession& world){world.step();}
    static const ScenePosition& position(const WorldSession& world,const std::string& name){return world.sceneActors().actor("role/"+name).position;}
    static auto disabled(const WorldSession& world){return world.observe().at("animation").at("disabled");}
    static bool frozen(const WorldSession& world){return world.observe().at("animation").at("frozen").get<bool>();}
    static void finish(WorldSession& world){
        unsigned budget=256;
        while(moving(world)&&budget--)tick(world);
        check(!moving(world),"Named movement did not complete");
    }
};
}

int main(int argc,char** argv){try{
    check(argc==3,"Expected current compiled resources and isolated output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[2]);
    auto events = tt::ResourceBundle(source).json("events.json");
    for(const char* role:{"hero","guide","later"})events["roles"].push_back(role);
    events["nodes"]["fixture.motion.end"]={{"op","end"}};
    events["following_roles"]={"hero"};
    const auto root = tt::test::sourceFixtureBundle(
        source, output / "content", { { "schema", 2 }, { "resources", { { "events.json", std::move(events) } } } });
    tt::Content content(root);tt::CombatRules rules(content.combatCatalog());
    tt::SceneActors scene(rules.characterCatalog());
    // Dynamic declaration order and population must not act as identity.
    for(unsigned i=0;i<24;++i)scene.place(actor("background/"+std::to_string(i),0,0,4));
    scene.place(actor("moving",32,32));
    tt::SceneMotion motion;tt::SceneMotionOptions options;options.speed=2;options.freezeGridAnimation=true;
    motion.begin(scene,tt::SceneMotionKind::Grid,{{"moving",2,1,12}},options);
    motion.step(scene,1);
    check(scene.actor("moving").position.x == 34 && scene.actor("moving").position.pose() == 16,
          "Frozen grid movement changed its pose or position rule");
    for(unsigned frame=2;frame<40&&motion.busy();++frame)motion.step(scene,frame);
    check(!motion.busy() && scene.actor("moving").position.x == 64 && scene.actor("moving").position.pose() == 12,
          "Grid movement did not commit final pose");
    auto varied = actor("varied", 0, 64, 12);
    scene.place(std::move(varied));
    tt::SceneMotionOptions variedOptions;
    variedOptions.speed = 3;
    motion.begin(scene, tt::SceneMotionKind::Grid, { { "varied", 2, 2, 16 } }, variedOptions);
    for(unsigned tick = 1; tick <= 22; ++tick) {
        motion.step(scene, tick + 64);
        const auto& position = scene.actor("varied").position;
        const unsigned completedCells = (tick - 1) / 11;
        const unsigned cellTicks = (tick - 1) % 11 + 1;
        check(position.x == int(completedCells * 32 + std::min(32u, cellTicks * 3)) && position.y == 64 &&
                  position.facing == tt::ActorFacing::East && !position.jump,
              "A speed of 3 skipped a cell, turned the actor, or overshot the endpoint");
        if(tick == 7)
            check(position.gaitPhase && *position.gaitPhase == 8, "Grid gait skipped the non-divisor half-cell");
    }
    motion.step(scene, 87);
    const auto& settled = scene.actor("varied").position;
    check(!motion.busy() && settled.x == 64 && settled.pose() == 16 && !settled.gaitPhase,
          "Non-divisor speed did not settle to the declared jump pose");
    scene.erase("varied");
    options={};options.speed=2;options.disabledAnimation.insert("moving");
    motion.begin(scene,tt::SceneMotionKind::Pixel,{{"moving",96,32,8}},options);
    motion.step(scene,1);
    check(scene.actor("moving").position.x == 66 && scene.actor("moving").position.pose() == 12,
          "Disabled pixel animation did not preserve pose");
    for(unsigned frame=2;frame<40&&motion.busy();++frame)motion.step(scene,frame);
    check(!motion.busy() && scene.actor("moving").position.pose() == 8, "Pixel movement did not commit final pose");
    motion.begin(scene,tt::SceneMotionKind::Pixel,{{"moving",-4,32,8}},options);
    motion.step(scene,1);
    check(scene.actor("moving").position.x == 94 && scene.actor("moving").position.heading == ActorFacing::West,
          "Offscreen exit did not move left");
    for(unsigned frame=2;frame<60&&motion.busy();++frame)motion.step(scene,frame);
    check(!motion.busy()&&scene.actor("moving").position.x==-4,"Signed offscreen exit did not finish within its pixel distance");
    auto boundary=scene.actor("moving").position;boundary.x=0;scene.setPosition("moving",boundary);
    motion.begin(scene,tt::SceneMotionKind::Grid,{{"moving",-1,1,8}},options);
    for(unsigned frame=0;frame<20&&motion.busy();++frame)motion.step(scene,frame);
    check(!motion.busy()&&scene.actor("moving").position.x==-32,"Signed grid exit did not stop at the offscreen cell");
    options={};options.speed=2;options.alternateAnimation.insert("moving");options.onlyTargetAnimation=true;
    motion.begin(scene,tt::SceneMotionKind::Pixel,{{"moving",128,32,12}},options);motion.step(scene,1);
    check(scene.actor("moving").position.pose() == 8, "Scoped alternate animation lost its facing rule");
    scene.erase("moving");motion.step(scene,2);
    check(!motion.busy()&&motion.snapshot().status==tt::SceneMotionStatus::Cancelled,"Topology change did not cancel stale paths");
    scene.place(actor("moving",32,32));options={};options.speed=2;
    const auto before=scene.encode();
    rejects([&]{motion.begin(scene,tt::SceneMotionKind::Pixel,{{"moving",64,32,0},{"moving",96,32,0}},options);});
    check(scene.encode()==before&&!motion.busy(),"Rejected duplicate path changed scene state");

    tt::WaveEffect wave;
    wave.setMode("grow");for(unsigned i=0;i<15;++i)wave.step(65535);
    check(wave.amplitude==30&&wave.phase==30,"Wave growth changed amplitude or phase timing");
    const tt::FieldEncounters waveResources(content);
    const auto& quarter = waveResources.waveQuarter();
    const auto crest=wave.displacements(quarter);bool nonzero=false;
    for(size_t i=0;i<crest.size();++i){nonzero|=crest[i]!=0;check(crest[(i+30)%crest.size()]==-crest[i],"Wave lost half-cycle symmetry");}
    check(nonzero,"Wave growth produced no displacement");
    const auto waveState=wave.snapshot();
    check(!waveState.contains("flags")&&!waveState.contains("shape")&&!waveState.contains("lines"),"Wave save retained old masks or derived arrays");
    tt::WaveEffect restored;restored.restore(waveState);
    check(restored.displacements(quarter)==crest&&restored.snapshot()==waveState,"Restored wave did not derive the same displacement");
    auto invalidWave=waveState;invalidWave["mode"]="unknown";
    rejects([&]{restored.restore(invalidWave);});check(restored.snapshot()==waveState,"Invalid wave restore mutated state");
    invalidWave=waveState;invalidWave["lines"]=crest;
    rejects([&]{restored.restore(invalidWave);});check(restored.snapshot()==waveState,"Legacy displacement cache was imported");
    wave.setMode("off");const auto paused=wave.snapshot();wave.step(123);
    check(wave.snapshot()==paused,"Disabled wave advanced its phase or scroll sample");
    const auto flat=wave.displacements(quarter);check(std::all_of(flat.begin(),flat.end(),[](auto value){return value==0;}),"Disabled wave still displaced the scene");
    wave.setMode("shrink");for(unsigned i=0;i<15;++i)wave.step(0);
    check(wave.amplitude==0&&wave.phase==60,"Wave shrink did not resume and reach zero");
    tt::SceneSequence sequence;sequence.configure(true,28);sequence.step();
    check(sequence.enabled&&sequence.snapshot().at("phase")==28&&!sequence.snapshot().at("pending_first_update").get<bool>(),"Scene sequence advanced before its first sampled frame");
    const auto sequenceState=sequence.snapshot();tt::SceneSequence restoredSequence;restoredSequence.restore(sequenceState);
    check(restoredSequence.commands(0x4c) == sequence.commands(0x4c), "Scene sequence display did not round trip");
    rejects([&]{restoredSequence.configure(true,31);});check(restoredSequence.snapshot()==sequenceState,"Rejected scene sequence configuration mutated state");
    auto invalidSequence=sequenceState;invalidSequence["flags"]=1;
    rejects([&]{restoredSequence.restore(invalidSequence);});check(restoredSequence.snapshot()==sequenceState,"Legacy scene sequence flags were imported");
    // The largest populated authored field map exercises a population well above the old fixed cap.
    tt::FieldEncounters field(content);
    field.load(6144);
    check(field.actors.size() == 32, "Field load retained its full authored population");
    field.actors.back().active = false;
    field.actors.front().x = 96;
    field.actors.front().y = 32;
    const auto fieldState=field.snapshot();
    auto reordered=fieldState;std::reverse(reordered["actors"].begin(),reordered["actors"].end());
    field.restore(reordered, 6144);
    check(field.snapshot()==fieldState,"Field restore used record position instead of name");
    check(!field.snapshot().at("actors")[0].contains("id")&&!field.snapshot().at("actors")[0].contains("bank"),"Field save copied immutable resource references");
    auto invalidBehavior=fieldState;invalidBehavior["actors"][0]["behavior"]=255;
    rejects([&] { field.restore(invalidBehavior, 6144); });
    check(field.snapshot() == fieldState, "Numeric field behavior changed saved state");
    invalidBehavior = fieldState;
    invalidBehavior["actors"][0]["behavior"] = "stationary";
    invalidBehavior["actors"][0]["walking"] = true;
    rejects([&] { field.restore(invalidBehavior, 6144); });
    check(field.snapshot() == fieldState, "Stationary walking state partially restored");
    invalidBehavior=fieldState;invalidBehavior["actors"][0]["facing"]="elsewhere";
    rejects([&] { field.restore(invalidBehavior, 6144); });
    check(field.snapshot() == fieldState, "Unknown field facing changed state");
    auto invalid=fieldState;invalid["actors"][0]["name"]="missing";
    rejects([&] { field.restore(invalid, 6144); });
    check(field.snapshot() == fieldState, "Rejected field restore changed state");
    invalid=fieldState;invalid["actors"][0]=invalid["actors"][1];
    rejects([&] { field.restore(invalid, 6144); });
    check(field.snapshot() == fieldState, "Duplicate field restore changed state");
    check(!fieldState.contains("commands"),"Field save retained derived display commands");
    auto stale=fieldState;stale["commands"]=tt::Json::array({{128,128,0x75}});
    rejects([&] { field.restore(stale, 6144); });
    check(field.snapshot() == fieldState, "Old field display state was imported");
    const auto rendered=field.drawCommands(0,0);const auto beforeDraw=field.snapshot();
    check(!rendered.empty()&&field.drawCommands(0,0)==rendered&&field.snapshot()==beforeDraw,"Drawing changed field simulation or randomness");
    field.restore(beforeDraw, 6144);
    check(field.drawCommands(0,0)==rendered,"Field draw commands were not reconstructed after restore");
    const auto shifted=field.drawCommands(32,0);
    check(!shifted.empty()&&shifted.front()[0]==rendered.front()[0]-32,"Field display did not use the current camera");
    std::vector<tt::Passage> passage(4096, tt::Passage::Open);
    tt::MapTerrain terrain(64, 64, passage);
    tt::FieldContext context;
    context.width=context.height=64;context.terrain=&terrain;context.eventRunning=true;
    auto deadProtection=field.snapshot();deadProtection["protected_through"]=1;
    rejects([&] { field.restore(deadProtection, 6144); });
    check(field.snapshot() == beforeDraw, "Dead protection state was imported");
    context.frame=7;field.step(context);
    check(field.animationFrame==7&&!field.drawCommands(0,0).empty(),"Field update did not sample the current animation frame");
    const auto stable=field.snapshot();const auto stableDraw=field.drawCommands(0,0);
    check(field.drawCommands(0,0)==stableDraw&&field.snapshot()==stable,"Paused drawing advanced field time");
    field.load(256);
    check(field.actors.empty(), "Empty field map created placeholder objects");
    // Explicit behavior fixture: decision timing and random draws are observable.
    const auto preparePursuer = [&] {
        field.load(8705);
        auto& actor = field.actors[0];
        actor.x = 96;
        actor.y = 96;
        actor.facing = tt::FieldFacing::West;
        actor.walking = false;
        actor.behavior = tt::FieldBehavior::Wander;
    };
    context.frame = 0;
    context.player = std::array<int, 2>{ 128, 96 };
    preparePursuer();
    field.rng = 0;
    field.step(context);
    check(field.actors[0].behavior==tt::FieldBehavior::Chase&&field.actors[0].facing==tt::FieldFacing::East&&field.actors[0].walking&&field.actors[0].x==97&&field.rng==0,"Clear pursuit changed movement or consumed randomness");
    preparePursuer();
    field.rng = 3;
    passage[3 * 64 + 4] = tt::Passage::Conditional;
    terrain = tt::MapTerrain(64, 64, passage);
    field.step(context);
    check(field.actors[0].behavior == tt::FieldBehavior::Wander && !field.actors[0].walking &&
              field.actors[0].facing == tt::FieldFacing::West && field.actors[0].x == 96 && field.rng == 201886211u,
          "Blocked pursuit did not try one random alternative and retain idle facing");
    passage[3 * 64 + 4] = tt::Passage::Open;
    terrain = tt::MapTerrain(64, 64, passage);
    context.player.reset();
    preparePursuer();
    field.rng = 3;
    field.actors[0].behavior = tt::FieldBehavior::Chase;
    field.step(context);
    check(field.actors[0].behavior == tt::FieldBehavior::Wander && field.actors[0].x == 97 && field.rng == 201886211u,
          "Missing player did not return pursuit to ordinary wandering");
    context.player = std::array<int, 2>{ 100, 96 };
    context.eventRunning = false;
    preparePursuer();
    field.rng = 0;
    field.contact = false;
    field.step(context);
    check(field.contact&&field.actors[0].active&&!field.actors[0].walking&&field.actors[0].behavior==tt::FieldBehavior::Chase,"Contact removed the enemy before the battle transition");
    field.consumeContact();
    check(!field.contact&&!field.actors[0].active,"Battle transition did not consume the contacted enemy");
    preparePursuer();
    field.actors[0].behavior = tt::FieldBehavior::Stationary;
    field.rng = 0;
    context.eventRunning = true;
    field.step(context);
    check(field.actors[0].x==96&&!field.actors[0].walking&&field.rng==0,"Stationary object moved or consumed randomness");
    auto session=tt::test::stableNewGameSession(content);auto& world=*session;
    using Access=MotionFixture;
    Access::stage(world,"hero",32,32);
    Access::stage(world,"guide",32,64);
    check(world.sceneActors().forRole(tt::SceneActorSource::Story,"hero")==std::optional<std::string>("role/hero"),
          "Story motion fixture did not own its named actor");
    Access::action(world,{{"op","grid_walk_animation"},{"frozen",true}});
    Access::move(world,"grid","hero",2,1,12);Access::tick(world);
    check(Access::position(world, "hero").pose() == 16, "World grid policy was not passed to named motion");
    Access::finish(world);
    Access::action(world,{{"op","grid_walk_animation"},{"frozen",false}});
    rejects([&]{Access::action(world,{{"op","grid_walk_animation"},{"frozen",1}});});
    check(!Access::frozen(world),"Rejected freeze policy mutated state");
    Access::action(world,{{"op","pixel_walk_animation"},{"disabled_roles",{"hero","later"}}});
    const auto policy=Access::disabled(world);
    for(const auto& roles:{tt::Json::array({"hero","hero"}),tt::Json::array({"missing"}),tt::Json(1)}){
        rejects([&]{Access::action(world,{{"op","pixel_walk_animation"},{"disabled_roles",roles}});});
        check(Access::disabled(world)==policy,"Rejected pixel policy mutated state");
    }
    Access::move(world,"pixel","hero",96,32,8);Access::tick(world);
    check(Access::position(world, "hero").pose() == 12, "World pixel policy was not passed to named motion");
    Access::finish(world);
    Access::stage(world,"later",96,64);Access::move(world,"pixel","later",128,64,8);Access::tick(world);
    check(Access::position(world, "later").pose() == 16, "Policy failed for a role placed after declaration");
    Access::finish(world);
    Access::action(world,{{"op","pixel_walk_animation"},{"disabled_roles",tt::Json::array()}});
    Access::move(world,"pixel","hero",128,32,12);Access::tick(world);
    check(Access::position(world, "hero").pose() == 12, "Clearing pixel policy did not resume walking animation");
    Access::finish(world);
    Access::action(world,{{"op","step_actor"},{"actor","hero"},{"direction","south"}});Access::finish(world);
    check(Access::position(world, "hero").y == 64 && Access::position(world, "hero").pose() == 4,
          "Named scripted step changed direction or distance");
    Access::counter(world, content);
    Access::drawingOrder(content);
    Access::participants(world);
    const std::string object = "map-1797-object-152-160-frame-58";
    Access::event(world, { { "op", "scene_object" }, { "object", object }, { "visible", true } });
    check(Access::objects(world).count(object), "Named object did not become visible");
    const auto shown = Access::objects(world);
    Access::event(world, { { "op", "scene_object" }, { "object", object }, { "visible", false } });
    check(!Access::objects(world).count(object), "Named object did not hide");
    Access::event(world, { { "op", "scene_object" }, { "object", object }, { "visible", true } });
    check(Access::objects(world) == shown, "Object visibility changed unrelated entries");
    rejects([&] { Access::event(world, { { "op", "scene_object" }, { "object", "missing" }, { "visible", true } }); });
    check(Access::objects(world) == shown, "Rejected object identity mutated visibility");
    // Continuous held walking across multiple tiles with camera scrolling must not stall for a dead frame per tile.
    {
        auto walkSession = tt::test::stableNewGameSession(content);
        Access::action(*walkSession,
                       { { "op", "set_npc_visibility" }, { "map", 256 }, { "visible", tt::Json::array() } });
        for(unsigned stepIndex = 0; stepIndex < 32; ++stepIndex)
            walkSession->step(tt::InputActions{ tt::InputAction::South });
        int previousCameraX = walkSession->observe().at("camera").at("x").get<int>();
        unsigned scrollFrames = 0;
        for(unsigned stepIndex = 0; stepIndex < 160; ++stepIndex) {
            walkSession->step(tt::InputActions{ tt::InputAction::West });
            const int cameraX = walkSession->observe().at("camera").at("x").get<int>();
            const int deltaX = previousCameraX - cameraX;
            if(scrollFrames > 0) {
                if(cameraX == 0 && deltaX == 0) break;
                check(deltaX == 2, "Continuous scrolling walk stalled across a tile boundary");
                ++scrollFrames;
            } else if(deltaX > 0) {
                check(deltaX == 2, "Unexpected initial camera scroll step");
                scrollFrames = 1;
            }
            previousCameraX = cameraX;
            if(scrollFrames >= 64) break;
        }
        check(scrollFrames >= 64, "Regression fixture did not scroll continuously across multiple tiles");
    }
    std::cout << "PASS named motion component, world actions and named counters (constructed fixtures)\n";
    return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
