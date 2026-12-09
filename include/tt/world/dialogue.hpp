#pragma once
#include "tt/content/story_catalog.hpp"
#include <cstdint>
#include <vector>

namespace tt {
struct WorldDialogue {
    bool fromEvent=false,closing=false,waiting=false,choice=false;
    int segment = 0, token = 0, opening = 0, closeFrame = 0, speed = 0, resultEvent = 0;
    int speaker=0,previousPose=0,previousDirection=0,placement=0;
    std::string npcActor;
    std::shared_ptr<const StoryDialogue> profile;
    std::vector<uint32_t> glyphs;
    std::vector<uint8_t> ink;
};
}
