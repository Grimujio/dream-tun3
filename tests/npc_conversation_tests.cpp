#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>
#include <set>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
unsigned answer(const tt::WorldSession& world){return world.storyProgress().variable(u8"问话任务/回答");}
std::string stage(const tt::Content& content,const tt::WorldSession& world,const std::string& group){
    const tt::ResourceBundle bundle(content);
    return world.storyProgress().conversationStage(group,bundle.json("npc_dialogues.json").at("groups").at(group));
}
unsigned quantity(const tt::WorldSession& world,unsigned item=45){
    unsigned total=0;
    for(const auto& entry:world.bagEntries())if(entry.item==item)total+=entry.quantity;
    return total;
}
unsigned gold(const tt::WorldSession& world){return world.observe().at("gold").get<unsigned>();}
tt::Json serviceCheckpoint(const tt::Content& content,const std::string& actor,const std::string& group,
                           bool injured,std::optional<unsigned> funds){
    const tt::ResourceBundle bundle(content);
    bundle.json("npc_dialogues.json").at("groups").at(group);
    auto checkpoint=tt::test::stableNewGameCheckpoint(content);
    bool actorFound=false;
    for(auto& candidate:checkpoint["scene"]["actors"])
        if(candidate.at("name")==actor){candidate["position"]["conversation"]=group;actorFound=true;break;}
    if(!actorFound)throw std::runtime_error("Missing named NPC actor: "+actor);
    if(injured)for(auto& record:checkpoint["party"]["records"])
        if(record.at("id")==1){record["hp"]=1;record["mp"]=0;}
    if(funds)checkpoint["field"]["gold"]=*funds;
    return checkpoint;
}
void stabilize(tt::WorldSession& world){
    for(unsigned frame=0;frame<1000&&!world.canSave();++frame)world.step(tt::InputActions{});
    check(world.canSave(),"Source NPC opening did not stabilize");
}
void interact(tt::WorldSession& world){
    world.step(tt::InputAction::South);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);world.step(tt::InputActions{});
    check(world.talking(),"Real interaction did not open named NPC dialogue");
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, named NPC definitions and isolated output");
    const auto source=tt::fs::u8path(argv[1]),definitions=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    unsigned observations=0,serviceObservations=0;
    for(unsigned scenario=0;scenario<4;++scenario){
        const std::string mode=scenario<2?"choice":scenario==2?"next":"end";const bool no=scenario==1;
        const auto definition=tt::readJson(definitions/(mode+".json"));
        const auto root=tt::test::sourceFixtureBundle(source,output/("scenario-"+std::to_string(scenario)),definition);
        const auto actor=definition.at("npc").get<std::string>(),group=definition.at("group").get<std::string>();
        tt::Content content(root);tt::WorldSession world(content);world.newGame();stabilize(world);
        const auto before=world.sceneActors().actor(actor).position;const auto party=world.party().encode();
        interact(world);std::set<unsigned> segments;bool choice=false,done=false;
        for(unsigned frame=0;frame<5000;++frame){
            if(world.talking()){++observations;segments.insert(world.message().segment);check(!world.canSave(),"NPC dialogue allowed an unstable save");}
            if(world.message().choice){world.step(tt::InputActions{});world.step(no?tt::InputAction::South:tt::InputAction::North);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);choice=true;}
            else world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
            if(!world.talking()&&world.canSave()&&(mode=="end"||answer(world)!=0)){done=true;break;}
        }
        check(done,"Named NPC continuation did not finish");
        check(segments==std::set<unsigned>{0,1}&&choice==(mode=="choice"),"NPC segments or choice mode changed");
        check(answer(world)==(mode=="end"?0u:no?2u:1u),"Named NPC follow-up chose the wrong event");
        check(quantity(world)==unsigned(!no&&mode!="end"),"NPC branch reward changed");
        const auto after=world.sceneActors().actor(actor).position;
        check(after.pose==before.pose&&after.direction==before.direction&&after.conversation==group,"NPC closing lost facing or group identity");
        check(world.party().encode()==party,"NPC dialogue changed permanent party records");
        const auto checkpoint=world.checkpoint();
        check(checkpoint.at("version")==tt::worldSaveVersion&&checkpoint.at("content")==tt::Json{{"bundle",tt::ResourceBundle(content).identity()}},
              "NPC world save did not record the current bundle and version");
        const auto save=output/("npc-"+std::to_string(scenario)+".json");world.saveFile(save);
        auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
        check(restored->canSave()&&answer(*restored)==answer(world)&&quantity(*restored)==quantity(world),"NPC restoration lost or replayed progress");
        check(restored->sceneActors().actor(actor).position.conversation==group,"Named NPC group changed during restoration");
        if(scenario!=0)continue;
        for(unsigned service=0;service<5;++service){
            const std::string serviceGroup=service==0?u8"夹具多段":service==1?u8"夹具商店":u8"夹具住宿";
            const bool chooseNo=service==3;
            auto candidate=tt::WorldSession::fromCheckpoint(content,
                serviceCheckpoint(content,actor,serviceGroup,service>=2,service>=2?std::optional<unsigned>(service==4?9:10):std::nullopt));
            const auto pose=candidate->sceneActors().actor(actor).position;
            const auto goldBefore=gold(*candidate);
            const auto partyBefore=candidate->party().encode();
            const auto inventoryBefore=candidate->observe().at("inventory");
            interact(*candidate);bool selected=false,shop=false,finished=false;std::set<unsigned> seen;
            for(unsigned frame=0;frame<10000;++frame){
                if(candidate->talking()){seen.insert(candidate->message().segment);++serviceObservations;}
                if(candidate->message().choice){
                    candidate->step(tt::InputActions{});candidate->step(chooseNo?tt::InputAction::South:tt::InputAction::North);
                    candidate->step(tt::InputActions{});candidate->step(tt::InputAction::Confirm);selected=true;
                }else if(candidate->fieldInteraction().active()){
                    if(!shop&&service==1){
                        const auto& field=candidate->fieldInteraction();
                        check(field.merchantShelf()==std::vector<unsigned>{15,1,12},"Named shelf order changed");
                        const auto tap=[&](tt::InputAction button){candidate->step(tt::InputActions{});candidate->step(button);};
                        const auto before=quantity(*candidate,1);
                        tap(tt::InputAction::Confirm);tap(tt::InputAction::South);
                        candidate->render();
                        const auto price=field.shopPrice();
                        tap(tt::InputAction::Confirm);tap(tt::InputAction::East);tap(tt::InputAction::Confirm);
                        check(quantity(*candidate,1)==before+1&&gold(*candidate)+price==goldBefore,
                              "Named shelf selection did not complete the displayed purchase");
                    }
                    shop=true;candidate->step(frame%4==0?tt::InputAction::Cancel:tt::InputActions{});
                }else candidate->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
                if(!candidate->talking()&&candidate->canSave()){finished=true;break;}
            }
            check(finished,"Named service did not finish");
            check(shop==(service==1)&&selected==(service>=2),"Named service selected the wrong interaction");
            if(service==0)check(seen==std::set<unsigned>{0,1},"Multi-segment service lost continuation");
            if(service>=2){
                const bool paid=service==2;
                check(gold(*candidate)==(paid?0:goldBefore),"Inn debited gold on rejection or cancellation");
                const auto& leader=candidate->party().character(1);
                check(candidate->observe().at("inventory")==inventoryBefore,"Inn changed inventory");
                if(paid)check(leader.hp==leader.maxHp&&leader.mp==leader.maxMp,"Paid inn stay did not restore HP and MP");
                else check(candidate->party().encode()==partyBefore,"Inn rejection or cancellation changed party state");
            }
            const auto finalPose=candidate->sceneActors().actor(actor).position;
            check(finalPose.pose==pose.pose&&finalPose.direction==pose.direction,"Service lost facing restoration");
        }
        const std::string progressGroup=u8"夹具会话阶段";
        auto progression=tt::WorldSession::fromCheckpoint(content,serviceCheckpoint(content,actor,progressGroup,false,std::nullopt));
        check(stage(content,*progression,progressGroup)==u8"初次","Conversation did not start at its declared first stage");
        interact(*progression);
        check(progression->message().profile.at("segments").size()==1,"First stage chose the wrong profile");
        for(unsigned frame=0;frame<5000&&!progression->canSave();++frame)
            progression->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        check(progression->canSave()&&stage(content,*progression,progressGroup)==u8"再次",
              "Conversation event failed to advance the named stage");
        const auto progressionSave=output/"progression.json";
        progression->saveFile(progressionSave);
        auto resumed=tt::WorldSession::fromSave(content,progressionSave);
        check(stage(content,*resumed,progressGroup)==u8"再次","Saved conversation lost its stage");
        interact(*resumed);
        check(resumed->message().profile.at("segments").size()==2,"NPC did not use the advanced stage on the next interaction");
    }
    std::cout<<"PASS constructed named NPC choice/direct/end, services, checkpoint restore and rejection; "<<observations<<" dialogue and "<<serviceObservations<<" service observations; not a natural route\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
