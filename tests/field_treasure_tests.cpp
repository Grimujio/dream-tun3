#include "tt/world/session.hpp"
#include "story_checkpoint_fixture.hpp"
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
using namespace tt;
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}

std::unique_ptr<WorldSession> treasureSession(const Content& content, unsigned map, unsigned visual, unsigned cell,
                                              bool fullBag = false) {
    auto world=test::stableNewGameSession(content);
    std::string next;
    world->executeEventAction({{"op","prepare_scene"},{"map",map},{"visual",visual}},0,next);
    world->executeEventAction({{"op","commit_scene"}},0,next);
    const auto width=unsigned(world->map().width);
    auto checkpoint=test::faceLeader(world->checkpoint(),int(cell%width)*32+16,int(cell/width+1)*32+16,0);
    if(fullBag)checkpoint=test::fullBagFixture(std::move(checkpoint));
    return WorldSession::fromCheckpoint(content,checkpoint);
}

WorldTreasure treasure(const Content& content,const WorldSession& world,unsigned map,unsigned cell){
    OriginalInventory inventory(content);
    inventory.restore(world.observe().at("inventory"));
    for(const auto& treasure:inventory.worldTreasures(map))
        if(treasure.cell==cell)return treasure;
    throw std::runtime_error("Sample treasure is missing");
}

void interactWithTreasure(WorldSession& world){
    world.step(InputAction::Confirm);
    for(unsigned frame=0;frame<120&&!world.fieldInteraction().active();++frame)world.step();
    check(world.interaction().kind==WorldInteractionKind::Treasure,"Treasure interaction did not open");
}

void finishTreasure(WorldSession& world){
    world.step();
    for(unsigned frame=0;frame<120&&!world.freeToMove();++frame)
        world.step(frame%2?InputActions{}:InputAction::Confirm);
    check(world.freeToMove(),"Treasure event did not return to the field");
}

void internalFailure(const Content& content){
    auto world = treasureSession(content, 0x0402, 0x0404, 228);
    world->startEvent({"missing-internal-event",0});
    try{world->step();}
    catch(const std::runtime_error& error){
        const std::string message=error.what();
        if(message.find("World step, frame ")!=std::string::npos&&
           message.find("map 1026/1028")!=std::string::npos&&
           message.find("event missing-internal-event")!=std::string::npos)return;
        throw;
    }
    throw std::runtime_error("Invalid running event was silently ignored");
}

void fullBagRetryScenario(const Content& content){
    constexpr unsigned map=0x0402,cell=228;
    auto session = treasureSession(content, map, 0x0404, cell, true);
    auto& world=*session;
    const auto reward=treasure(content,world,map,cell).reward;
    check(reward.kind==RewardKind::Item&&reward.id==2,"Sample item treasure changed its reward");
    const auto before=world.observe().at("inventory");
    interactWithTreasure(world);
    check(world.fieldInteraction().treasureState().notice=="物品栏已满，暂时无法领取。",
          "Full-bag refusal did not present the inventory notice");
    check(world.observe().at("inventory")==before&&!treasure(content,world,map,cell).collected,
          "Full-bag claim changed inventory or marked the treasure collected");
    finishTreasure(world);
    world.discardBagEntry(0);
    world.step();
    interactWithTreasure(world);
    check(treasure(content,world,map,cell).collected&&test::inventoryQuantity(world,reward.id)==1,
          "Freed-slot retry did not award exactly one item and commit collection");
    finishTreasure(world);
    world.step();
    const auto awarded=world.observe().at("inventory");
    world.step(InputAction::Confirm);
    world.step();
    check(world.freeToMove()&&world.observe().at("inventory")==awarded&&treasure(content,world,map,cell).collected,
          "Repeat interaction reopened the collected treasure or changed the inventory");
    std::cout<<"PASS full-bag refusal and single-claim retry\n";
}
}

int main(int argc,char** argv){
    try{
        if(argc!=2&&argc!=3)throw std::runtime_error("Expected compiled resource directory and optional preview prefix");
        const tt::Content content(tt::fs::u8path(argv[1]));
        const struct Sample {
            unsigned map, visual, cell;
            const char* label;
        } samples[] = { { 0x0200, 0x0200, 534, "yellow-turban" }, { 0x0402, 0x0404, 228, "second-field" } };
        for(const auto& sample:samples){
            auto world = treasureSession(content, sample.map, sample.visual, sample.cell);
            auto sameScene=world->checkpoint();
            const auto box = treasure(content, *world, sample.map, sample.cell);
            check(!box.collected, "Fresh treasure is already collected");
            const auto camera = world->observe().at("camera");
            const int left = int(box.x) - camera.at("x").get<int>(), top = int(box.y) - camera.at("y").get<int>();
            const auto closed=world->render();
            const auto palette = world->observe().at("live_palette");
            interactWithTreasure(*world);
            finishTreasure(*world);
            check(treasure(content,*world,sample.map,sample.cell).collected,"Treasure interaction did not commit collection");
            // Compare the two inventory states against the same scene and frame.
            sameScene.at("inventory")=world->checkpoint().at("inventory");
            const auto opened=WorldSession::fromCheckpoint(content,sameScene)->render();
            unsigned changed=0;
            for(int y=0;y<224;++y)for(int x=0;x<320;++x){
                if(closed[size_t(y)*320+x]==opened[size_t(y)*320+x])continue;
                if(x < left || x >= left + 32 || y < top - 4 || y >= top + 28)
                    throw std::runtime_error("Treasure changed pixels outside its field sprite");
                ++changed;
            }
            if(changed<50)throw std::runtime_error("Collected field treasure did not change to the open sprite");
            std::cout<<sample.label<<": "<<changed<<" changed pixels\n";
            // Every chest pixel keeps a palette place, so the chest follows the live scene palette (bank 2):
            // where the two images differ, at least one side must take a colour from that bank (the other may be
            // background).
            const auto expand=[](unsigned level){return (level<<5)|(level<<2)|(level>>1);};
            std::set<uint32_t> bank;
            for(unsigned i = 33; i < 48; ++i) {
                const unsigned value = palette.at(i).get<unsigned>();
                bank.insert((expand((value >> 1) & 7) << 16) | (expand((value >> 5) & 7) << 8) |
                            expand((value >> 9) & 7));
            }
            for(size_t i=0;i<closed.size();++i){
                if(closed[i]==opened[i])continue;
                if(!bank.count(closed[i]) && !bank.count(opened[i]))
                    throw std::runtime_error("Field treasure did not follow the live scene palette");
            }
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
        fullBagRetryScenario(content);
        internalFailure(content);
        std::cout<<"PASS two field maps, real treasure interaction, closed/open sprites\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
