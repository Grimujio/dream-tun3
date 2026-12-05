#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>
#include <functional>

namespace {
using namespace tt;
struct EnsembleFixture {
    static std::unique_ptr<WorldSession> session(const Content& content){
        auto world=test::stableNewGameSession(content);
        auto party=world->party();
        for(const CharacterId id:{2u,3u,8u,42u})party.recruit(id);
        for(const CharacterId id:{2u,3u})party.replaceRecord(id,party.characterAtLevel(id,5000));
        party.setFormation({1,2,0,0,8,0,0,0});
        world->commitParty(party.snapshot());
        auto actors=world->sceneActors();
        actors.place({"fixture.guest",SceneActorReference::npc(27),{96,160,0,255,{}}});
        for(unsigned n=0;n<20;++n)
            actors.place({"fixture.bystander."+std::to_string(n),SceneActorReference::npc(2),{64+int(n)*16,192,0,255,{}}});
        auto checkpoint=world->checkpoint();
        checkpoint.at("scene")=actors.encode();
        return WorldSession::fromCheckpoint(content,checkpoint);
    }
    static bool moving(const WorldSession& world){
        const auto motion=world.observe().at("motion");
        return motion.at("status")==unsigned(SceneMotionStatus::Running)||!motion.at("pending").empty();
    }
    static void action(WorldSession& world,const Json& instruction){
        std::string next;
        if(!world.executeEventAction(instruction,instruction.value("value",0u),next))
            throw std::runtime_error("Unknown fixture action");
    }
    static void cast(WorldSession& world,const Json& actions){action(world,{{"op","cast_actors"},{"operations",actions}});}
    static void release(WorldSession& world){action(world,{{"op","release_cast"}});}
    static void move(WorldSession& world,Json instruction){instruction["op"]="move_actors";action(world,instruction);}
    static void edit(WorldSession& world,Json instruction){instruction["op"]="actor_state";action(world,instruction);}
    static void retire(WorldSession& world,Json instruction){instruction["op"]="release_actors";action(world,instruction);}
    static void react(WorldSession& world,Json instruction){instruction["op"]="actor_reaction";action(world,instruction);}
    static auto reactionState(const WorldSession& world){return world.observe().at("reaction");}
    static auto reactionCommands(const WorldSession& world){
        SceneReaction reaction;
        reaction.restore(reactionState(world));
        return reaction.commands();
    }
    static bool ready(const WorldSession& world){return world.observe().at("event").at(1).get<bool>();}
    static void setFormation(WorldSession& world,const Json& members){action(world,{{"op","set_formation"},{"members",members}});}
    static void menuKey(WorldSession& world,InputAction key){world.step();world.step(key);}
    static void rememberFormation(WorldSession& world){world.rememberFormation();}
    static void restoreFormation(WorldSession& world){world.restoreFormation();}
    static Json formationBackup(const WorldSession& world){return world.observe().at("remembered_formation");}
    static void advanceRecords(WorldSession& world){
        auto party=world.party();
        party.replaceRecord(1,party.characterAtLevel(1,2));
        party.setRear(1,true);
        world.commitParty(party.snapshot());
    }
    static void walking(WorldSession& world){
        const auto at=world.sceneActors().actor("party/1").position;
        action(world,{{"op","walk_leader"},{"x",at.x/32+1},{"y",at.y/32},{"speed",2},{"await_arrival",true},
            {"followers",{{"kind","selected"},{"ids",Json::array()}}}});
    }
    static bool ordinaryWalk(WorldSession& world){
        for(const auto key:{InputAction::East,InputAction::West,InputAction::South,InputAction::North}){
            world.step(key);
            if(moving(world))return true;
        }
        return false;
    }
    static bool activeMovement(const WorldSession& world){
        const auto observation=world.observe();
        SceneCamera camera;
        camera.restore(observation.at("camera"));
        return moving(world)||observation.at("motion").at("script_walking").get<bool>()||camera.busy()
            ||observation.at("reaction").at("kind")!="none";
    }
    static void moveGuest(WorldSession& world,int x){
        edit(world,{{"targets",Json::array({{{"actor","fixture.guest"},{"lifetime","layout"},
            {"reference",{{"kind","npc"},{"id",27}}},{"position",{x,160}}}})}});
    }
    static Json transaction(const WorldSession& world){
        return {{"world",world.observe()},{"party",world.party().encode()},{"scene",world.sceneActors().encode()},
            {"generation",world.sceneActors().generation()},{"can_save",world.canSave()}};
    }
};
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
template<class Operation>void rejects(Operation action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid ensemble operation was accepted");}
void write(const tt::fs::path& path,const tt::Json& doc){std::ofstream out(path);out<<doc.dump(2)<<'\n';if(!out)throw std::runtime_error("Cannot write isolated ensemble content");}
tt::Json stationary(const tt::SceneActors& actors){
    auto result=actors.encode();auto& rows=result["actors"];
    rows.erase(std::remove_if(rows.begin(),rows.end(),[](const tt::Json& row){return (row.at("reference").at("kind")=="character"&&row.at("reference").at("id")==8)||row.at("name").get<std::string>().find("演出任务/actors/")==0;}),rows.end());
    return result;
}
void endpoint(const tt::WorldSession& w,const std::string& name,int x,int y){const auto& at=w.sceneActors().actor("演出任务/actors/"+name).position;check(at.x==x&&at.y==y,"Wrong named endpoint: "+name);}
void formationBackupCases(const tt::Content& content,const tt::Json& actions){
    using Access=EnsembleFixture;
    const tt::Json alternate = { 2, 1, 42, 0, 8, 0, 0, 0, 0 }, third = { 8, 2, 0, 0, 1, 0, 42, 0, 0 };
    auto session=Access::session(content);auto& world=*session;
    const auto before=Access::transaction(world);rejects([&]{Access::restoreFormation(world);});
    check(Access::transaction(world)==before,"Empty backup restoration changed the world");
    Access::rememberFormation(world);Access::setFormation(world,alternate);Access::rememberFormation(world);
    check(Access::formationBackup(world)==alternate,"Repeated backup retained an older formation");
    Access::setFormation(world,third);Access::advanceRecords(world);const auto current=world.party().encode();
    auto loaded=tt::WorldSession::fromCheckpoint(content,world.checkpoint());Access::restoreFormation(*loaded);
    check(tt::Json(loaded->party().snapshot().formation)==alternate,"Loaded formation backup changed");
    for(const char* key:{"records","rear"})check(loaded->party().encode().at(key)==current.at(key),std::string("Restore rolled back ")+key);
    check(loaded->sceneActors().contains("fixture.guest"),"Formation restore lost independent guest");
    Access::cast(*loaded,actions);const auto active=Access::transaction(*loaded);
    rejects([&]{Access::restoreFormation(*loaded);});check(Access::transaction(*loaded)==active,"Formation restore changed active cast");
    Access::release(*loaded);
}
void formationContextCases(const tt::Content& content,const tt::Json& actions,const tt::fs::path& output){
    using Access = EnsembleFixture;
    const tt::Json alternate = { 2, 1, 42, 0, 8, 0, 0, 0, 0 };
    tt::Json results = tt::Json::array();
    for(const std::string context:{"cast","grid","pixel","leader-walk","ordinary-walk","camera","reaction","prepared-scene","battle"}){
        auto session=Access::session(content);auto& w=*session;Access::rememberFormation(w);
        if(context=="cast")Access::cast(w,actions);
        else if(context=="grid"||context=="pixel"){
            const bool pixel=context=="pixel";
            Access::move(w,{{"space",context},{"speed",2},{"targets",tt::Json::array({{{"actor","fixture.guest"},{"lifetime","layout"},{"reference",{{"kind","npc"},{"id",27}}},{"position",{pixel?104:4,pixel?163:5,0}}}})}});
        }else if(context=="leader-walk")Access::walking(w);
        else if(context=="ordinary-walk")check(Access::ordinaryWalk(w),"No ordinary collision-valid fixture step");
        else if(context=="camera"){Access::action(w,{{"op","pan_camera"},{"x",1},{"y",1},{"speed",2},{"asynchronous",true},{"policy","start"}});check(!w.canSave(),"Queued camera pan allowed a save");}
        else if(context=="reaction"){Access::react(w,{{"effect","pulse"},{"targets",tt::Json::array({{{"actor","fixture.guest"},{"lifetime","layout"},{"reference",{{"kind","npc"},{"id",27}}}}})}});check(!w.canSave(),"Queued reaction allowed a save");}
        else if(context=="prepared-scene")Access::action(w,{{"op","prepare_scene"},{"map",512},{"visual",512}});
        else {
            Access::action(w, { { "op", "prepare_scene" }, { "map", 512 }, { "visual", 512 } });
            Access::action(w, { { "op", "commit_scene" } });
            Access::setFormation(w, { 1, 2, 3, 42, 0, 0, 0, 0, 0 });
            Access::action(w, { { "op", "battle" }, { "value", 0 } });
            check(w.battling(), "Context battle did not start");
        }
        const auto before=Access::transaction(w);const auto pixels=w.render();
        for(bool restore:{false,true}){rejects([&]{if(restore)Access::restoreFormation(w);else Access::setFormation(w,alternate);});check(Access::transaction(w)==before&&w.render()==pixels,"Formation refusal changed state or pixels in "+context);}
        unsigned frames=0;
        if(context=="cast")Access::release(w);
        else if(context=="prepared-scene")Access::action(w,{{"op","commit_scene"}});
        else if(context=="battle")for(;frames<30000&&w.battling();++frames){unsigned target=4;while(target<8&&(!w.battle().state.units[target].active||!w.battle().state.units[target].hp||(w.battle().state.units[target].outOfFight())))++target;if(target<8)for(auto actor:w.battle().readyAllies())w.battleCommand({actor,tt::BattleAttack{target}});w.step(frames%17==0?tt::InputAction::Confirm:tt::InputActions{});}
        else if(context=="reaction")for(;frames<2000&&Access::activeMovement(w);++frames)w.step();
        else for(;frames<2000&&Access::activeMovement(w);++frames)w.step();
        check(!w.battling()&&!w.finished()&&!Access::activeMovement(w),"Context did not finish: "+context+" ");
        const auto afterAction=w.party().encode(),backup=Access::formationBackup(w);
        Access::setFormation(w,alternate);Access::restoreFormation(w);const auto restored=w.party().encode();
        check(restored.at("records")==afterAction.at("records")&&
              restored.at("rear")==afterAction.at("rear")&&restored.at("formation")==backup,
              "Formation retry changed records or omitted the remembered order in "+context);
        results.push_back({{"context",context},{"completion_frames",frames},{"refusal_and_retry",true}});
    }
    write(output/"formation-contexts.json",{{"cases",results},{"constructed_components",true},{"natural_route_claim",false}});
}
void menuPartyCases(const tt::Content& content){
    using Access=EnsembleFixture;
    auto session=Access::session(content);auto& world=*session;
    Access::setFormation(world, { 1, 2, 0, 0, 8, 42, 0, 0, 0 });
    const auto rejected=world.party().encode(),sceneBefore=world.sceneActors().encode();
    const auto& roles=content.storyEvents().at("party_roles");
    auto seatActor=[&](size_t seat){
        const auto name=world.sceneActors().forRole(tt::SceneActorSource::Party,roles.at(seat));
        return name?world.sceneActors().actor(*name).reference.id:0;
    };
    world.step(InputAction::Menu);
    for(unsigned key=0;key<6;++key)Access::menuKey(world,tt::InputAction::South);
    Access::menuKey(world,tt::InputAction::Confirm);
    check(world.fieldInteraction().menuState().page==tt::MenuPage::Formation,"Party menu did not open the formation page");
    Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().encode()==rejected&&world.sceneActors().encode()==sceneBefore,"Empty formation slot was accepted");
    Access::menuKey(world,tt::InputAction::North);Access::menuKey(world,tt::InputAction::North);
    Access::menuKey(world, tt::InputAction::Confirm);
    Access::menuKey(world, tt::InputAction::South);
    Access::menuKey(world, tt::InputAction::Confirm);
    check(world.party().snapshot().formation == tt::PartyFormation{ 2, 1, 0, 0, 8, 42, 0, 0, 0 } && seatActor(0) == 2 &&
              seatActor(1) == 1,
          "Formal party exchange did not update roster and scene seats");
    Access::menuKey(world,tt::InputAction::Confirm);
    Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().isRear(2)&&!world.party().isRear(1),"Formation confirmation did not toggle rear rank");
    Access::menuKey(world,tt::InputAction::Cancel);Access::menuKey(world,tt::InputAction::North);Access::menuKey(world,tt::InputAction::Confirm);
    check(world.fieldInteraction().menuState().page==tt::MenuPage::Reserve,"Party menu did not open the reserve page");
    check(world.render().size() == 320 * 224, "Expanded reserve menu could not render");
    Access::menuKey(world, tt::InputAction::Confirm);
    Access::menuKey(world, tt::InputAction::East);
    Access::menuKey(world, tt::InputAction::South);
    Access::menuKey(world, tt::InputAction::Confirm);
    check(world.party().snapshot().formation == tt::PartyFormation{ 42, 1, 0, 0, 8, 2, 0, 0, 0 } &&
              seatActor(0) == 42 && seatActor(5) == 2,
          "Reserve exchange did not update roster and scene seats");
    Access::menuKey(world, tt::InputAction::East);
    Access::menuKey(world, tt::InputAction::East);
    check(world.fieldInteraction().menuState().row == 8,
          "Reserve menu did not expose the additional third-column slot");
    check(world.render().size() == 320 * 224, "Third-column reserve slot could not render");
    Access::menuKey(world,tt::InputAction::Cancel);Access::menuKey(world,tt::InputAction::Cancel);
    check(!world.fieldInteraction().active()&&world.canSave(),"Party menu did not close to a stable field");
}
}

int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, source ensemble fixture and isolated output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);auto fixture=tt::readJson(tt::fs::u8path(argv[2]));
    auto& program=fixture["resources"]["original_events.json"];
    auto& campaign=program["campaign"];
    campaign["state"]["fixture.ensemble_enabled"]=0;
    campaign["triggers"].at(0)["when"]={{"state",{{"name","fixture.ensemble_enabled"},{"at_least",1}}}};
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    tt::Content content(root);unsigned samples=0;
    for(bool chooseNo:{false,true}){
        auto session=EnsembleFixture::session(content);auto& world=*session;
        const auto permanent=world.party().encode(),base=world.sceneActors().encode(),fixed=stationary(world.sceneActors());
        EnsembleFixture::action(world,{{"op","set_variable"},{"key","fixture.ensemble_enabled"},{"value",1}});
        bool grid=false,pixel=false,parallel=false,choice=false;world.step(tt::InputActions{});
        for(unsigned frame=0;frame<6000&&!world.canSave();++frame){
            if(world.message().choice){world.step(tt::InputActions{});world.step(chooseNo?tt::InputAction::South:tt::InputAction::North);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);choice=true;}
            else world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
            if(world.sceneActors().contains("演出任务/actors/姜维")){
                check(stationary(world.sceneActors())==fixed,"Unaddressed party/NPC/guest changed during named movement");
                check(world.party().encode()==permanent,"Ensemble changed permanent party");
                check(!world.canSave(),"Temporary cast was allowed into stable checkpoint");
                if(EnsembleFixture::moving(world)){
                    const auto& a=world.sceneActors().actor("演出任务/actors/姜维").position;const auto& b=world.sceneActors().actor("演出任务/actors/客将").position;
                    if(a.x!=96&&b.x!=128)parallel=true;
                }
                if(world.observe().at("last_operation")=="wait"&&!EnsembleFixture::moving(world)){
                    const auto& at=world.sceneActors().actor("演出任务/actors/客将").position;
                    if(at.x==160){endpoint(world,"姜维",0,0);endpoint(world,"客将",160,160);endpoint(world,"向导",192,160);grid=true;}
                    if(at.x==0){endpoint(world,"姜维",17,13);endpoint(world,"客将",0,160);endpoint(world,"向导",224,160);pixel=true;}
                }
                ++samples;
            }
        }
        check(world.canSave()&&grid&&pixel&&parallel&&choice,"Ensemble sequence/choice did not complete");
        check(world.sceneActors().encode()==base&&world.party().encode()==permanent,
              "Cast release/end did not restore original scene and permanent party: "
              +tt::Json::diff(base,world.sceneActors().encode()).dump()+" / "
              +tt::Json::diff(permanent,world.party().encode()).dump());
        const auto progress=world.storyProgress().encode().at("state");check(progress.at("演出任务/完成")==1&&progress.at("演出任务/选择")==unsigned(chooseNo?2:1),"Choice followed wrong named branch");
        const auto save=world.checkpoint();auto loaded=tt::WorldSession::fromCheckpoint(content,save);check(loaded->sceneActors().encode()==base,"Cleaned ensemble checkpoint retained actors");
    }
    auto session=EnsembleFixture::session(content);auto& world=*session;const auto base=world.sceneActors().encode(),party=world.party().encode();
    auto actions=program.at("nodes").at("演出任务/并行演出/出场").at("operations");
    const std::string transactionRole="fixture.transaction.actor";
    actions.at(0)["role"]=transactionRole;
    menuPartyCases(content);
    formationBackupCases(content,actions);
    formationContextCases(content,actions,output);
    {
        auto retrySession=EnsembleFixture::session(content);auto& retry=*retrySession;
        const auto displacedId=actions.at(0).at("reference").at("id");
        bool immediate=false;
        check(retry.executeSceneAction({{"op","stage_roles"},{"actors",Json::array({{{"actor","fixture.displaced"},
            {"reference",{{"kind","character"},{"id",displacedId}}},{"position",{96,128,0}},
            {"facing",255},{"conversation",""}}})}},immediate),"Could not stage prior ensemble role");
        auto actors=retry.sceneActors();
        const auto backup=placeSceneActors(actors,actions);
        EnsembleFixture::cast(retry,actions);
        EnsembleFixture::moveGuest(retry,100);
        actors=retry.sceneActors();
        std::set<std::string> names;
        for(const auto& action:actions)names.insert(action.at("actor").get<std::string>());
        for(bool geometry:{false,true}){
            auto invalid=backup;
            check(!invalid.actors.empty(),"Fixture cast displaced no actors");
            if(geometry)invalid.actors.front().position.x=1048577;
            else invalid.actors.front().reference.kind=SceneActorKind(99);
            const auto before=actors.encode();const auto generation=actors.generation();
            rejects([&]{restoreSceneCast(actors,invalid,names);});
            check(actors.encode()==before&&actors.generation()==generation,"Rejected cast restore changed edited guest or cast");
        }
        restoreSceneCast(actors,backup,names);
        EnsembleFixture::release(retry);
        check(retry.sceneActors().encode()==actors.encode()&&actors.actor("fixture.guest").position.x==100,
              "Cast restore did not preserve the edited guest");
    }
    EnsembleFixture::cast(world,actions);const auto staged=world.sceneActors().encode();
    auto duplicate=actions;duplicate.push_back(actions.at(0));
    rejects([&]{EnsembleFixture::cast(world,duplicate);});check(world.sceneActors().encode()==staged,"Failed replacement cast partially committed");
    auto unknown=program.at("nodes").at("演出任务/并行演出/格点走位");unknown["targets"][0]["actor"]="不存在";
    rejects([&]{EnsembleFixture::move(world,unknown);});check(world.sceneActors().encode()==staged&&!EnsembleFixture::moving(world),"Invalid movement partially changed scene");
    const auto borrowed=actions.at(0).at("actor").get<std::string>();
    const auto companion=actions.at(1).at("actor").get<std::string>();
    const auto guide=actions.at(2).at("actor").get<std::string>();
    const auto checkRoleOwnership=[&]{
        const auto pose=world.sceneActors().actor(borrowed).position.pose;
        const auto nextPose=pose==4?8:4;
        bool immediate=false;
        world.executeSceneAction({{"op","set_pose"},{"actor",transactionRole},{"pose",nextPose}},immediate);
        check(world.sceneActors().actor(borrowed).position.pose==nextPose,"Rejected scene action lost role ownership");
        world.executeSceneAction({{"op","set_pose"},{"actor",transactionRole},{"pose",pose}},immediate);
    };
    const auto rejectUnchanged=[&](auto action){
        EnsembleFixture::moveGuest(world,100);
        const auto before=EnsembleFixture::transaction(world);
        rejects(action);
        const auto after=EnsembleFixture::transaction(world);
        check(after==before,"Rejected ensemble operation changed the edited guest or scene: "+tt::Json::diff(before,after).dump());
        EnsembleFixture::moveGuest(world,96);
    };
    rejectUnchanged([&]{EnsembleFixture::cast(world,duplicate);});
    checkRoleOwnership();
    rejectUnchanged([&]{EnsembleFixture::move(world,unknown);});
    const tt::Json invalidTargets=tt::Json::array({{{"actor",borrowed}},{{"actor","unplaced"}}});
    rejectUnchanged([&]{EnsembleFixture::retire(world,{{"targets",invalidTargets}});});
    checkRoleOwnership();
    rejectUnchanged([&]{EnsembleFixture::edit(world,{{"targets",tt::Json::array({{{"actor",companion},{"pose",12}},{{"actor","unplaced"},{"pose",12}}})}});});
    rejectUnchanged([&]{EnsembleFixture::react(world,{{"effect","pulse"},{"targets",invalidTargets}});});
    rejectUnchanged([&]{EnsembleFixture::react(world,{{"effect",3},{"targets",tt::Json::array({{{"actor",companion}}})}});});
    const tt::Json alternate = { 2, 1, 42, 0, 8, 0, 0, 0, 0 };
    EnsembleFixture::rememberFormation(world);
    rejects([&]{EnsembleFixture::setFormation(world,alternate);});
    rejects([&]{EnsembleFixture::restoreFormation(world);});
    check(world.sceneActors().encode()==staged&&world.party().encode()==party,"Formation operation changed an active cast");
    const tt::Json edit={{"targets",tt::Json::array({{{"actor",companion},{"position",{0,65535}}},{{"actor",guide},{"pose",12}}})}};
    auto invalidEdit=edit;
    invalidEdit["targets"][1]["actor"]="unplaced";
    rejects([&]{EnsembleFixture::edit(world,invalidEdit);});
    check(world.sceneActors().encode()==staged,"Failed second state edit changed the first actor");
    const auto previousCompanion=world.sceneActors().actor(companion).position;
    EnsembleFixture::edit(world,edit);
    const auto edited=world.sceneActors().actor(companion).position;
    check(edited.x==0&&edited.y==65535&&edited.pose==previousCompanion.pose&&edited.direction==previousCompanion.direction,
          "Position-only actor edit changed pose or direction");
    check(world.sceneActors().actor(guide).position.pose==12&&world.sceneActors().actor(guide).position.direction==255,
          "Pose-only actor edit did not stop direction");
    const auto editedScene=world.sceneActors().encode();
    const auto camera=world.observe().at("camera");
    for(unsigned kind=0;kind<3;++kind){
        const tt::Json reaction={{"effect",std::array<const char*,3>{"pulse","cycle","drift"}[kind]},{"targets",tt::Json::array({{{"actor",companion}},{{"actor",guide}}})}};
        EnsembleFixture::react(world,reaction);
        auto invalidReaction=reaction;
        invalidReaction["targets"][1]["actor"]="unplaced";
        rejects([&]{EnsembleFixture::react(world,invalidReaction);});
        check(EnsembleFixture::reactionState(world).at("phase")==0&&!EnsembleFixture::ready(world),
              "Reaction did not wait for playback");
        world.step();
        const auto commands=EnsembleFixture::reactionCommands(world);
        check(commands.size()==2,"Rejected reaction changed the preceding target set");
        for(size_t i=0;i<commands.size();++i){
            const auto& position=world.sceneActors().actor(i?guide:companion).position;
            check(commands[i][0]==position.x-camera.at("x").get<int>()+(kind==2?16:0)&&
                  commands[i][1]==position.y-camera.at("y").get<int>()&&
                  commands[i][2]==std::array<int,3>{0,3,7}[kind],"Reaction frame used the wrong position or shape");
        }
        const auto duration=std::array<unsigned,3>{24,64,32}[kind];
        for(unsigned frame=1;frame<duration;++frame)world.step();
        check(!EnsembleFixture::ready(world),"Reaction resumed the event before its final frame");
        world.step();
        check(EnsembleFixture::ready(world)&&EnsembleFixture::reactionCommands(world).empty(),
              "Reaction did not resume the event after its final frame");
    }
    check(world.sceneActors().encode()==editedScene&&world.party().encode()==party,"Reaction changed actors or permanent party");
    rejects([&]{EnsembleFixture::retire(world,{{"targets",tt::Json::array({{{"actor",borrowed}},{{"actor","unplaced"}}})}});});
    check(world.sceneActors().encode()==editedScene,"Failed second retirement removed the first actor");
    EnsembleFixture::retire(world,{{"targets",tt::Json::array({{{"actor",borrowed}}})}});
    check(!world.sceneActors().contains(borrowed)&&
          world.sceneActors().actor(companion).position.y==65535&&world.sceneActors().actor(guide).position.pose==12,
          "Partial retirement changed remaining actors or restored the borrowed projection");
    EnsembleFixture::retire(world,{{"targets",tt::Json::array({{{"actor",companion}},{{"actor",guide}}})}});
    check(!world.sceneActors().contains(companion)&&!world.sceneActors().contains(guide)&&!world.canSave(),
          "Retiring all actors released the original cast snapshot");
    EnsembleFixture::release(world);check(world.sceneActors().encode()==base&&world.party().encode()==party,"Failed operation damaged saved layout");
    check(world.canSave(),"Released cast still blocked stable saving");
    const auto stable=world.checkpoint();
    check(stable.at("content")==tt::Json{{"bundle",tt::ResourceBundle(content.root).identity()}},"World saved duplicate resource identities");
    auto badIdentity = stable;
    badIdentity["content"]["bundle"] = 1;
    rejects([&] { tt::WorldSession::fromCheckpoint(content, badIdentity); });
    auto occupied=alternate;occupied[7]=42;
    rejects([&]{EnsembleFixture::setFormation(world,occupied);});
    check(world.checkpoint()==stable,"Duplicate formation changed roster or scene");
    EnsembleFixture::setFormation(world,alternate);
    check(tt::Json(world.party().snapshot().formation)==alternate&&world.sceneActors().contains("fixture.guest"),
          "Formation edit lost the roster or original guest");
    const auto changed=world.checkpoint();
    check(changed.at("party").at("records")==stable.at("party").at("records"),"Formation edit replaced character records");
    auto restored=tt::WorldSession::fromCheckpoint(content,changed);
    EnsembleFixture::restoreFormation(*restored);
    check(restored->party().encode()==party&&restored->sceneActors().encode()==base,
          "Formation backup taken during cast did not restore the original projection after load");
    EnsembleFixture::restoreFormation(world);
    EnsembleFixture::action(*restored, { { "op", "assemble_formation" },
                                         { "members", { 42, 3, 0, 0, 0, 0, 0, 0, 0 } },
                                         { "retain", tt::Json::array() } });
    const auto enlisted=restored->party().encode();
    check(restored->party().inParty(3) && enlisted.at("formation") == tt::Json::array({ 42, 3, 0, 0, 0, 0, 0, 0, 0 }) &&
              enlisted.at("records") == party.at("records") && enlisted.at("rear") == party.at("rear"),
          "Assembled team order did not enlist an existing protagonist without replacing records");
    rejects([&] {
        EnsembleFixture::action(*restored, { { "op", "assemble_formation" },
                                             { "members", { 42, 42, 0, 0, 0, 0, 0, 0, 0 } },
                                             { "retain", tt::Json::array() } });
    });
    check(restored->party().encode()==enlisted,"Rejected assembled team order changed the roster");
    check(!stable.at("field").contains("pending_battle"),"Checkpoint retained obsolete battle selection");
    world.startEvent({"演出任务/转场清理/出场",0});
    for(unsigned frame=0;frame<1000&&(!frame||!world.canSave());++frame)world.step(tt::InputActions{});
    check(world.canSave()&&!world.sceneActors().contains("演出任务/actors/姜维")&&world.party().encode()==party,"Scene transition retained transient cast or altered party");
    std::cout<<"PASS native ensemble: two characters and NPC, simultaneous grid/pixel paths incl zero, stationary guest/layout, yes/no choice, explicit/automatic release, scene cleanup, atomic target/backup failure, dynamic bystanders and clean v4 checkpoint; "<<samples<<" observed cast frames\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
