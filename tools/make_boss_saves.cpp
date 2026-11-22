// One-off helper: construct three 60-level world saves for boss retries.
// Not part of the shipped game; built manually with the C++ toolchain.
#include "tt/world/session.hpp"
#include "tt/core/resource_bundle.hpp"
#include <array>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace tt {
// Mirror of the friend declaration in session.hpp; lets this helper stage a
// world checkpoint from a stable free-moving state on a chosen field map.
struct WorldScenarioTestAccess {
    static void setParty60(WorldSession& world){
        auto party=world.roster;
        const std::array<CharacterId,8> formation{1,2,3,4,5,6,7,8};
        for(unsigned id=1;id<=8;++id){
            if(!party.inParty(id))party.recruit(id);
            auto c=world.rules.createCharacter(id,60);
            // Full tactic set, like the fixture used by final_battle_capture.
            c.tactics={};unsigned used=0;std::set<unsigned> learned;
            const auto learn=[&](unsigned skill){
                if(used<c.tactics.size()&&learned.insert(skill).second)c.tactics[used++]=uint8_t(skill);
            };
            const unsigned first=(id==1?1:id==2?31:id==3?61:id==4?1:1);
            for(unsigned skill=first;skill<world.rules.data.at("skills").size()&&used<c.tactics.size();++skill){
                if(id==8&&skill==84)continue;
                if(world.rules.data.at("skills").at(skill).at("operation")!="unavailable")learn(skill);
            }
            for(unsigned skill=unsigned(world.rules.data.at("skills").size())-1;skill&&used<c.tactics.size();--skill)
                if(!(id==8&&skill==84)&&world.rules.data.at("skills").at(skill).at("operation")!="unavailable")learn(skill);
            c.hp=c.maxHp;c.mp=c.maxMp;c.recoveryMeter=33;
            party.replaceRecord(id,c);
        }
        party.setFormation(formation);
        for(unsigned id=5;id<=8;++id)party.setRear(id,true);
        world.commitPartyChange(party.snapshot());
    }
    static void placeOnMap(WorldSession& world,unsigned map,unsigned visual,const std::string& progressFlag){
        // Reuse the opening scene transition pattern: move to the requested map,
        // re-seat the party as scene actors and apply scene metadata for a legal
        // leader position, then reload field/NPC/progress for that map.
        if(!progressFlag.empty())world.progressFlags.insert(progressFlag);
        world.mapId=uint16_t(map);
        world.visualId=uint16_t(visual);
        world.scene=world.loadScene(world.mapId,world.visualId);
        auto scene=world.instances;
        world.synchronizeFormation(world.roster.snapshot(),scene);
        world.instances=std::move(scene);
        world.applyMetadata(world.scene,world.instances,world.camera);
        world.loadNpcs(world.mapId);
        world.field.load(world.mapId);
        std::copy(world.scene.attributes.begin(),world.scene.attributes.end(),world.attributes.begin());
        world.applyProgress();
        world.targetPalette=WorldView::palette(world.scene);
        world.livePalette=world.targetPalette;
        world.pendingEvent=0;world.eventRunning=false;world.eventReady=true;
        world.pendingBattleFormation.reset();world.preparedScene.reset();
        world.inBattle=false;world.gameOver=false;world.completed=false;world.error.clear();
        world.interactions.reset();world.dialogue=WorldDialogue{};world.narration.reset();
        world.fadeMode=0;world.fadeStep=0;world.flash.reset();
    }
    static bool canSave(const WorldSession& world){return world.canSave();}
    static unsigned cellAttribute(const WorldSession& world,unsigned cell){
        return world.attributes.at(cell);
    }
};
}

namespace {
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
}

int main(int argc,char** argv){try{
    check(argc==3,"Expected compiled content and output directory");
    const tt::fs::path contentDir=tt::fs::u8path(argv[1]);
    const tt::fs::path output=tt::fs::absolute(tt::fs::u8path(argv[2]));
    tt::fs::create_directories(output);
    const tt::Content content(contentDir);
    struct Target {const char* name;unsigned map;unsigned visual;const char* flag;unsigned cell;unsigned trigger;};
    // Boss entrance regions: Bowang(17)/Wang Lang(39)/Hanzhong Cao Ren(0).
    // Progress flags make the story trigger cells appear on the field map.
    const Target targets[]={
        {"slot1-caoren-1-2",4354,4356,"进度·区域10事件067·步骤027",610,10},
        {"slot2-wanglang",9990,9988,"进度·区域36事件065·步骤001",223,57},
        {"slot3-caoren-3",0,0,"",939,26}
    };
    for(const auto& target:targets){
        tt::WorldSession world(content);
        world.newGame();
        for(unsigned f=0;f<8000&&!world.freeToMove()&&world.failure().empty();++f)world.step(f%17?0:64);
        check(world.freeToMove()&&world.failure().empty(),"Opening did not settle: "+world.failure());
        tt::WorldScenarioTestAccess::setParty60(world);
        tt::WorldScenarioTestAccess::placeOnMap(world,target.map,target.visual,target.flag);
        // Let one frame settle any pending audio/camera without starting an event.
        world.step(0);
        check(world.failure().empty(),std::string("Failed on ")+target.name+": "+world.failure());
        check(tt::WorldScenarioTestAccess::canSave(world),std::string("Not saveable: ")+target.name);
        const auto file=output/(std::string(target.name)+".json");
        world.saveFile(file);
        // Reload through the real save path to prove the checkpoint is valid.
        auto loaded=tt::WorldSession::fromSave(content,file);
        check(loaded->freeToMove(),std::string("Reload not free: ")+target.name);
        check(loaded->observe().at("map").get<unsigned>()==target.map,std::string("Map mismatch: ")+target.name);
        for(unsigned id=1;id<=8;++id)check(loaded->party().character(id).level==60,std::string("Level mismatch: ")+target.name);
        const auto cellAttr=tt::WorldScenarioTestAccess::cellAttribute(*loaded,target.cell);
        std::cout<<target.name<<" map="<<world.observe().at("map").get<unsigned>()
                 <<" trigger_cell="<<target.cell<<" attr="<<cellAttr<<" expect="<<target.trigger
                 <<" node="<<world.eventNode()<<" verified -> "<<file.string()<<"\n";
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
