#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void WorldSession::applyMetadata(const Scene& scene,SceneActors& actors,SceneCamera& nextCamera) const {
    const auto& metadata=scene.metadata;
    if(metadata.size()!=16)throw std::runtime_error("Invalid scene metadata");
    const auto name=actors.forRole(formationRole(0));
    if(!name)throw std::runtime_error("Scene placement requires a leader");
    auto position=actors.actor(*name).position;
    position.x=int(metadata[6])*256+metadata[7];
    position.y=int(metadata[8])*256+metadata[9];
    position.direction=metadata[10];position.pose=metadata[11];
    actors.setPosition(*name,std::move(position));
    const int x=metadata[4]<128?metadata[4]:int(metadata[4])-256;
    const int y=metadata[5]<128?metadata[5]:int(metadata[5])-256;
    nextCamera.reset(x*32,y*32);
}
}
