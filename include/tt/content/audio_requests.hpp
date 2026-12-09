#pragma once
#include "tt/audio/requests.hpp"
#include "tt/core/validated_json.hpp"

namespace tt {
inline MusicId readMusicId(const Json& value){return MusicId(json_checks::bounded(value,32767));}
inline SoundId readSoundId(const Json& value) { return SoundId(json_checks::bounded(value, soundIdCount - 1)); }

inline void to_json(Json& output,const PlaybackRequest& request){
    if(const auto music=std::get_if<MusicId>(&request))
        output={{"kind","music"},{"id",unsigned(*music)}};
    else output={{"kind","sound"},{"id",unsigned(std::get<SoundId>(request))}};
}
}
