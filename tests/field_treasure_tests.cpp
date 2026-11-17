#include "tt/world/session.hpp"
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
    static void collect(WorldSession& world){
        world.interactions.openTreasure(0x4003);
        world.interactions.step(64,64);
    }
    static bool collected(const WorldSession& world,unsigned cell){
        for(const auto& treasure:world.inventory.worldTreasures(world.mapId))
            if(treasure.cell==cell)return treasure.collected;
        throw std::runtime_error("Sample treasure is missing");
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
            tt::WorldScenarioTestAccess::collect(world);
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
        std::cout<<"PASS two field maps, real treasure interaction, closed/open sprites\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
