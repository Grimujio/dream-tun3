#include "tt/world/session.hpp"
#include "story_checkpoint_fixture.hpp"
#include "tt/characters/character_record.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
namespace {
using namespace tt;
void beginBowang(WorldSession& world){
    // Guan Yu and Zhang Fei start at level 5000. Zhang Fei and Kongming have
    // protagonist records but are not in the ordered party yet. Zhao Yun and
    // Wei Yan also keep records so the Bowang assembly can enlist them.
    auto party=world.party();
    party.recruit(2);
    for(const CharacterId id:{2u,3u})party.replaceRecord(id,party.characterAtLevel(id,5000));
    party.setFormation({1,2,0,0,0,0,0,0});world.commitParty(party.snapshot());
    world.startEvent(world.eventEntrance(4355,10));
}
void checkBackupEncounter(WorldSession& world){
    auto party=world.party();
    party.setFormation({2,0,3,1,0,0,0,0});
    world.commitParty(party.snapshot());
    world.rememberFormation();
    party.setFormation({1,4,2,6,0,0,0,0});
    party.setRear(2,true);
    world.commitParty(party.snapshot());
    // Enter the actual arrow-story wait immediately before its backup battle.
    world.startEvent({u8"主线/区域00事件026/步骤010",26});
    world.step(InputActions{});
    if(world.battling()||world.eventNode()!=u8"主线/区域00事件026/步骤011")
        throw std::runtime_error("Backup battle lost its one-frame lead-in");
    world.step(InputActions{});
    if(!world.battling())throw std::runtime_error("Backup encounter did not begin");
    const auto& setup=world.battle().state;
    if(setup.characterOrder()!=std::array<uint8_t,4>{2,3,1,0}||!setup.units[0].rear||setup.y[1]!=208)
        throw std::runtime_error("Backup encounter did not use saved seats and live rows");
    if(world.party().snapshot().formation!=party.snapshot().formation)
        throw std::runtime_error("Backup encounter replaced the formal formation");
}
void beginArrow(WorldSession& world){
    // The wound story removes its staged Liu Bei actor even when the formal
    // leader has already changed; exercise that independent state.
    auto party=world.party();party.setFormation({2,3,4,5,1,0,0,0});
    world.commitParty(party.snapshot());
    world.startEvent(world.eventEntrance(0,26));
}
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
void checkHulaoPartyHandoff(const Content& content) {
    auto session = tt::test::stableNewGameSession(content);
    auto& world = *session;
    // Enter Hulao Pass first so the map and gate.hulao are loaded via formal event steps.
    world.startEvent({ u8"主线/讨董·进入虎牢关/步骤002", 0 });
    for(unsigned i = 0; i < 600 && !world.freeToMove(); ++i) world.step(InputActions{});
    check(world.freeToMove(), "Failed to enter Hulao Pass for the party handoff check");

    // The staged leader takes over the formal party before the formal actors are hidden.
    world.startEvent({ u8"主线/讨董·进入虎牢关/步骤022", 0 });
    const std::array<std::string, 3> roles{ u8"领队", u8"同伴2", u8"同伴3" };
    const std::array<CharacterId, 3> characters{ 1, 2, 3 };
    const std::array<int, 3> waitingX{ 160, 128, 192 };
    const std::array<int, 3> enteredX{ 160, 128, 192 };
    bool allStaged = false, entered = false, reachedDialogue = false;
    for(unsigned i = 0; i < 4000; ++i) {
        world.step(i % 13 ? InputActions{} : InputAction::Confirm);
        const auto snapshot = world.actorsForPresentation().snapshot();
        std::array<const SceneActor*, 3> staged{};
        for(const auto& actor : snapshot.actors) {
            if(actor.source == SceneActorSource::Party)
                throw std::runtime_error("Formal party actor flashed during the Hulao handoff at " + world.eventNode());
            if(actor.source != SceneActorSource::Story || actor.reference.kind != SceneActorKind::Character) continue;
            const auto role = std::find(roles.begin(), roles.end(), actor.role);
            if(role == roles.end()) continue;
            const auto index = size_t(role - roles.begin());
            if(staged[index]) throw std::runtime_error("Duplicate Hulao staged role at " + world.eventNode());
            if(actor.reference.id != characters[index] || actor.visibility != SceneActorVisibility::Visible)
                throw std::runtime_error("Hulao staged actor has the wrong identity or visibility at " +
                                         world.eventNode());
            staged[index] = &actor;
        }
        allStaged = std::all_of(staged.begin(), staged.end(), [](const SceneActor* actor) { return actor != nullptr; });
        if(allStaged) {
            for(size_t first = 0; first < staged.size(); ++first)
                for(size_t second = first + 1; second < staged.size(); ++second)
                    check(staged[first]->position.x != staged[second]->position.x ||
                              staged[first]->position.y != staged[second]->position.y,
                          "Hulao staged actors overlap at " + world.eventNode());
            const bool moving = std::any_of(staged.begin(), staged.end(),
                                            [](const SceneActor* actor) { return actor->position.y != 352; });
            if(moving && !entered) {
                entered = true;
                check(std::all_of(staged.begin(), staged.end(),
                                  [](const SceneActor* actor) { return actor->position.y < 352; }),
                      "Hulao staged actors did not begin walking together at " + world.eventNode());
            }
            if(!entered) {
                for(size_t index = 0; index < staged.size(); ++index)
                    check(staged[index]->position.x == waitingX[index] && staged[index]->position.y == 352,
                          "Hulao staged actor left its off-screen waiting cell at " + world.eventNode());
            }
        }
        if(world.eventNode() == u8"主线/讨董·进入虎牢关/步骤023a") {
            check(allStaged && entered, "Hulao party handoff ended before the staged entrance completed");
            for(size_t index = 0; index < staged.size(); ++index)
                check(staged[index]->position.x == enteredX[index] && staged[index]->position.y == 256,
                      "Hulao staged actor did not reach its entrance cell");
            reachedDialogue = true;
            break;
        }
    }
    check(allStaged, "Hulao party handoff never staged all three heroes");
    check(reachedDialogue, "Did not reach post-cast Hulao Pass dialogue: " + world.eventNode());
}
void checkActor(const tt::WorldSession& world,const char* role,unsigned npc,int x,int y){
    const auto& scene=world.sceneActors();
    const auto name=scene.forRole(tt::SceneActorSource::Story,role);
    check(bool(name),std::string("Missing staged actor: ")+role);
    const auto& actor=scene.actor(*name);
    check(actor.reference.kind==tt::SceneActorKind::Npc&&actor.reference.id==npc&&!actor.followsParty,
          std::string("Staged actor is using a party role: ")+role);
    check(actor.position.x==x&&actor.position.y==y,std::string("Wrong staged actor position: ")+role);
}
void checkSingleCast(const tt::WorldSession& world,std::initializer_list<unsigned> characters){
    const auto presented=world.actorsForPresentation();
    for(const auto id:characters){
        unsigned count=0;
        for(const auto& actor:presented.snapshot().actors)
            if(actor.reference.kind==tt::SceneActorKind::Character&&actor.reference.id==id){
                check(actor.source==tt::SceneActorSource::Story,"Formal party competed with the story cast");
                ++count;
            }
        check(count==1,"Expected one staged actor for character "+std::to_string(id));
    }
}
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected compiled content");tt::Content content(tt::fs::u8path(argv[1]));auto session=tt::test::stableNewGameSession(content);auto& world=*session;
    beginBowang(world);unsigned count=0,frames=0;bool wasBattle=false;
    check(!world.party().inParty(3)&&!world.party().inParty(4),"Fixture did not reproduce the temporary leave state");
    const auto zhangFeiBefore=world.party().character(3),kongmingBefore=world.party().character(4);
    bool openingCast=false,victoryCast=false;
    for(;frames<30000;++frames){
        if(!openingCast&&world.talking()&&world.eventNode()==u8"主线/区域17事件010/步骤013"){
            // 0xAD638 stages Cao Ren and the guards, then 0xAD660 walks Liu Bei.
            checkActor(world,u8"博望坡曹仁",43,128,192);
            checkActor(world,u8"博望坡曹军士卒一",8,96,224);
            checkActor(world,u8"博望坡曹军士卒二",8,160,224);
            openingCast=true;
        }
        if(!victoryCast&&world.talking()&&world.eventNode()==u8"主线/区域17事件010/步骤078"){
            // 0xAD7F2 sets these positions. Both actors remain for message 148.
            checkActor(world,u8"博望坡曹仁",43,160,128);
            checkActor(world,u8"博望坡夏侯惇",27,192,128);
            checkSingleCast(world,{1,2,3,4});
            victoryCast=true;
        }
        if(world.battling()){
            const auto& battle=world.battle();
            if(!wasBattle){
                ++count;check(count<=2,"Bowang ran an unexpected extra battle");
                const std::array<uint8_t,4> expected=count==1?std::array<uint8_t,4>{1,2,0,0}:std::array<uint8_t,4>{1,2,3,4};
                check(battle.state.characterOrder()==expected,"Bowang participant identities differ from the story declaration");
                check(battle.state.kind==(count==1?27:28),"Wrong Bowang boss formation");
                if(count==2){
                    check(world.party().inParty(3)&&world.party().inParty(4),"Second Bowang battle did not enlist Zhang Fei and Kongming");
                    check(world.party().inParty(5) && world.party().inParty(9),
                          "Second Bowang battle did not keep Zhao Yun and Wei Yan in the assembled team");
                    check(world.party().snapshot().formation == tt::PartyFormation{ 1, 2, 3, 4, 5, 9, 0, 0, 0 },
                          "Second Bowang battle did not consume the assembled team order");
                }
                world.render();std::cout<<"boss="<<count<<" participants="<<(count==1?2:4)<<'\n';
            }
            for(auto actor:battle.readyAllies())if(const auto target=battle.preferredTarget(actor,{}))
                world.battleCommand({actor,tt::BattleAttack{*target}});
        }
        wasBattle=world.battling();world.step(frames%17?tt::InputActions{}:tt::InputAction::Confirm);
        if(count==2&&!world.battling()&&world.freeToMove())break;
    }
    check(openingCast&&victoryCast,"Did not reach both Cao Ren dialogue checkpoints");
    check(!world.sceneActors().forRole(tt::SceneActorSource::Story,u8"博望坡曹仁")
          &&!world.sceneActors().forRole(tt::SceneActorSource::Story,u8"博望坡夏侯惇"),
          "Bowang enemies remained in the field after the cutscene");
    check(count==2&&world.freeToMove(),"Bowang two-boss sequence did not complete: count="+std::to_string(count)+" node="+world.eventNode()+" op="+world.observe().at("last_operation").get<std::string>()+" event="+world.observe().at("event").dump()+" motion="+world.observe().at("motion").dump());
    check(world.party().activeMembers()==std::vector<tt::CharacterId>({1,2,3,4}),
          "Zhang Fei and Kongming did not return to the active formation");
    check(world.party().inParty(5),"Bowang reunion lost Zhao Yun");
    check(world.party().inParty(9), "Bowang reunion lost Wei Yan");
    check(world.party().reserveMembers() == std::vector<tt::CharacterId>({ 5, 9 }),
          "Zhao Yun and Wei Yan did not enlist as reserves after the battle");
    check(world.party().character(3).xp>zhangFeiBefore.xp&&world.party().character(4).xp>kongmingBefore.xp,
          "Battle-time enlistment did not commit experience to Zhang Fei and Kongming");
    const auto liubeiBefore=world.party().character(1);
    beginArrow(world);unsigned arrowFrames=0;bool arrowWasBattle=false,arrowCast=false;
    for(;arrowFrames<30000&&!world.freeToMove();++arrowFrames){
        if(!arrowCast&&world.talking()&&world.eventNode()==u8"主线/区域00事件026/步骤009"){
            checkSingleCast(world,{1,2,3,4,5});
            arrowCast=true;
        }
        if(world.battling()){
            if(!arrowWasBattle){
                check(world.battle().state.kind==51,"Arrow story used the wrong battle");
                check(world.battle().state.characterOrder()==std::array<uint8_t,4>{2,3,4,5},
                      "Arrow story battle did not follow the non-Liu formal team order");
                const auto& view=world.battle().view;
                check(view.frameLibrary(0)=="guanyu"&&view.frameLibrary(1)=="zhangfei"
                      &&view.frameLibrary(2)=="kongming"&&view.frameLibrary(3)=="zhaoyun",
                      "Hanzhong battle presentation does not match its four participants");
            }
            for(auto actor:world.battle().readyAllies())if(const auto target=world.battle().preferredTarget(actor,{}))
                world.battleCommand({actor,tt::BattleAttack{*target}});
        }
        arrowWasBattle=world.battling();world.step(arrowFrames%17?tt::InputActions{}:tt::InputAction::Confirm);
    }
    check(world.freeToMove(),"Arrow story failed at "+world.eventNode()+
          " op="+world.observe().at("last_operation").dump());
    check(arrowCast,"Did not reach the Hanzhong pre-battle cast");
    check(!world.party().inParty(1)&&tt::Json(world.party().character(1))==tt::Json(liubeiBefore),
          "Liu Bei did not leave the ordered party while retaining his permanent record");
    check(world.party().snapshot().formation == tt::PartyFormation{ 4, 2, 3, 5, 6, 7, 9, 0, 0 },
          "Post-illness team order still contains Liu Bei or loses the treatment party");
    checkBackupEncounter(world);
    checkHulaoPartyHandoff(content);
    std::cout<<"PASS Bowang team-order battles, real commands, post-battle reunion and arrow transition; "<<frames+arrowFrames<<" frames; constructed entry, no natural-route claim\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
