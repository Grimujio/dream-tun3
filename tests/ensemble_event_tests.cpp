#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>
#include <functional>

namespace tt {
struct WorldScenarioTestAccess {
    static void prepare(WorldSession& w){
        // Constructed component baseline; the source fixture opening only ends.
        w.newGame();w.eventRunning=false;w.eventReady=true;w.fadeMode=0;w.livePalette=w.targetPalette;
        for(unsigned id:{2u,8u,42u})w.roster.recruit(id);
        auto party=w.roster.snapshot();party.formation={1,2,0,0,8,0,0,0};w.commitPartyChange(std::move(party));
        w.instances.place({"fixture.guest",SceneActorReference::npc(27),{96,160,0,255,{}}});
        for(unsigned n=0;n<20;++n)w.instances.place({"fixture.bystander."+std::to_string(n),SceneActorReference::npc(2),{64+int(n)*16,192,0,255,{}}});
        w.characterPaletteShift=0;
    }
    static Json progress(const WorldSession& w){return w.campaign.encode().at("state");}
    static std::string operation(const WorldSession& w){return w.lastOperation;}
    static bool moving(const WorldSession& w){return w.motion.busy()||w.pendingMotion.has_value();}
    static void jump(WorldSession& w,const std::string& node){w.node=node;w.eventRunning=w.eventReady=true;}
    static void cast(WorldSession& w,const Json& actions){w.stageNativeCast(actions);}
    static void release(WorldSession& w){w.restoreNativeCast();}
    static void move(WorldSession& w,const Json& instruction){w.beginNamedMovement(instruction);}
    static void edit(WorldSession& w,const Json& instruction){w.applyNamedActorState(instruction);}
    static void retire(WorldSession& w,const Json& instruction){w.releaseNamedActors(instruction);}
    static void react(WorldSession& w,const Json& instruction){w.beginNamedReaction(instruction);}
    static void reactionFrame(WorldSession& w){w.updateReactions();}
    static auto reactionCommands(const WorldSession& w){return w.reaction.commands();}
    static auto reactionState(const WorldSession& w){return w.reaction.snapshot();}
    static bool ready(const WorldSession& w){return w.eventReady;}
    static void setFormation(WorldSession& w,const Json& members){w.setEventFormation(members);}
    static void openMenu(WorldSession& w){w.openFieldMenu();}
    static void menuKey(WorldSession& w,tt::InputAction key){w.stepFieldInteraction({tt::InputActions{},key});}
    static const MenuState& menuState(const WorldSession& w){return w.interactions.menuState();}
    static std::string partyRole(const WorldSession& w,size_t seat){return w.formationRole(seat);}
    static void rememberFormation(WorldSession& w){w.rememberEventFormation();}
    static void restoreFormation(WorldSession& w){w.restoreEventFormation();}
    static Json formationBackup(const WorldSession& w){return w.rememberedFormation;}
    static void advanceRecords(WorldSession& w){
        w.roster.recruit(3);
        auto record=w.roster.character(1);++record.level;record.hp=1;record.mp=0;record.xp+=7;
        record.equipment[0]=record.equipment[0]==1?2:1;w.roster.replaceRecord(1,record);w.roster.setRear(1,true);
    }
    static void action(WorldSession& w,const Json& instruction){std::string next;if(!w.executeEventAction(instruction,instruction.value("value",0u),next))throw std::runtime_error("Unknown fixture action");}
    static void sceneAction(WorldSession& w,const Json& instruction){bool immediate=false;if(!w.executeSceneAction(instruction,immediate))throw std::runtime_error("Unknown fixture scene action");}
    static void walking(WorldSession& w){const auto& at=w.leader().position;w.beginScriptedWalk({{"op","walk_leader"},{"x",at.x/32+1},{"y",at.y/32},{"speed",2}});}
    static bool ordinaryWalk(WorldSession& w){for(const auto key:{tt::InputAction::East,tt::InputAction::West,tt::InputAction::South,tt::InputAction::North}){w.playerInput(key,TravelMode::Normal);if(w.motion.busy())return true;}return false;}
    static bool activeMovement(const WorldSession& w){return moving(w)||w.scriptWalking||w.camera.busy()||w.reaction.active();}
    static void motionFrame(WorldSession& w){++w.frame;w.updateCamera();w.updateMotion();}
    static auto battleFormation(const WorldSession& w){return w.pendingBattleFormation.value();}
    static ScenePosition moveGuest(WorldSession& w){const auto actor=w.instances.actor("fixture.guest");auto at=actor.position;at.x+=4;w.instances.setPosition(actor.name,at);return actor.position;}
    static void restoreGuest(WorldSession& w,ScenePosition old){w.instances.setPosition("fixture.guest",old);}
    static auto castBackup(const WorldSession& w){return w.nativeCastBase;}
    static void faultCastBackup(WorldSession& w,bool geometry){
        auto& actors=w.nativeCastBase->actors;
        if(actors.empty())actors.push_back({"invalid.backup",SceneActorReference::npc(27),{},SceneActorLifetime::Layout,SceneActorSource::Story});
        if(geometry)actors.front().position.x=1048577;else actors.front().reference.kind=SceneActorKind(99);
    }
    static void repairCastBackup(WorldSession& w,const std::optional<SceneCastBackup>& backup){w.nativeCastBase=backup;}
    static Json transaction(const WorldSession& w){
        Json backup=nullptr;
        if(w.nativeCastBase){backup={{"order",w.nativeCastBase->drawOrder},{"actors",Json::array()}};for(const auto& a:w.nativeCastBase->actors)backup["actors"].push_back({a.name,unsigned(a.reference.kind),a.reference.id,a.position.x,a.position.y,a.position.pose,a.position.direction,a.position.conversation});}
        return {{"world",w.observe()},{"party",w.roster.encode()},{"scene",w.instances.encode()},{"generation",w.instances.generation()},
            {"cast",backup},{"names",w.nativeCastNames},{"formation",formationBackup(w)},{"audio",w.audioRequests},{"reaction",w.reaction.snapshot()}};
    }
};
}
namespace {
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
template<class Operation>void rejects(Operation action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid ensemble operation was accepted");}
void write(const tt::fs::path& path,const tt::Json& doc){std::ofstream out(path);out<<doc.dump(2)<<'\n';if(!out)throw std::runtime_error("Cannot write isolated ensemble content");}
tt::Json stationary(const tt::SceneActors& actors){
    auto result=actors.encode();auto& rows=result["actors"];
    rows.erase(std::remove_if(rows.begin(),rows.end(),[](const tt::Json& row){return (row.at("reference").at("kind")=="character"&&row.at("reference").at("id")==8)||row.at("name").get<std::string>().find("演出任务/actors/")==0;}),rows.end());
    return result;
}
void endpoint(const tt::WorldSession& w,const std::string& name,unsigned x,unsigned y){const auto& at=w.sceneActors().actor("演出任务/actors/"+name).position;check(at.x==x&&at.y==y,"Wrong named endpoint: "+name);}
void formationBackupCases(const tt::Content& content,const tt::Json& actions){
    using Access=tt::WorldScenarioTestAccess;
    const tt::Json alternate={2,1,42,0,8,0,0,0},third={8,2,0,0,1,0,42,0};
    tt::WorldSession world(content);Access::prepare(world);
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
    using Access=tt::WorldScenarioTestAccess;const tt::Json alternate={2,1,42,0,8,0,0,0};tt::Json results=tt::Json::array();
    for(const std::string context:{"cast","grid","pixel","leader-walk","ordinary-walk","camera","reaction","prepared-scene","battle"}){
        tt::WorldSession w(content);Access::prepare(w);Access::rememberFormation(w);
        if(context=="cast")Access::cast(w,actions);
        else if(context=="grid"||context=="pixel"){
            const bool pixel=context=="pixel";
            Access::move(w,{{"space",context},{"speed",2},{"targets",tt::Json::array({{{"actor","fixture.guest"},{"lifetime","layout"},{"reference",{{"kind","npc"},{"id",27}}},{"position",{pixel?104:4,pixel?163:5,0}}}})}});
        }else if(context=="leader-walk")Access::walking(w);
        else if(context=="ordinary-walk")check(Access::ordinaryWalk(w),"No ordinary collision-valid fixture step");
        else if(context=="camera"){Access::action(w,{{"op","pan_camera"},{"x",1},{"y",1},{"speed",2},{"asynchronous",true},{"policy","start"}});check(!w.canSave(),"Queued camera pan allowed a save");}
        else if(context=="reaction"){Access::react(w,{{"effect","pulse"},{"targets",tt::Json::array({{{"actor","fixture.guest"},{"lifetime","layout"},{"reference",{{"kind","npc"},{"id",27}}}}})}});check(!w.canSave(),"Queued reaction allowed a save");}
        else if(context=="prepared-scene")Access::action(w,{{"op","prepare_scene"},{"map",512},{"visual",512}});
        else{Access::action(w,{{"op","prepare_scene"},{"map",512},{"visual",512}});Access::action(w,{{"op","commit_scene"}});Access::setFormation(w,{1,2,8,42,0,0,0,0});Access::action(w,{{"op","battle"},{"value",0}});check(w.battling(),"Context battle did not start");}
        const auto before=Access::transaction(w);const auto pixels=w.render();
        for(bool restore:{false,true}){rejects([&]{if(restore)Access::restoreFormation(w);else Access::setFormation(w,alternate);});check(Access::transaction(w)==before&&w.render()==pixels,"Formation refusal changed state or pixels in "+context);}
        unsigned frames=0;
        if(context=="cast")Access::release(w);
        else if(context=="prepared-scene")Access::action(w,{{"op","commit_scene"}});
        else if(context=="battle")for(;frames<30000&&w.battling()&&w.failure().empty();++frames){unsigned target=4;while(target<8&&(!w.battle().state.units[target].active||!w.battle().state.units[target].hp||(w.battle().state.units[target].outOfFight())))++target;if(target<8)for(auto actor:w.battle().readyAllies())w.battleCommand({actor,tt::BattleAttack{target}});w.step(frames%17==0?tt::InputAction::Confirm:tt::InputActions{});}
        else if(context=="reaction")for(;frames<2000&&Access::activeMovement(w);++frames)Access::reactionFrame(w);
        else for(;frames<2000&&Access::activeMovement(w);++frames)Access::motionFrame(w);
        check(!w.battling()&&!w.finished()&&!Access::activeMovement(w)&&w.failure().empty(),"Context did not finish: "+context+" "+w.failure());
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
    using Access=tt::WorldScenarioTestAccess;
    tt::WorldSession world(content);Access::prepare(world);
    Access::setFormation(world,{1,2,0,0,8,42,0,0});
    const auto rejected=world.party().encode(),sceneBefore=world.sceneActors().encode();
    auto seatActor=[&](size_t seat){
        const auto name=world.sceneActors().forRole(tt::SceneActorSource::Party,Access::partyRole(world,seat));
        return name?world.sceneActors().actor(*name).reference.id:0;
    };
    Access::openMenu(world);
    for(unsigned key=0;key<6;++key)Access::menuKey(world,tt::InputAction::South);
    Access::menuKey(world,tt::InputAction::Confirm);
    check(Access::menuState(world).page==tt::MenuPage::Formation,"Party menu did not open the formation page");
    Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().encode()==rejected&&world.sceneActors().encode()==sceneBefore,"Empty formation slot was accepted");
    Access::menuKey(world,tt::InputAction::North);Access::menuKey(world,tt::InputAction::North);
    Access::menuKey(world,tt::InputAction::Confirm);Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().snapshot().formation==std::array<tt::CharacterId,8>{2,1,0,0,8,42,0,0}
          &&seatActor(0)==2&&seatActor(1)==1,"Formal party exchange did not update roster and scene seats");
    Access::menuKey(world,tt::InputAction::Confirm);
    Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().isRear(2)&&!world.party().isRear(1),"Formation confirmation did not toggle rear rank");
    Access::menuKey(world,tt::InputAction::Cancel);Access::menuKey(world,tt::InputAction::North);Access::menuKey(world,tt::InputAction::Confirm);
    check(Access::menuState(world).page==tt::MenuPage::Reserve,"Party menu did not open the reserve page");
    Access::menuKey(world,tt::InputAction::Confirm);Access::menuKey(world,tt::InputAction::South);Access::menuKey(world,tt::InputAction::Confirm);
    check(world.party().snapshot().formation==std::array<tt::CharacterId,8>{42,1,0,0,8,2,0,0}
          &&seatActor(0)==42&&seatActor(5)==2,"Reserve exchange did not update roster and scene seats");
    Access::menuKey(world,tt::InputAction::Cancel);Access::menuKey(world,tt::InputAction::Cancel);
    check(!world.fieldInteraction().active()&&world.canSave(),"Party menu did not close to a stable field");
}
}

int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, source ensemble fixture and isolated output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);const auto fixture=tt::readJson(tt::fs::u8path(argv[2]));
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);const auto& program=fixture.at("resources").at("original_events.json");
    tt::Content content(root);unsigned samples=0;
    for(bool chooseNo:{false,true}){
        tt::WorldSession world(content);tt::WorldScenarioTestAccess::prepare(world);
        const auto permanent=world.party().encode(),base=world.sceneActors().encode(),fixed=stationary(world.sceneActors());
        bool grid=false,pixel=false,parallel=false,choice=false;world.step(tt::InputActions{});
        for(unsigned frame=0;frame<6000&&!world.canSave()&&world.failure().empty();++frame){
            if(world.message().choice){world.step(tt::InputActions{});world.step(chooseNo?tt::InputAction::South:tt::InputAction::North);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);choice=true;}
            else world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
            check(world.failure().empty(),world.failure());
            if(world.sceneActors().contains("演出任务/actors/姜维")){
                check(stationary(world.sceneActors())==fixed,"Unaddressed party/NPC/guest changed during named movement");
                check(world.party().encode()==permanent,"Ensemble changed permanent party");
                check(!world.canSave(),"Temporary cast was allowed into stable checkpoint");
                if(tt::WorldScenarioTestAccess::moving(world)){
                    const auto& a=world.sceneActors().actor("演出任务/actors/姜维").position;const auto& b=world.sceneActors().actor("演出任务/actors/客将").position;
                    if(a.x!=96&&b.x!=128)parallel=true;
                }
                if(tt::WorldScenarioTestAccess::operation(world)=="wait"&&!tt::WorldScenarioTestAccess::moving(world)){
                    const auto& at=world.sceneActors().actor("演出任务/actors/客将").position;
                    if(at.x==160){endpoint(world,"姜维",0,0);endpoint(world,"客将",160,160);endpoint(world,"向导",192,160);grid=true;}
                    if(at.x==0){endpoint(world,"姜维",17,13);endpoint(world,"客将",0,160);endpoint(world,"向导",224,160);pixel=true;}
                }
                ++samples;
            }
        }
        check(world.canSave()&&world.failure().empty()&&grid&&pixel&&parallel&&choice,"Ensemble sequence/choice did not complete");
        check(world.sceneActors().encode()==base&&world.party().encode()==permanent,
              "Cast release/end did not restore original scene and permanent party: "
              +tt::Json::diff(base,world.sceneActors().encode()).dump()+" / "
              +tt::Json::diff(permanent,world.party().encode()).dump());
        const auto progress=tt::WorldScenarioTestAccess::progress(world);check(progress.at("演出任务/完成")==1&&progress.at("演出任务/选择")==unsigned(chooseNo?2:1),"Choice followed wrong named branch");
        const auto save=world.checkpoint();auto loaded=tt::WorldSession::fromCheckpoint(content,save);check(loaded->sceneActors().encode()==base,"Cleaned ensemble checkpoint retained actors");
    }
    tt::WorldSession world(content);tt::WorldScenarioTestAccess::prepare(world);const auto base=world.sceneActors().encode(),party=world.party().encode();
    const auto actions=program.at("nodes").at("演出任务/并行演出/出场").at("operations");
    menuPartyCases(content);
    formationBackupCases(content,actions);
    formationContextCases(content,actions,output);
    for(bool geometry:{false,true}){
        tt::WorldSession retry(content);tt::WorldScenarioTestAccess::prepare(retry);
        const auto original=retry.sceneActors().encode();
        tt::WorldScenarioTestAccess::cast(retry,actions);
        const auto backup=tt::WorldScenarioTestAccess::castBackup(retry);
        const auto old=tt::WorldScenarioTestAccess::moveGuest(retry);
        tt::WorldScenarioTestAccess::faultCastBackup(retry,geometry);
        const auto before=tt::WorldScenarioTestAccess::transaction(retry);
        rejects([&]{tt::WorldScenarioTestAccess::release(retry);});
        const auto after=tt::WorldScenarioTestAccess::transaction(retry);
        check(after==before,"Rejected cast restoration changed the edited guest or cast: "+tt::Json::diff(before,after).dump());
        tt::WorldScenarioTestAccess::restoreGuest(retry,old);
        tt::WorldScenarioTestAccess::repairCastBackup(retry,backup);
        tt::WorldScenarioTestAccess::release(retry);
        check(retry.sceneActors().encode()==original,"Corrected cast restoration could not retry");
    }
    tt::WorldScenarioTestAccess::cast(world,actions);const auto staged=world.sceneActors().encode();
    auto duplicate=actions;duplicate.push_back(actions.at(0));
    rejects([&]{tt::WorldScenarioTestAccess::cast(world,duplicate);});check(world.sceneActors().encode()==staged,"Failed replacement cast partially committed");
    auto unknown=program.at("nodes").at("演出任务/并行演出/格点走位");unknown["targets"][0]["actor"]="不存在";
    rejects([&]{tt::WorldScenarioTestAccess::move(world,unknown);});check(world.sceneActors().encode()==staged&&!tt::WorldScenarioTestAccess::moving(world),"Invalid movement partially changed scene");
    const auto borrowed=actions.at(0).at("actor").get<std::string>();
    const auto companion=actions.at(1).at("actor").get<std::string>();
    const auto guide=actions.at(2).at("actor").get<std::string>();
    const auto rejectUnchanged=[&](auto action){
        const auto old=tt::WorldScenarioTestAccess::moveGuest(world);
        const auto before=tt::WorldScenarioTestAccess::transaction(world);
        rejects(action);
        const auto after=tt::WorldScenarioTestAccess::transaction(world);
        check(after==before,"Rejected ensemble operation changed the edited guest or scene: "+tt::Json::diff(before,after).dump());
        tt::WorldScenarioTestAccess::restoreGuest(world,old);
    };
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::cast(world,duplicate);});
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::move(world,unknown);});
    const tt::Json invalidTargets=tt::Json::array({{{"actor",borrowed}},{{"actor","unplaced"}}});
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::retire(world,{{"targets",invalidTargets}});});
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::edit(world,{{"targets",tt::Json::array({{{"actor",companion},{"pose",12}},{{"actor","unplaced"},{"pose",12}}})}});});
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::react(world,{{"effect","pulse"},{"targets",invalidTargets}});});
    rejectUnchanged([&]{tt::WorldScenarioTestAccess::react(world,{{"effect",3},{"targets",tt::Json::array({{{"actor",companion}}})}});});
    const tt::Json alternate={2,1,42,0,8,0,0,0};
    tt::WorldScenarioTestAccess::rememberFormation(world);
    rejects([&]{tt::WorldScenarioTestAccess::setFormation(world,alternate);});
    rejects([&]{tt::WorldScenarioTestAccess::restoreFormation(world);});
    check(world.sceneActors().encode()==staged&&world.party().encode()==party,"Formation operation changed an active cast");
    const tt::Json edit={{"targets",tt::Json::array({{{"actor",companion},{"position",{0,65535}}},{{"actor",guide},{"pose",12}}})}};
    auto invalidEdit=edit;
    invalidEdit["targets"][1]["actor"]="unplaced";
    rejects([&]{tt::WorldScenarioTestAccess::edit(world,invalidEdit);});
    check(world.sceneActors().encode()==staged,"Failed second state edit changed the first actor");
    const auto previousCompanion=world.sceneActors().actor(companion).position;
    tt::WorldScenarioTestAccess::edit(world,edit);
    const auto edited=world.sceneActors().actor(companion).position;
    check(edited.x==0&&edited.y==65535&&edited.pose==previousCompanion.pose&&edited.direction==previousCompanion.direction,
          "Position-only actor edit changed pose or direction");
    check(world.sceneActors().actor(guide).position.pose==12&&world.sceneActors().actor(guide).position.direction==255,
          "Pose-only actor edit did not stop direction");
    const auto editedScene=world.sceneActors().encode();
    const auto camera=world.observe().at("camera");
    for(unsigned kind=0;kind<3;++kind){
        const tt::Json reaction={{"effect",std::array<const char*,3>{"pulse","cycle","drift"}[kind]},{"targets",tt::Json::array({{{"actor",companion}},{{"actor",guide}}})}};
        tt::WorldScenarioTestAccess::react(world,reaction);
        auto invalidReaction=reaction;
        invalidReaction["targets"][1]["actor"]="unplaced";
        rejects([&]{tt::WorldScenarioTestAccess::react(world,invalidReaction);});
        check(tt::WorldScenarioTestAccess::reactionState(world).at("phase")==0&&!tt::WorldScenarioTestAccess::ready(world),
              "Reaction did not wait for playback");
        tt::WorldScenarioTestAccess::reactionFrame(world);
        const auto commands=tt::WorldScenarioTestAccess::reactionCommands(world);
        check(commands.size()==2,"Rejected reaction changed the preceding target set");
        for(size_t i=0;i<commands.size();++i){
            const auto& position=world.sceneActors().actor(i?guide:companion).position;
            check(commands[i][0]==position.x-camera.at("x").get<int>()+(kind==2?16:0)&&
                  commands[i][1]==position.y-camera.at("y").get<int>()&&
                  commands[i][2]==std::array<int,3>{0,3,7}[kind],"Reaction frame used the wrong position or shape");
        }
        const auto duration=std::array<unsigned,3>{24,64,32}[kind];
        for(unsigned frame=1;frame<duration;++frame)tt::WorldScenarioTestAccess::reactionFrame(world);
        check(!tt::WorldScenarioTestAccess::ready(world),"Reaction resumed the event before its final frame");
        tt::WorldScenarioTestAccess::reactionFrame(world);
        check(tt::WorldScenarioTestAccess::ready(world)&&tt::WorldScenarioTestAccess::reactionCommands(world).empty(),
              "Reaction did not resume the event after its final frame");
    }
    check(world.sceneActors().encode()==editedScene&&world.party().encode()==party,"Reaction changed actors or permanent party");
    rejects([&]{tt::WorldScenarioTestAccess::retire(world,{{"targets",tt::Json::array({{{"actor",borrowed}},{{"actor","unplaced"}}})}});});
    check(world.sceneActors().encode()==editedScene,"Failed second retirement removed the first actor");
    tt::WorldScenarioTestAccess::retire(world,{{"targets",tt::Json::array({{{"actor",borrowed}}})}});
    check(!world.sceneActors().contains(borrowed)&&
          world.sceneActors().actor(companion).position.y==65535&&world.sceneActors().actor(guide).position.pose==12,
          "Partial retirement changed remaining actors or restored the borrowed projection");
    tt::WorldScenarioTestAccess::retire(world,{{"targets",tt::Json::array({{{"actor",companion}},{{"actor",guide}}})}});
    check(!world.sceneActors().contains(companion)&&!world.sceneActors().contains(guide)&&!world.canSave(),
          "Retiring all actors released the original cast snapshot");
    tt::WorldScenarioTestAccess::release(world);check(world.sceneActors().encode()==base&&world.party().encode()==party,"Failed operation damaged saved layout");
    check(world.canSave(),"Released cast still blocked stable saving");
    const auto stable=world.checkpoint();
    check(stable.at("content")==tt::Json{{"bundle",tt::ResourceBundle(content.root).identity()}},"World saved duplicate resource identities");
    auto oldIdentity=stable;oldIdentity["content"]["events_sha256"]=std::string(64,'0');
    rejects([&]{tt::WorldSession::fromCheckpoint(content,oldIdentity);});
    auto occupied=alternate;occupied[7]=42;
    rejects([&]{tt::WorldScenarioTestAccess::setFormation(world,occupied);});
    check(world.checkpoint()==stable,"Duplicate formation changed roster or scene");
    tt::WorldScenarioTestAccess::setFormation(world,alternate);
    check(tt::Json(world.party().snapshot().formation)==alternate&&world.sceneActors().contains("fixture.guest"),
          "Formation edit lost the roster or original guest");
    const auto changed=world.checkpoint();
    check(changed.at("party").at("records")==stable.at("party").at("records"),"Formation edit replaced character records");
    auto restored=tt::WorldSession::fromCheckpoint(content,changed);
    tt::WorldScenarioTestAccess::restoreFormation(*restored);
    check(restored->party().encode()==party&&restored->sceneActors().encode()==base,
          "Formation backup taken during cast did not restore the original projection after load");
    tt::WorldScenarioTestAccess::restoreFormation(world);
    tt::WorldScenarioTestAccess::action(*restored,{{"op","assemble_formation"},{"members",{42,3,0,0,0,0,0,0}},{"retain",tt::Json::array()}});
    const auto enlisted=restored->party().encode();
    check(restored->party().inParty(3)&&enlisted.at("formation")==tt::Json::array({42,3,0,0,0,0,0,0})&&
          enlisted.at("records")==party.at("records")&&enlisted.at("rear")==party.at("rear"),
          "Assembled team order did not enlist an existing protagonist without replacing records");
    rejects([&]{tt::WorldScenarioTestAccess::action(*restored,{{"op","assemble_formation"},{"members",{42,42,0,0,0,0,0,0}},{"retain",tt::Json::array()}});});
    check(restored->party().encode()==enlisted,"Rejected assembled team order changed the roster");
    tt::WorldScenarioTestAccess::sceneAction(*restored,{{"op","formation_from_party"}});
    const auto participants=tt::WorldScenarioTestAccess::battleFormation(*restored);
    check(tt::Json(participants)==tt::Json::array({42,3,0,0}),"Pending battle did not follow the formal team order");
    check(stable.at("field").at("pending_battle").is_null(),"Stable world retained an inactive battle participant list");
    const auto pendingSave=restored->checkpoint();
    check(pendingSave.at("field").at("pending_battle")==tt::Json(participants),"Pending battle saved a second activity flag");
    const auto pendingRestored=tt::WorldSession::fromCheckpoint(content,pendingSave);
    check(tt::WorldScenarioTestAccess::battleFormation(*pendingRestored)==participants&&pendingRestored->checkpoint()==pendingSave,"Pending participants did not round trip");
    auto oldPending=pendingSave;oldPending["field"]["pending_battle"]={{"set",true},{"participants",participants}};
    rejects([&]{tt::WorldSession::fromCheckpoint(content,oldPending);});
    tt::WorldScenarioTestAccess::jump(world,"演出任务/转场清理/出场");
    for(unsigned frame=0;frame<1000&&(!frame||!world.canSave())&&world.failure().empty();++frame)world.step(tt::InputActions{});
    check(world.canSave()&&world.failure().empty()&&!world.sceneActors().contains("演出任务/actors/姜维")&&world.party().encode()==party,"Scene transition retained transient cast or altered party");
    std::cout<<"PASS native ensemble: two characters and NPC, simultaneous grid/pixel paths incl zero, stationary guest/layout, yes/no choice, explicit/automatic release, scene cleanup, atomic target/backup failure, dynamic bystanders and clean v4 checkpoint; "<<samples<<" observed cast frames\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
