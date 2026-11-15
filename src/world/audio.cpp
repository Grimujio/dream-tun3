#include "tt/world/session.hpp"

namespace tt {
void WorldSession::requestAudio(unsigned command){
    lastAudio=command;if(!(command&0x8000))currentMusic=int(command);
    if(audioRequests.size()==256)audioRequests.erase(audioRequests.begin());
    audioRequests.push_back(uint16_t(command));
}
}
