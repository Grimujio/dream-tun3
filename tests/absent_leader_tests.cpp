#include "tt/world/session.hpp"
#include <iostream>
#include <stdexcept>

namespace {
unsigned fieldAnimationFrame(const tt::WorldSession& world){
    return world.observe().at("field").at("animation_frame").get<unsigned>();
}
}

int main(int argc,char** argv){
    try{
        if(argc!=2)throw std::runtime_error("Expected compiled resource directory");
        const tt::Content content(tt::fs::u8path(argv[1]));
        tt::WorldSession world(content);
        world.newGame();
        // Party domain: a formation without a leader leaves the scene without
        // a leader actor, which is the state this check guards.
        auto party=world.party();party.setFormation({0,0,0,0,0,0,0,0});world.commitParty(party.snapshot());
        if(world.canSave())throw std::runtime_error("Leaderless event allowed a save");
        const auto before=fieldAnimationFrame(world);
        world.step(tt::InputActions{});
        if(fieldAnimationFrame(world)!=before+1)
            throw std::runtime_error("Field update required a missing leader");
        // Story domain: an authored event dialogue runs without a leader actor.
        std::string next;
        world.executeEventAction(tt::Json{{"op","message"},{"dialogue",u8"主线/dialogues/对白135"}},0,next);
        if(world.message().placement!=0)throw std::runtime_error("Leaderless event dialogue has no default placement");
        world.step(tt::InputActions{});
        if(world.render().size()!=320*224)
            throw std::runtime_error("Leaderless event dialogue failed to run and render");
        std::cout<<"PASS leaderless event field/dialogue/render without a placeholder actor\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
