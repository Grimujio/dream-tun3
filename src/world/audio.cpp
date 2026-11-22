#include "tt/world/session.hpp"

namespace tt {
void WorldSession::requestAudio(PlaybackRequest request){
    lastPlayback=request;
    if(const auto music=std::get_if<MusicId>(&request))currentMusic=*music;
    if(audioRequests.size()==256)audioRequests.erase(audioRequests.begin());
    audioRequests.push_back(request);
}
}
