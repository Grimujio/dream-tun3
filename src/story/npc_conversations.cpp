#include "tt/world/session.hpp"

namespace tt {
void WorldSession::continueNpcDialogue(){
    const auto& continuation=dialogue.profile.at("continuation");
    const auto& target=continuation.at(continuation.contains("yes")?(selector==0?"yes":"no"):"next");
    node=target.is_string()?target.get<std::string>():target.at("regions").at(std::to_string(mapId/256)).get<std::string>();
    pendingEvent.reset();commands=0;eventRunning=eventReady=true;savedCameraSpeed=uint8_t(camera.speed());
}
}
