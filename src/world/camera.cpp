#include "tt/world/session.hpp"
#include <stdexcept>
namespace tt {
void WorldSession::beginScroll(unsigned direction){
    if(direction>=4)throw std::runtime_error("Unknown camera direction");
    camera.beginScroll(CameraDirection(direction));
}
void WorldSession::updateCamera(){camera.step(frame);}
}
