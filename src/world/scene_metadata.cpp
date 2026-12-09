#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void WorldSession::applyMetadata(const Scene& scene,SceneActors& actors,SceneCamera& nextCamera) const {
    const auto name=actors.forRole(SceneActorSource::Party,formationRole(0));
    if(!name){
        // An event may intentionally remove the staged leader (for example,
        // when Liu Bei is wounded) before assembling the next cast. Stable
        // free exploration still requires a formal leader.
        if(!storyRuntime.running) throw std::runtime_error("Scene placement requires a leader");
        nextCamera.reset(scene.cameraX * 32, scene.cameraY * 32);
        return;
    }
    auto position=actors.actor(*name).position;
    position.x = scene.entryX;
    position.y = scene.entryY;
    position.heading = facingFromIndex(scene.facing);
    position.setPose(scene.pose);
    std::vector<std::pair<std::string,ScenePosition>> placements;
    for(const auto& actor:actors.snapshot().actors)if(actor.name==*name||actor.followsParty){
        auto placed=actor.position;
        placed.x = position.x;
        placed.y = position.y;
        placed.heading = position.heading;
        placed.facing = position.facing;
        placed.frame = position.frame;
        placed.jump = position.jump;
        placements.emplace_back(actor.name,std::move(placed));
    }
    actors.applyPositions(placements);
    nextCamera.reset(scene.cameraX * 32, scene.cameraY * 32);
}
}
