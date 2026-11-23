#include "tt/world/session.hpp"
#include "inventory_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>

namespace tt {
struct WorldScenarioTestAccess {
    static const SceneActor& leader(const WorldSession& world){return world.leader();}
    static void message(WorldSession& world){action(world,{{"op","message"},{"dialogue","fixture.message"}});}
    static void fresh(WorldSession& w){
        // Constructed action context, not a route or a modified production resource.
        w.newGame();w.eventRunning=false;w.eventReady=true;w.fadeMode=0;w.livePalette=w.targetPalette;
    }
    static std::string action(WorldSession& w,Json input){
        std::string next=input.value("next",std::string());bool immediate=false;
        if(!w.executeEventAction(input,input.value("value",0u),next)&&!w.executeSceneAction(input,immediate))
            throw std::runtime_error("Unknown component action");
        return next;
    }
    static void scene(WorldSession& w,unsigned map,unsigned visual){action(w,{{"op","prepare_scene"},{"map",map},{"visual",visual}});action(w,{{"op","commit_scene"}});w.livePalette=w.targetPalette;}
    static void effects(WorldSession& w){++w.frame;w.updateEffects();}
    static auto& pulse(WorldSession& w){return w.palettePulse;}
    static void openMenu(WorldSession& w){w.openFieldMenu();}
    static void fieldEncounterTransition(WorldSession& w){
        fresh(w);const auto palette=w.livePalette;
        w.field.contact=true;w.step(tt::InputActions{});
        if(!w.battling()||w.battle().phase!=BattlePhase::Opening)
            throw std::runtime_error("Field contact exposed an intermediate field frame: ");
        if(w.livePalette!=palette)throw std::runtime_error("Encounter blackened the field before starting battle");
        w.render();
    }
    static void battleExitHealth(WorldSession& w,bool gameOver){
        fresh(w);
        scene(w,512,512);
        // Isolated level-99 party for the Huang Turban field encounter.
        auto party=w.roster;
        for(CharacterId id:{1u,2u}){
            party.recruit(id);
            party.replaceRecord(id,w.rules.createCharacter(id,99));
        }
        w.commitPartyChange(party.snapshot());
        w.beginBattle(0,WorldSession::BattlePartySource::Party);
        auto& battle=const_cast<OriginalBattle&>(w.battle());
        const auto knockOut=[&](unsigned slot){
            auto& unit=battle.state.units[slot];
            if(!battle.rules.settle(unit,&battle.state.party[slot],unit.hp,CombatChange::DamageHp))
                throw std::runtime_error("Yellow Turban exit fixture did not defeat an ally");
            battle.state.clock.remove(slot);
        };
        knockOut(1);
        if(gameOver)knockOut(0);
        const auto outcome=gameOver?BattlePhase::Defeat:BattlePhase::Victory;
        bool resultShown=false;
        for(unsigned tick=0;tick<10000&&w.battling();++tick){
            if(!gameOver)for(const auto actor:battle.readyAllies())
                if(const auto target=battle.preferredTarget(actor,{}))w.battleCommand({actor,BattleAttack{target}});
            w.step(tick%17?InputActions{}:InputAction::Confirm);
            if(w.battling()&&battle.phase==outcome){
                resultShown=true;
                if(battle.state.units[1].hp!=0)
                    throw std::runtime_error("Yellow Turban results revived a fallen ally while still on screen");
            }
        }
        if(!resultShown||w.battling()||w.finished()!=gameOver||battle.state.units[1].hp!=0||
           w.party().character(2).hp!=(gameOver?0:1))
            throw std::runtime_error("Yellow Turban battle exit published the wrong fallen ally HP");
    }
    static void dialoguePacing(WorldSession& w){
        Json tokens=Json::array();for(unsigned i=0;i<64;++i)tokens.push_back({{"type","authored_glyph"},{"value",0x14e00}});
        const Json profile={{"segments",Json::array({{{"tokens",tokens},{"end_event",0}}})}};
        for(bool scripted:{false,true}){
            fresh(w);w.startDialogue(profile,scripted);
            for(unsigned i=0;i<9;++i)w.step(tt::InputActions{});
            if(w.message().count)throw std::runtime_error("Dialogue opening timing changed");
            for(unsigned i=0;i<8;++i)w.step(tt::InputActions{});
            if(w.message().count!=(scripted?4:16))throw std::runtime_error("Dialogue reveal is not twice the original rate");
        }
        fresh(w);w.startDialogue(profile,false);
        for(unsigned i=0;i<80;++i)w.step(tt::InputActions{});
        if(w.message().count!=48||!w.message().waiting)throw std::runtime_error("Faster text skipped the page barrier");
    }
    static std::vector<uint32_t> worldMapControls(WorldSession& w){
        fresh(w);w.step(tt::InputAction::WorldMap);
        if(!w.viewingWorldMap()||w.freeToMove()||w.canSave())throw std::runtime_error("World map did not open from town");
        const auto image=w.render();const auto before=w.observe();
        for(unsigned i=0;i<10;++i){w.render();w.step(tt::InputAction::WorldMap);}
        if(w.render()!=image||w.observe()!=before)throw std::runtime_error("World continued while viewing map");
        w.step(tt::InputActions{});w.step(tt::InputAction::Cancel);
        if(w.viewingWorldMap()||!w.freeToMove())throw std::runtime_error("Cancel failed to restore field control");
        scene(w,0,0);const auto original=w.sceneActors().encode();w.step(tt::InputActions{});w.step(tt::InputAction::WorldMap);
        if(!w.viewingWorldMap()||w.render()==image)throw std::runtime_error("Outdoor position marker is missing");
        const auto outdoor=w.render();
        w.step(tt::InputActions{});w.step(tt::InputAction::WorldMap);
        if(w.viewingWorldMap()||w.sceneActors().encode()!=original)throw std::runtime_error("Map toggle changed actors");
        return outdoor;
    }
    static void andingCast(WorldSession& w){
        fresh(w);w.startEvent(w.eventEntrance(0,31));
        for(unsigned i=0;i<3000;++i){
            w.step(i%17?tt::InputActions{}:tt::InputAction::Confirm);
            if(w.talking()&&w.node==u8"主线/区域00事件031/步骤010")break;
        }
        if(!w.talking())
            throw std::runtime_error("Anding dialogue fixture failed");
        const auto guest=w.instances.forRole(SceneActorSource::Story,u8"客人");
        if(!guest||w.instances.actor(*guest).reference.id!=28||w.instances.forRole(SceneActorSource::Story,u8"场景人物1"))
            throw std::runtime_error("Anding guard was not removed for Xiahou Yuan");
        for(const auto& actor:w.instances.snapshot().actors)
            if(actor.reference.kind==SceneActorKind::Npc&&actor.position.x==160&&actor.position.y==192&&actor.name!=*guest)
                throw std::runtime_error("Another NPC obscures Xiahou Yuan");
    }
    static void fieldFollowers(WorldSession& w){
        fresh(w);w.recruitForEvent(2,true);w.recruitForEvent(8,true);
        w.terrain=MapTerrain(w.scene.width,w.scene.height,std::vector<uint8_t>(MapTerrain::workspaceSize,0));
        auto checkLeaderOnly=[&]{
            const auto image=w.render();const auto all=w.instances.snapshot();auto single=all;
            single.actors.erase(std::remove_if(single.actors.begin(),single.actors.end(),[&](const SceneActor& actor){
                return actor.followsParty&&actor.role!=w.formationRole(0);
            }),single.actors.end());
            w.instances.restore(std::move(single));const auto expected=w.render();w.instances.restore(all);
            if(image!=expected)throw std::runtime_error("Field view draws companions through the leader");
        };
        checkLeaderOnly();
        const auto origin=w.leader().position;
        w.playerInput(tt::InputAction::East,TravelMode::Normal);
        for(unsigned i=0;i<32&&w.motion.busy();++i){++w.frame;w.updateMotion();}
        for(const auto& actor:w.instances.snapshot().actors)if(actor.followsParty)
            if(actor.position.x!=origin.x+32||actor.position.y!=origin.y)
                throw std::runtime_error("Field walking left a party member behind");
        checkLeaderOnly();
        w.applyMetadata(w.scene,w.instances,w.camera);
        const auto entry=w.leader().position;
        for(const auto& actor:w.instances.snapshot().actors)if(actor.followsParty)
            if(actor.position.x!=entry.x||actor.position.y!=entry.y)
                throw std::runtime_error("Map entry left a follower at the old map position");
    }
    static void regroupedPartyKeepsStagedEndpoint(WorldSession& w){
        fresh(w);
        // Isolated level-99 formation for the scene-to-field handoff.
        auto party=w.roster;
        for(CharacterId id:{1u,2u,3u}){
            party.recruit(id);
            party.replaceRecord(id,w.rules.createCharacter(id,99));
        }
        w.commitPartyChange(party.snapshot());
        const auto role=w.formationRole(0);
        const auto before=w.leader().position;
        action(w,{{"op","stage_roles"},{"actors",Json::array({
            {{"actor",role},{"reference",{{"kind","character"},{"id",1}}},
             {"position",{before.x,before.y,0}},{"facing",0},{"conversation",""}}
        })}});
        action(w,{{"op","position_actor"},{"actor",role},{"x",before.x+32},{"y",before.y}});
        action(w,{{"op","set_pose"},{"actor",role},{"pose",4}});
        action(w,{{"op","restore_party"}});
        if(w.sceneActors().forRole(SceneActorSource::Story,role))
            throw std::runtime_error("Party regroup kept the staged leader active");
        for(const auto& actor:w.sceneActors().snapshot().actors){
            if(actor.source!=SceneActorSource::Party||(!actor.followsParty&&actor.role!=role))continue;
            const auto& at=actor.position;
            if(at.x!=before.x+32||at.y!=before.y||at.pose!=4||at.direction!=255)
                throw std::runtime_error("Party regroup lost the staged leader endpoint or facing");
        }
    }
    static void zhangLiaoEntrance(WorldSession& w){
        fresh(w);auto position=w.leader().position;position.pose=4;position.direction=1;
        w.instances.setPosition(w.leader().name,position);w.startEvent(w.eventEntrance(0,42));
        bool first=false,second=false;
        for(unsigned frame=0;frame<16000;++frame){
            if(w.battling()){
                auto& battle=const_cast<OriginalBattle&>(w.battle());
                for(unsigned i=4;i<4u+battle.state.clock.enemyCount;++i){battle.state.units[i].knockOut();battle.state.units[i].active=false;}
                battle.phase=BattlePhase::Finished;battle.outcome=BattlePhase::Victory;
            }
            w.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
            if(w.talking()&&(w.node==u8"主线/区域00事件042/步骤018"||w.node==u8"主线/区域00事件042/步骤020")){
                const auto guardName=w.actorForScriptRole(u8"场景人物1"),generalName=w.actorForScriptRole(u8"同伴5");
                if(!guardName||!generalName)throw std::runtime_error("Zhang Liao scene cast is missing");
                const auto& guard=w.instances.actor(*guardName);const auto& general=w.instances.actor(*generalName);
                if(guard.reference.kind!=SceneActorKind::Npc||guard.reference.id!=8||guard.position.x!=128||guard.position.y!=192
                   ||general.reference.kind!=SceneActorKind::Npc||general.reference.id!=27||general.position.x!=160
                   ||!w.presentedPartyRoles.count(u8"同伴5"))throw std::runtime_error("Zhang Liao entrance lost the general or moving soldier");
                if(w.node==u8"主线/区域00事件042/步骤018"){
                    if(general.position.y!=160)throw std::runtime_error("Zhang Liao first entrance position differs");first=true;
                }else{
                    if(general.position.y!=192)throw std::runtime_error("Zhang Liao approach did not complete");second=true;
                }
                w.render();
            }
            if(first&&second&&w.freeToMove())break;
        }
        if(!first||!second||!w.canSave()||w.presentedPartyRoles!=std::set<std::string>{w.formationRole(0)})
            throw std::runtime_error("Zhang Liao scene failed to restore field presentation: ");
    }
    static auto& sequence(WorldSession& w){return w.sceneSequence;}
    static auto& falling(WorldSession& w){return w.falling;}
    static bool overlay(const WorldSession& w){return w.screenOverlay;}
    static bool ready(const WorldSession& w){return w.eventReady;}
    static unsigned fade(const WorldSession& w){return w.fadeMode;}
    static int shift(const WorldSession& w){return w.characterPaletteShift;}
    static unsigned selector(const WorldSession& w){return w.selector;}
    static bool narration(const WorldSession& w){return w.narration.active;}
    static bool credits(const WorldSession& w){return w.credits.active;}
    static bool camera(const WorldSession& w){return w.camera.busy();}
    static bool moving(const WorldSession& w){return w.motion.busy()||w.reaction.active();}
    static Json variables(const WorldSession& w){return w.campaign.encode().at("state");}
    static unsigned quantity(const WorldSession& w,unsigned item){return w.inventory.quantity(item);}
    static void fullBag(WorldSession& w){tt::test::fillInventorySlots(w.inventory,1,255);}
    static void fixtureMembers(WorldSession& w){auto party=w.roster;party.recruit(2);w.commitPartyChange(party.snapshot());}
    static const Json& flags(const WorldSession& w){return w.mapProgress.at("flags");}
    static const Json& conversations(const WorldSession& w){return w.npcDialogues.at("groups");}
    static std::string conversation(const WorldSession& w,const std::string& group){return w.storyProgress().conversationStage(group,conversations(w).at(group));}
    static Json visibleNpcs(const WorldSession& w){Json result=Json::array();for(const auto& actor:w.instances.snapshot().actors)if(actor.reference.kind==SceneActorKind::Npc)result.push_back(actor.name);return result;}
    static void program(WorldSession& w,const std::string& entry){w.node=entry;w.eventRunning=w.eventReady=true;}
    static bool sharesStory(const WorldSession& a,const WorldSession& b){
        return &a.events==&b.events && &a.npcScenes==&b.npcScenes &&
               &a.npcDialogues==&b.npcDialogues && &a.mapProgress==&b.mapProgress;
    }
    static void poll(WorldSession& w){w.pollEvent();}
    static bool running(const WorldSession& w){return w.eventRunning;}
};
}
namespace {
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid event domain action accepted");}

tt::Json storyFixture(const tt::ResourceBundle& resources){
    auto events=resources.json("original_events.json");
    const auto counter=events.at("campaign").at("state").begin().key();
    const auto& conversations=resources.json("npc_dialogues.json").at("groups");
    events["dialogues"]["fixture.message"]=conversations.begin().value().at("profiles").begin().value();
    events["nodes"].update(tt::Json{
        {"component.condition",{{"op","condition"},{"when",{{"state",{{"name",counter},{"equals",0}}}}},{"yes","component.yes"},{"no","component.no"},{"next","component.done"}}},
        {"component.select",{{"op","select"},{"targets",{{"0","component.yes"},{"1","component.no"}}}}},
        {"component.loop",{{"op","jump"},{"next","component.loop"}}},
        {"component.yes",{{"op","set_variable"},{"key",counter},{"value",1},{"next","component.done"}}},
        {"component.no",{{"op","set_variable"},{"key",counter},{"value",2},{"next","component.done"}}},
        {"component.done",{{"op","end"}}}});
    return {{"schema",2},{"resources",{{"original_events.json",std::move(events)}}}};
}
}
int main(int argc,char** argv){try{
    check(argc==3||argc==4,"Expected current compiled content, isolated output and optional screenshot");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[2]);
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",storyFixture(tt::ResourceBundle(source)));
    tt::Content content(root);const tt::ResourceBundle resources(content);
    tt::WorldSession world(content);using Access=tt::WorldScenarioTestAccess;
    Access::dialoguePacing(world);const auto mapImage=Access::worldMapControls(world);
    if(argc==4){std::ofstream image(argv[3],std::ios::binary);image<<"P6\n320 224\n255\n";for(auto pixel:mapImage){const char rgb[3]={char(pixel>>16),char(pixel>>8),char(pixel)};image.write(rgb,3);}}
    Access::fieldFollowers(world);
    Access::regroupedPartyKeepsStagedEndpoint(world);
    Access::fieldEncounterTransition(world);
    Access::battleExitHealth(world,false);
    Access::battleExitHealth(world,true);
    Access::andingCast(world);
    Access::zhangLiaoEntrance(world);
    Access::fresh(world);
    for(const auto* mode:{"grow","shrink","off"}){Access::action(world,{{"op","field_wave"},{"mode",mode}});check(world.observe().at("wave").at("mode")==mode,"Wave action did not publish the selected domain mode");}
    const auto wave=world.observe();rejects([&]{Access::action(world,{{"op","field_wave"},{"mode","unknown"}});});check(world.observe()==wave,"Bad wave action changed the world");
    Access::action(world,{{"op","palette_pulse"},{"enabled",true}});check(Access::pulse(world).enabled,"Palette pulse did not enable");
    Access::action(world,{{"op","toggle_palette_pulse"}});check(!Access::pulse(world).enabled,"Palette pulse toggle did not disable");
    Access::action(world,{{"op","palette_pulse"},{"enabled",false}});
    Access::action(world,{{"op","flash"}});check(world.observe().at("flash")=="queued","Flash did not queue");
    Access::effects(world);check(world.observe().at("flash")=="visible","Flash did not become visible on update");
    Access::effects(world);check(world.observe().at("flash")=="off","Flash did not finish");
    for(const auto* op:{"fade_out","fade_in","fade_white","fade_from_white"}){
        Access::action(world,{{"op","fade_settings"},{"mask",15},{"rate",1}});Access::action(world,{{"op",op}});
        check(Access::fade(world)&&!Access::ready(world),"Fade did not hold its event");
        unsigned ticks=0;while(Access::fade(world)&&ticks++<40)Access::effects(world);
        check(!Access::fade(world)&&Access::ready(world),"Fade did not complete and release its event");
    }
    check(Access::shift(world)==0,"Fade from white did not restore the character palette shift");
    // Maps are actual declarations used by the corresponding authored effects.
    Access::scene(world,4355,4358);
    Access::action(world,{{"op","screen_overlay"},{"enabled",true}});check(Access::overlay(world),"Screen overlay did not enable");
    Access::action(world,{{"op","toggle_screen_overlay"}});check(!Access::overlay(world),"Screen overlay did not toggle off");
    const auto scenery=resources.json("original_decorations.json").at("objects").at(0).at("name");
    Access::action(world,{{"op","scene_object"},{"object",scenery},{"visible",true}});
    auto visible=world.observe().at("visible_scene_objects");check(std::find(visible.begin(),visible.end(),scenery)!=visible.end(),"Named scene object did not become visible");
    Access::action(world,{{"op","toggle_scene_object"},{"object",scenery}});
    visible=world.observe().at("visible_scene_objects");check(std::find(visible.begin(),visible.end(),scenery)==visible.end(),"Named scene object toggle did not hide it");
    auto before=world.observe();rejects([&]{Access::action(world,{{"op","scene_object"},{"object","undeclared"},{"visible",true}});});check(world.observe()==before,"Bad scene object changed state");
    Access::scene(world,1798,1792);
    Access::action(world,{{"op","scene_sequence"},{"enabled",true},{"phase",28}});
    check(Access::sequence(world).commands().at(1).at(2)==0x52,"Scene sequence action did not display the requested phase");
    before=world.observe();rejects([&]{Access::action(world,{{"op","scene_sequence"},{"enabled",true},{"phase",31}});});check(world.observe()==before,"Invalid sequence phase changed state");
    Access::action(world,{{"op","scene_sequence"},{"enabled",false},{"phase",0}});check(Access::sequence(world).commands().empty(),"Disabled sequence retained commands");
    Access::scene(world,1800,1792);Access::action(world,{{"op","falling_effect"}});check(Access::falling(world).active,"Falling action did not start");
    for(unsigned i=0;i<100&&Access::falling(world).active;++i)Access::falling(world).step();check(!Access::falling(world).active,"Falling action never completed");
    Access::fresh(world);const auto first=Access::flags(world).at(0),second=Access::flags(world).at(1);
    Access::action(world,{{"op","set_progress"},{"flag",first}});Access::action(world,{{"op","toggle_progress"},{"flag",second}});
    Access::action(world,{{"op","count_progress"},{"flags",{first,second}},{"sound",0x9a}});check(Access::selector(world)==2,"Named progress count did not include both flags");
    Access::action(world,{{"op","clear_progress"},{"flag",first}});Access::action(world,{{"op","toggle_progress"},{"flag",second}});
    Access::action(world,{{"op","count_progress"},{"flags",{first,second}},{"sound",0x9a}});check(Access::selector(world)==0,"Named progress clear/toggle did not remove flags");
    before=world.observe();rejects([&]{Access::action(world,{{"op","count_progress"},{"flags",{first,first}},{"sound",0x9a}});});check(world.observe()==before,"Duplicate progress count changed state");
    for(const auto& row:Access::conversations(world).items())if(row.value().at("order").size()>1){
        const auto& order=row.value().at("order");Access::action(world,{{"op","increment_conversation"},{"group",row.key()}});check(Access::conversation(world,row.key())==order.at(1),"Conversation increment did not use declared order");
        Access::action(world,{{"op","set_conversation"},{"group",row.key()},{"stage",order.back()}});before=world.observe();
        rejects([&]{Access::action(world,{{"op","increment_conversation"},{"group",row.key()}});});check(world.observe()==before,"Conversation overflow changed state");break;
    }
    const auto npcs=Access::visibleNpcs(world);check(!npcs.empty(),"NPC visibility fixture has no declared NPCs");
    Access::action(world,{{"op","set_npc_visibility"},{"map",262},{"visible",tt::Json::array()}});
    for(const auto& name:npcs)check(world.sceneActors().actor(name).visibility==tt::SceneActorVisibility::Hidden,"NPC action left a layout actor visible");
    Access::action(world,{{"op","set_npc_visibility"},{"map",262},{"visible",npcs}});
    before=world.observe();rejects([&]{Access::action(world,{{"op","set_npc_visibility"},{"map",262},{"visible",{"undeclared"}}});});check(world.observe()==before,"Bad NPC visibility changed state");
    const auto roles=resources.json("original_events.json").at("party_roles");
    Access::action(world,{{"op","grid_walk_animation"},{"frozen",true}});check(world.observe().at("animation").at("frozen")==true,"Grid animation policy did not freeze");
    Access::action(world,{{"op","pixel_walk_animation"},{"disabled_roles",{roles.at(0)}}});check(world.observe().at("animation").at("disabled")==tt::Json::array({roles.at(0)}),"Pixel animation did not use named roles");
    Access::action(world,{{"op","grid_walk_animation"},{"frozen",false}});Access::action(world,{{"op","pixel_walk_animation"},{"disabled_roles",tt::Json::array()}});
    for(const auto& invalid:tt::Json::array({
        {{"op","stage_roles"},{"actors",tt::Json::array({{{"actor",roles.at(0)},{"reference",{{"kind","unknown"},{"id",1}}},{"position",{0,0,0}},{"facing",0},{"conversation",""}}})}},
        {{"op","pixel_walk_animation"},{"disabled_roles",{"undeclared"}}},
        {{"op","set_hidden_party"},{"hidden_roles",{"undeclared"}}},
        {{"op","set_progress"},{"flag","undeclared"}}})){
        before=world.observe();rejects([&]{Access::action(world,invalid);});check(world.observe()==before,"Rejected named-domain declaration changed world state");
    }
    Access::action(world,{{"op","set_hidden_party"},{"hidden_roles",{roles.at(0)}}});
    check(Access::leader(world).visibility==tt::SceneActorVisibility::Hidden,"Hidden-role policy did not apply to the active named actor");
    Access::action(world,{{"op","set_hidden_party"},{"hidden_roles",tt::Json::array()}});
    Access::fresh(world);
    const auto counter=Access::variables(world).begin().key();
    tt::WorldSession independentSession(content);
    const auto independentState=Access::variables(independentSession);
    check(Access::sharesStory(world,independentSession),"Sessions copied the same static story resources");
    Access::action(world,{{"op","set_variable"},{"key",counter},{"value",7}});Access::action(world,{{"op","increment_variable"},{"key",counter},{"value",2}});
    check(Access::variables(world).at(counter)==9,"Named campaign counter did not set/increment");
    check(Access::variables(independentSession)==independentState,"A shared story resource leaked session progress");
    const auto variables=Access::variables(world);rejects([&]{Access::action(world,{{"op","set_variable"},{"key","undeclared"},{"value",1}});});check(Access::variables(world)==variables,"Unknown variable changed declared counters");
    for(unsigned start:{0u,1u}){
        Access::action(world,{{"op","set_variable"},{"key",counter},{"value",start}});Access::program(world,"component.condition");
        for(unsigned i=0;i<4&&Access::running(world);++i)Access::poll(world);
        check(!Access::running(world)&&Access::variables(world).at(counter)==(start?2:1),"Scheduler did not execute the selected condition arm");
    }
    for(unsigned facing:{0u,1u}){
        Access::action(world,{{"op","set_pose"},{"actor",roles.at(0)},{"pose",facing*4}});Access::action(world,{{"op","read_facing"}});
        Access::program(world,"component.select");for(unsigned i=0;i<4&&Access::running(world);++i)Access::poll(world);
        check(!Access::running(world)&&Access::variables(world).at(counter)==(facing?2:1),"Selector did not execute its declared arm");
    }
    Access::action(world,{{"op","set_pose"},{"actor",roles.at(0)},{"pose",8}});Access::action(world,{{"op","read_facing"}});
    Access::program(world,"component.select");const auto selectedState=Access::variables(world);
    rejects([&]{Access::poll(world);});check(Access::variables(world)==selectedState,"Unknown selector arm changed named state");
    Access::program(world,"component.loop");
    const auto loopState=Access::variables(world);rejects([&]{Access::poll(world);});check(Access::variables(world)==loopState,"Instruction budget guard altered named progress");
    Access::fresh(world);
    const tt::Json grant={{"op","grant_item"},{"value",1},{"success","awarded"},{"failure","full"}};
    check(Access::action(world,grant)=="awarded"&&Access::quantity(world,1)==1,"Grant did not follow its success branch");
    Access::fullBag(world);const auto full=Access::quantity(world,1);
    check(Access::action(world,grant)=="full"&&Access::quantity(world,1)==full,"Full bag grant changed stock or followed success");
    Access::fresh(world);
    Access::message(world);check(world.talking()&&!world.canSave(),"Authored dialogue did not hold its context");
    for(unsigned i=0;i<2000&&world.talking();++i)world.step(i%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(!world.talking(),"Authored dialogue did not return cleanly");
    Access::fresh(world);Access::action(world,{{"op","shop"},{"shop","shop_000"}});
    check(world.interaction().kind==tt::WorldInteractionKind::Shop&&!world.canSave(),"Shop did not hold a stable-save gate");
    auto tap=[&](tt::InputAction key){world.step(tt::InputActions{});world.step(key);};
    const auto inventory=resources.json("original_inventory.json");const unsigned item=inventory.at("shops").at("shop_000").at(0),price=inventory.at("prices").at(item);
    const auto gold=world.observe().at("gold").get<unsigned>();
    tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);
    check(Access::quantity(world,item)==1&&world.observe().at("gold")==gold-price,"Shop purchase did not exchange the declared price for stock");
    tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);check(world.interaction().kind==tt::WorldInteractionKind::None&&Access::ready(world),"Shop exit did not release its event");
    for(const auto* operation:{"reward","treasure"}){
        Access::fresh(world);auto input=tt::Json{{"op",operation},{"reward",{{"kind","cash"},{"id",3},{"amount",1000}}}};if(std::string(operation)=="reward")input["from_backup"]=false;
        const auto old=world.observe().at("gold").get<unsigned>();Access::action(world,input);
        check(world.observe().at("gold")==old+1000,"Reward action changed its declared cash amount");
        check(world.fieldInteraction().treasureState().collectWorldTreasure==(std::string(operation)=="treasure"),"Source reward incorrectly collected a map treasure");
    }
    Access::fresh(world);Access::action(world,{{"op","remember_formation"}});Access::action(world,{{"op","select_party_tactic"},{"reward",{{"kind","tactic"},{"id",1}}}});
    check(world.interaction().kind==tt::WorldInteractionKind::TacticRecipient&&world.fieldInteraction().treasureState().fromBackup,"Party tactic selection lost remembered-party context");
    Access::fresh(world);Access::fixtureMembers(world);Access::action(world,{{"op","set_formation"},{"members",{1,2,0,0,0,0,0,0}}});Access::action(world,{{"op","remember_formation"}});
    Access::action(world,{{"op","set_formation"},{"members",{2,1,0,0,0,0,0,0}}});Access::action(world,{{"op","restore_formation"}});
    check(world.party().snapshot().formation[0]==1&&world.party().snapshot().formation[1]==2,"Formation restore did not restore remembered identities");
    Access::action(world,{{"op","assemble_formation"},{"members",{1,0,0,0,0,0,0,0}},{"retain",{2}}});
    check(world.party().snapshot().formation[1]==2,"Assembled formation did not retain its declared member");
    const auto base=world.sceneActors().encode();
    const auto at=Access::leader(world).position;
    Access::action(world,{{"op","cast_actors"},{"operations",tt::Json::array({{{"op","place_actor"},{"actor","component.cast"},{"reference",{{"kind","character"},{"id",1}}},{"position",{at.x,at.y,0}}}})}});
    Access::action(world,{{"op","move_actors"},{"space","pixel"},{"speed",2},{"targets",tt::Json::array({{{"actor","component.cast"},{"position",{at.x+4,at.y,4}}}})}});
    for(unsigned i=0;i<100&&Access::moving(world);++i)world.step(tt::InputActions{});
    check(!Access::moving(world)&&world.sceneActors().actor("component.cast").position.x==at.x+4,"Named actor move did not complete");
    Access::action(world,{{"op","actor_state"},{"targets",tt::Json::array({{{"actor","component.cast"},{"pose",8}}})}});
    check(world.sceneActors().actor("component.cast").position.pose==8,"Actor state action lost its pose");
    Access::action(world,{{"op","actor_reaction"},{"effect","pulse"},{"targets",tt::Json::array({{{"actor","component.cast"}}})}});
    for(unsigned i=0;i<100&&Access::moving(world);++i)world.step(tt::InputActions{});
    check(!Access::moving(world),"Named actor reaction did not finish");
    Access::action(world,{{"op","release_actors"},{"targets",tt::Json::array({{{"actor","component.cast"}}})}});Access::action(world,{{"op","release_cast"}});
    check(world.sceneActors().encode()==base,"Release actions did not restore displaced actors");
    Access::action(world,{{"op","position_actor"},{"actor","领队"},{"x",at.x+4},{"y",at.y}});
    check(Access::leader(world).position.x==at.x+4,"Position action did not address a named role");
    const auto camera=world.observe().at("camera");
    Access::action(world,{{"op","pan_camera"},{"x",camera.at("x").get<int>()/32+1},{"y",camera.at("y").get<int>()/32},{"speed",4},{"asynchronous",true},{"policy","start"}});Access::action(world,{{"op","await_camera"}});
    check(!Access::ready(world),"Await camera did not attach to the asynchronous operation");
    for(unsigned i=0;i<100&&Access::camera(world);++i)world.step(tt::InputActions{});
    check(!Access::camera(world)&&Access::ready(world),"Awaited camera did not complete and release");
    before=world.observe();rejects([&]{Access::action(world,{{"op","undeclared_action"}});});check(world.observe()==before,"Unknown action changed state");
    Access::fresh(world);const auto origin=Access::leader(world).position;
    const int destinationX=origin.x/32+1,destinationY=origin.y/32;
    const auto walkWith=[&](tt::Json followers){
        Access::action(world,{{"op","walk_leader"},{"x",destinationX},{"y",destinationY},{"speed",2},{"await_arrival",true},
                              {"followers",{{"kind","selected"},{"ids",std::move(followers)}}}});
    };
    before=world.observe();rejects([&]{walkWith({1});});
    check(world.observe()==before,"A leader listed as its own follower changed movement state");
    walkWith(tt::Json::array());
    check(!world.freeToMove()&&!world.canSave(),"Authored walking did not hold movement/save gates");
    for(unsigned i=0;i<100&&!world.freeToMove();++i)world.step(tt::InputActions{});
    const auto& walked=Access::leader(world).position;
    check(world.freeToMove()&&walked.x==destinationX*32&&walked.y==destinationY*32,"Authored leader walk did not reach its cell");
    Access::fresh(world);Access::fixtureMembers(world);
    const auto followerStart=world.sceneActors().actor("party/2").position;
    walkWith({2});
    for(unsigned i=0;i<100&&!world.freeToMove();++i)world.step(tt::InputActions{});
    const auto& followerEnd=world.sceneActors().actor("party/2").position;
    check(world.freeToMove()&&followerEnd.x==followerStart.x+32&&followerEnd.y==followerStart.y,
          "Selected walking follower did not preserve its offset");
    world.drainAudio();const auto music=resources.json("assets/audio/manifest.json").at("tracks").at(0).at("command");
    Access::action(world,{{"op","music"},{"value",music}});Access::action(world,{{"op","sound"},{"value",0x9a}});
    check(world.drainAudio()==std::vector<tt::PlaybackRequest>{tt::MusicId(music.get<uint16_t>()),tt::SoundId::BattleCursor},"Music/sound actions did not publish ordered domain requests");
    Access::fresh(world);
    Access::action(world,{{"op","assemble_formation"},{"members",{1,0,0,0,0,0,0,0}},{"retain",tt::Json::array()}});
    const auto partyBeforeBattle=world.party().encode();
    Access::action(world,{{"op","battle"},{"value",0}});
    check(world.battling()&&!world.canSave()&&world.battle().state.clock.allyCount==1&&world.battle().state.party[0].id==1&&world.party().encode()==partyBeforeBattle,
          "Battle did not consume the assembled team order without changing the roster");
    Access::fresh(world);const auto narration=resources.json("original_narration.json").at("messages").begin().key();
    Access::action(world,{{"op","full_screen_message"},{"value",std::stoul(narration)}});check(Access::narration(world)&&!Access::ready(world),"Narration did not hold its event");
    Access::fresh(world);Access::action(world,{{"op","credits"}});check(Access::credits(world)&&!Access::ready(world),"Credits did not hold its event");
    Access::fresh(world);Access::action(world,{{"op","ending_card"}});check(world.finished()&&Access::credits(world)&&!world.canSave(),"Ending action did not enter its terminal state");
    Access::fresh(world);Access::openMenu(world);
    auto recordTap=[&](tt::InputAction key){world.step(tt::InputActions{});world.step(key);};
    for(unsigned i=0;i<8;++i)recordTap(tt::InputAction::South);
    recordTap(tt::InputAction::Confirm);check(world.fieldInteraction().menuState().page==tt::MenuPage::Records,"Three-slot save menu did not open");
    recordTap(tt::InputAction::East);recordTap(tt::InputAction::Confirm);recordTap(tt::InputAction::South);recordTap(tt::InputAction::South);recordTap(tt::InputAction::Confirm);
    const auto request=world.takeRecordRequest();
    check(request&&request->action==tt::RecordAction::Load&&request->slot==2,"Three-slot save menu did not request the selected slot");
    check(world.fieldInteraction().menuState().stage==tt::MenuStage::Overview,"Save menu did not return to actions");
    std::cout<<"PASS constructed event domain effects, field followers, map entry, three-slot request and narration/end states; no natural-route or BIN claim\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
