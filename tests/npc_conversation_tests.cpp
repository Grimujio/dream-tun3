#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>
#include <set>

namespace tt {
struct WorldScenarioTestAccess {
    static unsigned answer(const WorldSession& world){return world.campaign.encode().at("state").at(u8"问话任务/回答");}
    static unsigned quantity(const WorldSession& world){return world.inventory.quantity(45);}
    static unsigned gold(const WorldSession& world){return world.gold;}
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
    for(unsigned frame=0;frame<1000&&!world.canSave()&&world.failure().empty();++frame)world.step(0);
    check(world.failure().empty()&&world.canSave(),"Source NPC opening did not stabilize: "+world.failure());
}
void interact(tt::WorldSession& world){
    world.step(2);world.step(0);world.step(64);world.step(0);
    check(world.failure().empty()&&world.message().active,"Real interaction did not open named NPC dialogue: "+world.failure());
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
            if(world.message().active){++observations;segments.insert(world.message().segment);check(!world.canSave(),"NPC dialogue allowed an unstable save");}
            if(world.message().choice){world.step(0);world.step(no?2:1);world.step(0);world.step(64);choice=true;}
            else world.step(frame%17==0?64:0);
            if(!world.message().active&&world.canSave()&&(mode=="end"||Access::answer(world)!=0)){done=true;break;}
        }
        check(world.failure().empty()&&done,world.failure().empty()?"Named NPC continuation did not finish":world.failure());
        check(segments==std::set<unsigned>{0,1}&&choice==(mode=="choice"),"NPC segments or choice mode changed");
        check(Access::answer(world)==(mode=="end"?0u:no?2u:1u),"Named NPC follow-up chose the wrong event");
        check(Access::quantity(world)==unsigned(!no&&mode!="end"),"NPC branch reward changed");
        const auto after=world.sceneActors().actor(actor).position;
        check(after.pose==before.pose&&after.direction==before.direction&&after.conversation==group,"NPC closing lost facing or group identity");
        check(world.party().encode()==party,"NPC dialogue changed permanent party records");
        const auto checkpoint=world.checkpoint();check(checkpoint.at("version")==5&&checkpoint.at("content")==tt::Json{{"bundle",tt::ResourceBundle(content.root).identity()}},"NPC world save did not bind the complete resource bundle");
        const auto save=output/("npc-"+std::to_string(scenario)+".json");world.saveFile(save);
        auto restored=tt::WorldSession::fromSave(content,save);
        for(unsigned frame=0;frame<60;++frame)restored->step(0);
        check(restored->failure().empty()&&restored->canSave()&&Access::answer(*restored)==Access::answer(world)&&Access::quantity(*restored)==Access::quantity(world),"NPC restoration lost or replayed progress");
        check(restored->sceneActors().actor(actor).position.conversation==group,"Named NPC group changed during restoration");
        if(scenario!=0)continue;
        for(unsigned service=0;service<4;++service){
            const std::string serviceGroup=service==0?u8"夹具多段":service==1?u8"夹具商店":u8"夹具住宿";const bool chooseNo=service==3;
            tt::WorldSession candidate(content);candidate.newGame();stabilize(candidate);
            const auto pose=candidate.sceneActors().actor(actor).position;
            Access::service(candidate,actor,serviceGroup,service>=2);const auto gold=Access::gold(candidate);
            interact(candidate);bool selected=false,shop=false,finished=false;std::set<unsigned> seen;
            for(unsigned frame=0;frame<10000&&candidate.failure().empty();++frame){
                if(candidate.message().active){seen.insert(candidate.message().segment);++serviceObservations;}
                if(candidate.message().choice){candidate.step(0);candidate.step(chooseNo?2:1);candidate.step(0);candidate.step(64);selected=true;}
                else if(candidate.fieldInteraction().active()){shop=true;candidate.step(frame%4==0?16:0);}
                else candidate.step(frame%17==0?64:0);
                if(!candidate.message().active&&candidate.canSave()){finished=true;break;}
            }
            check(candidate.failure().empty()&&finished,"Named service did not finish: "+candidate.failure());
            check(shop==(service==1)&&selected==(service>=2),"Named service selected the wrong interaction");
            if(service==0)check(seen==std::set<unsigned>{0,1},"Multi-segment service lost continuation");
            if(service>=2){check(Access::gold(candidate)==(chooseNo?gold:gold-10),"Inn fee or decline changed");
                check(candidate.party().character(1).hp==(chooseNo?1:candidate.party().character(1).maxHp),"Inn healing or decline changed");}
            const auto finalPose=candidate.sceneActors().actor(actor).position;
            check(finalPose.pose==pose.pose&&finalPose.direction==pose.direction,"Service lost facing restoration");
        }
        for(unsigned mutation=0;mutation<2;++mutation){
            auto bad=definition;const std::string name=mutation==0?"npc_dialogues.json":"story_campaign.json";
            if(mutation==0)bad["resources"][name]["groups"][group]["profiles"][definition.at("stage").get<std::string>()]["continuation"]["yes"]="missing";
            // 369 is now a registered forged shield; use a genuinely unknown reward identity.
            else bad["resources"][name]["nodes"][u8"问话任务/接受/补药"]["value"]=65535;
            const auto badRoot=tt::test::sourceFixtureBundle(source,output/("invalid-"+std::to_string(mutation)),bad);
            tt::ResourceBundle(badRoot).json(name); // The signed fixture is coherent before domain validation.
            bool rejected=false;try{tt::Content badContent(badRoot);tt::WorldSession invalid(badContent);}catch(const std::exception&){rejected=true;}
            check(rejected,"Invalid named NPC continuation or reward was accepted");
        }
    }
    std::cout<<"PASS constructed named NPC choice/direct/end, services, v5 restore and rejection; "<<observations<<" dialogue and "<<serviceObservations<<" service observations; not a natural route\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
