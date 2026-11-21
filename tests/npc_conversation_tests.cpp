#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>
#include <set>

namespace tt {
struct WorldScenarioTestAccess {
    static unsigned answer(const WorldSession& world){return world.storyProgress().variable(u8"问话任务/回答");}
    static std::string stage(const WorldSession& world,const std::string& group){
        return world.storyProgress().conversationStage(group,world.npcDialogues.at("groups").at(group));
    }
    static unsigned quantity(const WorldSession& world,unsigned item=45){return world.inventory.quantity(item);}
    static unsigned gold(const WorldSession& world){return world.gold;}
    static void initialFunds(WorldSession& world,unsigned amount){world.gold=amount;}
    static void service(WorldSession& world,const std::string& actor,const std::string& group,bool injured){
        // Explicit service fixture, using only declared groups and no progress injection.
        world.npcDialogues.at("groups").at(group);
        auto position=world.instances.actor(actor).position;position.conversation=group;
        world.instances.setPosition(actor,std::move(position));
        if(injured){auto party=world.roster.snapshot();party.records.at(1).hp=1;party.records.at(1).mp=0;world.roster.restore(std::move(party));}
    }
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
void stabilize(tt::WorldSession& world){
    for(unsigned frame=0;frame<1000&&!world.canSave()&&world.failure().empty();++frame)world.step(tt::InputActions{});
    check(world.failure().empty()&&world.canSave(),"Source NPC opening did not stabilize: "+world.failure());
}
void interact(tt::WorldSession& world){
    world.step(tt::InputAction::South);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);world.step(tt::InputActions{});
    check(world.failure().empty()&&world.talking(),"Real interaction did not open named NPC dialogue: "+world.failure());
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, named NPC definitions and isolated output");
    const auto source=tt::fs::u8path(argv[1]),definitions=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    using Access=tt::WorldScenarioTestAccess;unsigned observations=0,serviceObservations=0;
    for(unsigned scenario=0;scenario<4;++scenario){
        const std::string mode=scenario<2?"choice":scenario==2?"next":"end";const bool no=scenario==1;
        const auto definition=tt::readJson(definitions/(mode+".json"));
        const auto root=tt::test::sourceFixtureBundle(source,output/("scenario-"+std::to_string(scenario)),definition);
        const auto actor=definition.at("npc").get<std::string>(),group=definition.at("group").get<std::string>();
        tt::Content content(root);tt::WorldSession world(content);world.newGame();stabilize(world);
        const auto before=world.sceneActors().actor(actor).position;const auto party=world.party().encode();
        interact(world);std::set<unsigned> segments;bool choice=false,done=false;
        for(unsigned frame=0;frame<5000&&world.failure().empty();++frame){
            if(world.talking()){++observations;segments.insert(world.message().segment);check(!world.canSave(),"NPC dialogue allowed an unstable save");}
            if(world.message().choice){world.step(tt::InputActions{});world.step(no?tt::InputAction::South:tt::InputAction::North);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);choice=true;}
            else world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
            if(!world.talking()&&world.canSave()&&(mode=="end"||Access::answer(world)!=0)){done=true;break;}
        }
        check(world.failure().empty()&&done,world.failure().empty()?"Named NPC continuation did not finish":world.failure());
        check(segments==std::set<unsigned>{0,1}&&choice==(mode=="choice"),"NPC segments or choice mode changed");
        check(Access::answer(world)==(mode=="end"?0u:no?2u:1u),"Named NPC follow-up chose the wrong event");
        check(Access::quantity(world)==unsigned(!no&&mode!="end"),"NPC branch reward changed");
        const auto after=world.sceneActors().actor(actor).position;
        check(after.pose==before.pose&&after.direction==before.direction&&after.conversation==group,"NPC closing lost facing or group identity");
        check(world.party().encode()==party,"NPC dialogue changed permanent party records");
        const auto checkpoint=world.checkpoint();check(checkpoint.at("version")==7&&checkpoint.at("content")==tt::Json{{"bundle",tt::ResourceBundle(content.root).identity()}},"NPC world save did not bind the complete resource bundle");
        const auto save=output/("npc-"+std::to_string(scenario)+".json");world.saveFile(save);
        auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
        check(restored->failure().empty()&&restored->canSave()&&Access::answer(*restored)==Access::answer(world)&&Access::quantity(*restored)==Access::quantity(world),"NPC restoration lost or replayed progress");
        check(restored->sceneActors().actor(actor).position.conversation==group,"Named NPC group changed during restoration");
        if(scenario!=0)continue;
        for(unsigned service=0;service<5;++service){
            const std::string serviceGroup=service==0?u8"夹具多段":service==1?u8"夹具商店":u8"夹具住宿";const bool chooseNo=service==3;
            tt::WorldSession candidate(content);candidate.newGame();stabilize(candidate);
            const auto pose=candidate.sceneActors().actor(actor).position;
            Access::service(candidate,actor,serviceGroup,service>=2);
            if(service>=2)Access::initialFunds(candidate,service==4?9:10);
            const auto gold=Access::gold(candidate);
            const auto partyBefore=candidate.party().encode();
            const auto inventoryBefore=candidate.observe().at("inventory");
            interact(candidate);bool selected=false,shop=false,finished=false;std::set<unsigned> seen;
            for(unsigned frame=0;frame<10000&&candidate.failure().empty();++frame){
                if(candidate.talking()){seen.insert(candidate.message().segment);++serviceObservations;}
                if(candidate.message().choice){candidate.step(tt::InputActions{});candidate.step(chooseNo?tt::InputAction::South:tt::InputAction::North);candidate.step(tt::InputActions{});candidate.step(tt::InputAction::Confirm);selected=true;}
                else if(candidate.fieldInteraction().active()){
                    if(!shop&&service==1){
                        const auto& field=candidate.fieldInteraction();
                        check(field.merchantShelf()==std::vector<unsigned>{15,1,12},"Named shelf order changed");
                        const auto tap=[&](tt::InputAction button){candidate.step(tt::InputActions{});candidate.step(button);};
                        const auto before=Access::quantity(candidate,1);
                        tap(tt::InputAction::Confirm);tap(tt::InputAction::South);
                        candidate.render();
                        const auto price=field.shopPrice();
                        tap(tt::InputAction::Confirm);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);
                        check(Access::quantity(candidate,1)==before+1&&Access::gold(candidate)+price==gold,
                              "Named shelf selection did not complete the displayed purchase");
                    }
                    shop=true;candidate.step(frame%4==0?tt::InputAction::Cancel:tt::InputActions{});
                }
                else candidate.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
                if(!candidate.talking()&&candidate.canSave()){finished=true;break;}
            }
            check(candidate.failure().empty()&&finished,"Named service did not finish: "+candidate.failure());
            check(shop==(service==1)&&selected==(service>=2),"Named service selected the wrong interaction");
            if(service==0)check(seen==std::set<unsigned>{0,1},"Multi-segment service lost continuation");
            if(service>=2){
                const bool paid=service==2;
                check(Access::gold(candidate)==(paid?0:gold),"Inn debited gold on rejection or cancellation");
                const auto& leader=candidate.party().character(1);
                check(candidate.observe().at("inventory")==inventoryBefore,"Inn changed inventory");
                if(paid)check(leader.hp==leader.maxHp&&leader.mp==leader.maxMp,"Paid inn stay did not restore HP and MP");
                else check(candidate.party().encode()==partyBefore,"Inn rejection or cancellation changed party state");
            }
            const auto finalPose=candidate.sceneActors().actor(actor).position;
            check(finalPose.pose==pose.pose&&finalPose.direction==pose.direction,"Service lost facing restoration");
        }
        const std::string progressGroup=u8"夹具会话阶段";
        tt::WorldSession progression(content);progression.newGame();stabilize(progression);
        Access::service(progression,actor,progressGroup,false);
        check(Access::stage(progression,progressGroup)==u8"初次","Conversation did not start at its declared first stage");
        interact(progression);
        check(progression.message().profile.at("segments").size()==1,"First stage chose the wrong profile");
        for(unsigned frame=0;frame<5000&&!progression.canSave()&&progression.failure().empty();++frame)
            progression.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        check(progression.canSave()&&progression.failure().empty()&&Access::stage(progression,progressGroup)==u8"再次",
              "Conversation event failed to advance the named stage");
        const auto progressionSave=output/"progression.json";
        progression.saveFile(progressionSave);
        auto resumed=tt::WorldSession::fromSave(content,progressionSave);
        check(Access::stage(*resumed,progressGroup)==u8"再次","Saved conversation lost its stage");
        interact(*resumed);
        check(resumed->message().profile.at("segments").size()==2,"NPC did not use the advanced stage on the next interaction");
        // Static continuation and reward references are rejected at resource compilation.
    }
    std::cout<<"PASS constructed named NPC choice/direct/end, services, v7 restore and rejection; "<<observations<<" dialogue and "<<serviceObservations<<" service observations; not a natural route\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
