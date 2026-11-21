#include "tt/world/session.hpp"
#include "inventory_fixture.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace tt {
struct WorldScenarioTestAccess {
    static void prepare(WorldSession& world,unsigned map,unsigned visual,unsigned cell,unsigned x,unsigned y){
        world.newGame();
        world.mapId=uint16_t(map);world.visualId=uint16_t(visual);world.interactionCell=uint16_t(cell);
        world.scene=world.loadScene(world.mapId,world.visualId);
        world.camera.reset(int(x)-64,int(y)-64);
        world.livePalette=WorldView::palette(world.scene);
        world.instances.clear();world.field.reset();world.visibleSceneObjects.clear();
        world.fadeMode=0;world.flash.reset();world.interactions.reset();
        world.dialogue=WorldDialogue{};
    }
    static void collect(WorldSession& world,unsigned cell){
        const auto treasures=world.inventory.worldTreasures(world.mapId);
        const auto found=std::find_if(treasures.begin(),treasures.end(),[&](const auto& treasure){return treasure.cell==cell;});
        if(found==treasures.end())throw std::runtime_error("Sample treasure fixture is missing: map="+std::to_string(world.mapId)
            +" cell="+std::to_string(cell)+" cells="+std::to_string(treasures.size()));
        world.presentReward(found->reward);
        world.stepFieldInteraction({tt::InputAction::Confirm,tt::InputAction::Confirm});
    }
    static bool collected(const WorldSession& world,unsigned cell){
        for(const auto& treasure:world.inventory.worldTreasures(world.mapId))
            if(treasure.cell==cell)return treasure.collected;
        throw std::runtime_error("Sample treasure is missing");
    }
    static Reward treasureReward(const WorldSession& world,unsigned cell){
        for(const auto& treasure:world.inventory.worldTreasures(world.mapId))
            if(treasure.cell==cell)return treasure.reward;
        throw std::runtime_error("Sample treasure is missing");
    }
    static void standFacingCell(WorldSession& world,unsigned cell){
        // Mirror a settled map after its opening event: derived attributes from the loaded scene plus progress.
        world.eventRunning=false;world.eventReady=true;world.pendingEvent.reset();
        world.applyProgress();
        const unsigned width=world.scene.width;
        const int x=int(cell%width),y=int(cell/width);
        world.synchronizeFormation(world.roster.snapshot(),world.instances,
            ScenePosition{x*32+16,(y+1)*32+16,0,0},true);
    }
    static Json inventory(const WorldSession& world){return world.inventory.snapshot();}
    static unsigned quantity(const WorldSession& world,unsigned item){return world.inventory.quantity(item);}
    static void discardSlot(WorldSession& world,unsigned slot){world.inventory.discard(slot);}
    static bool pendingInteraction(const WorldSession& world){return world.pendingEvent.has_value();}
    static bool eventFinished(const WorldSession& world){return !world.eventRunning&&!world.interactions.active();}
    static void internalFailure(WorldSession& world){
        prepare(world,0x0402,0x0404,228,384,288);
        world.flow=WorldSession::Flow::Field;
        world.node="missing-internal-event";
        world.eventRunning=world.eventReady=true;
        world.pendingEvent.reset();
        try{world.step();}
        catch(const std::runtime_error& error){
            const std::string message=error.what();
            if(message.find("World step, frame ")!=std::string::npos&&
               message.find("map 1026/1028")!=std::string::npos&&
               message.find("event missing-internal-event")!=std::string::npos){
                std::cout<<"internal failure: "<<message<<'\n';
                return;
            }
            throw;
        }
        throw std::runtime_error("Invalid running event was silently ignored");
    }
    static void fullBagRetryScenario(WorldSession& world){
        const unsigned cell=228;
        prepare(world,0x0402,0x0404,cell,384,288);
        const auto& reward=treasureReward(world,cell);
        if(reward.kind!=RewardKind::Item||reward.id!=2)throw std::runtime_error("Sample item treasure changed its reward");
        tt::test::fillInventorySlots(world.inventory,1,99);
        standFacingCell(world,cell);
        const auto before=inventory(world);
        world.interact();
        if(!pendingInteraction(world))throw std::runtime_error("Full-bag treasure interaction did not reach its event");
        world.step(tt::InputActions{});
        if(!world.interactions.active())throw std::runtime_error("Full-bag treasure interaction did not open");
        if(world.interactions.treasureState().notice!="物品栏已满，暂时无法领取。")
            throw std::runtime_error("Full-bag refusal did not present the inventory notice");
        if(inventory(world)!=before)throw std::runtime_error("Full-bag claim changed inventory state");
        if(collected(world,cell))throw std::runtime_error("Full-bag claim marked the treasure collected");
        world.step(tt::InputAction::Confirm);
        world.step(tt::InputActions{});
        if(!eventFinished(world))throw std::runtime_error("Full-bag treasure event did not finish");
        discardSlot(world,0);
        const auto freed=inventory(world);
        world.interact();
        if(!pendingInteraction(world))throw std::runtime_error("Freed-slot retry did not reach its event");
        world.step(tt::InputActions{});
        if(!collected(world,cell))throw std::runtime_error("Freed-slot retry did not commit collection");
        if(quantity(world,reward.id)!=1)throw std::runtime_error("Freed-slot retry did not award exactly one item (got "+std::to_string(quantity(world,reward.id))+")");
        if(freed==inventory(world))throw std::runtime_error("Freed-slot retry did not change the inventory");
        world.step(tt::InputAction::Confirm);
        world.step(tt::InputActions{});
        if(!eventFinished(world))throw std::runtime_error("Freed-slot treasure event did not finish");
        const auto awarded=inventory(world);
        world.interact();
        if(pendingInteraction(world)||world.interactions.active())throw std::runtime_error("Repeat interaction reopened a collected treasure");
        if(inventory(world)!=awarded||!collected(world,cell))
            throw std::runtime_error("Repeat interaction changed committed treasure state");
        std::cout<<"full-bag retry: rejection left no trace, retry committed once, repeat interaction stayed closed\n";
    }
};
}

int main(int argc,char** argv){
    try{
        if(argc!=2&&argc!=3)throw std::runtime_error("Expected compiled resource directory and optional preview prefix");
        const tt::Content content(tt::fs::u8path(argv[1]));
        tt::WorldSession world(content);
        const struct Sample {unsigned map,visual,cell,x,y;const char* label;} samples[]={
            {0x0200,0x0200,534,704,512,"yellow-turban"},
            {0x0402,0x0404,228,384,288,"second-field"}
        };
        for(const auto& sample:samples){
            tt::WorldScenarioTestAccess::prepare(world,sample.map,sample.visual,sample.cell,sample.x,sample.y);
            if(tt::WorldScenarioTestAccess::collected(world,sample.cell))throw std::runtime_error("Fresh treasure is already collected");
            const auto closed=world.render();
            tt::WorldScenarioTestAccess::collect(world,sample.cell);
            if(!tt::WorldScenarioTestAccess::collected(world,sample.cell))throw std::runtime_error("Treasure interaction did not commit collection");
            const auto opened=world.render();
            unsigned changed=0;
            for(int y=0;y<224;++y)for(int x=0;x<320;++x){
                if(closed[size_t(y)*320+x]==opened[size_t(y)*320+x])continue;
                if(x<64||x>=96||y<60||y>=92)throw std::runtime_error("Treasure changed pixels outside its field sprite");
                ++changed;
            }
            if(changed<50)throw std::runtime_error("Collected field treasure did not change to the open sprite");
            std::cout<<sample.label<<": "<<changed<<" changed pixels\n";
            if(argc!=3||sample.map!=0x0200)continue;
            const auto write=[&](const std::vector<uint32_t>& pixels,const char* state){
                std::ofstream file(std::string(argv[2])+state+".ppm",std::ios::binary);
                file<<"P6\n320 224\n255\n";
                for(auto pixel:pixels){const char rgb[]={char(pixel>>16),char(pixel>>8),char(pixel)};file.write(rgb,3);}
                if(!file)throw std::runtime_error("Failed to write field treasure preview");
            };
            write(closed,"-closed");write(opened,"-open");
        }
        // Full-bag claim keeps the treasure unclaimed; a freed slot retries once; repeat interaction finds nothing left.
        tt::WorldScenarioTestAccess::fullBagRetryScenario(world);
        tt::WorldScenarioTestAccess::internalFailure(world);
        std::cout<<"PASS two field maps, real treasure interaction, closed/open sprites\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
