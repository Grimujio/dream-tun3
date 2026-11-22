#include "tt/world/session.hpp"
#include "tt/characters/character_record.hpp"
#include <iostream>
#include <stdexcept>
namespace tt {
struct WorldScenarioTestAccess {
    static SceneActors presentedActors(const WorldSession& world){return world.actorsForPresentation();}
    static void beginBowang(WorldSession& world){
        // Constructed story-entry fixture. Zhang Fei and Kongming still have
        // protagonist records but are not in the ordered party yet.
        auto party=world.roster;
        party.recruit(2);
        for(unsigned id=1;id<=2;++id)party.replaceRecord(id,world.rules.createCharacter(id,99));
        for(unsigned id=3;id<=4;++id)party.replaceRecord(id,world.rules.createCharacter(id,50));
        party.setFormation({1,2,0,0,0,0,0,0});world.commitPartyChange(party.snapshot());
        world.startEvent(world.eventEntrance(4355,10));
    }
    static void checkBackupEncounter(WorldSession& world){
        auto party=world.roster;
        party.setFormation({2,0,3,1,0,0,0,0});
        world.commitPartyChange(party.snapshot());
        world.rememberEventFormation();
        party.setFormation({1,4,2,6,0,0,0,0});
        party.setRear(2,true);
        world.commitPartyChange(party.snapshot());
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
    static void beginArrow(WorldSession& world){
        // The wound story removes its staged Liu Bei actor even when the formal
        // leader has already changed; exercise that independent state.
        auto party=world.roster;party.setFormation({2,3,4,5,1,0,0,0});
        for(const unsigned id:{2,3,4,5}){
            party.replaceRecord(id,world.rules.createCharacter(id,99));
        }
        world.commitPartyChange(party.snapshot());
        world.startEvent(world.eventEntrance(0,26));
    }
};
}
namespace {
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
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
    const auto presented=tt::WorldScenarioTestAccess::presentedActors(world);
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
    check(argc==2,"Expected compiled content");tt::Content content(tt::fs::u8path(argv[1]));tt::WorldSession world(content);world.newGame();
    for(unsigned frame=0;frame<8000&&!world.freeToMove();++frame)world.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
    check(world.freeToMove(),"Opening fixture failed");
    tt::WorldScenarioTestAccess::beginBowang(world);unsigned count=0,frames=0;bool wasBattle=false;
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
                    check(!world.party().inParty(5),"Zhao Yun enlisted before the post-battle reunion");
                    check(world.party().snapshot().formation==std::array<tt::CharacterId,8>{1,2,3,4,0,0,0,0},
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
    check(world.party().reserveMembers()==std::vector<tt::CharacterId>({5}),"Zhao Yun did not enlist as a reserve after the battle");
    check(world.party().character(3).xp>zhangFeiBefore.xp&&world.party().character(4).xp>kongmingBefore.xp,
          "Battle-time enlistment did not commit experience to Zhang Fei and Kongming");
    const auto liubeiBefore=world.party().character(1);
    tt::WorldScenarioTestAccess::beginArrow(world);unsigned arrowFrames=0;bool arrowWasBattle=false,arrowCast=false;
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
    check(world.party().snapshot().formation==std::array<tt::CharacterId,8>{4,2,3,5,6,7,0,0},
          "Post-illness team order still contains Liu Bei or loses the treatment party");
    tt::WorldScenarioTestAccess::checkBackupEncounter(world);
    std::cout<<"PASS Bowang team-order battles, real commands, post-battle reunion and arrow transition; "<<frames+arrowFrames<<" frames; constructed entry, no natural-route claim\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
