#include "tt/world/session.hpp"
#include <iostream>
#include <stdexcept>

namespace tt {
struct WorldScenarioTestAccess {
    static void pauseEvent(WorldSession& world){
        world.newGame();
        world.fadeMode=0;
        world.eventRunning=true;
        world.eventReady=false;
    }
    static void removeLeader(WorldSession& world){
        const auto name=world.instances.forRole(SceneActorSource::Party,world.formationRole(0));
        if(!name)throw std::runtime_error("Opening has no leader");
        world.instances.erase(*name);
    }
    static void beginEventDialogue(WorldSession& world){
        Json profile={{"segments",Json::array()}};
        profile["segments"].push_back({{"tokens",Json::array()},{"end_event",0}});
        world.startDialogue(profile,true);
    }
    static uint32_t fieldAnimationFrame(const WorldSession& world){return world.field.animationFrame;}
};
}

int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::runtime_error("Expected compiled resource directory");
        const tt::Content content(tt::fs::u8path(argv[1]));
        tt::WorldSession world(content);
        tt::WorldScenarioTestAccess::pauseEvent(world);
        tt::WorldScenarioTestAccess::removeLeader(world);
        if(world.canSave())throw std::runtime_error("Leaderless event allowed a save");
        const auto before=tt::WorldScenarioTestAccess::fieldAnimationFrame(world);
        world.step(tt::InputActions{});
        if(!world.failure().empty()||tt::WorldScenarioTestAccess::fieldAnimationFrame(world)!=before+1)
            throw std::runtime_error("Field update required a missing leader");
        tt::WorldScenarioTestAccess::beginEventDialogue(world);
        if(world.message().placement!=0)throw std::runtime_error("Leaderless event dialogue has no default placement");
        world.step(tt::InputActions{});
        if(!world.failure().empty()||world.render().size()!=320*224)
            throw std::runtime_error("Leaderless event dialogue failed to run and render");
        std::cout<<"PASS leaderless event field/dialogue/render without a placeholder actor\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
