#pragma once
#include "tt/content/story_catalog.hpp"
#include <array>

namespace tt {
struct WorldDialogue {
    bool fromEvent=false,closing=false,waiting=false,choice=false;
    int segment=0,token=0,opening=0,closeFrame=0,count=0,origin=0,speed=0,resultEvent=0;
    int speaker=0,previousPose=0,previousDirection=0,placement=0;
    std::string npcActor;
    std::shared_ptr<const StoryDialogue> profile;
    std::array<int,48> glyphs;
    std::array<uint8_t,48> ink;
    WorldDialogue(){glyphs.fill(-1);ink.fill(15);}
};
}
