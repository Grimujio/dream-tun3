#pragma once
#include "tt/core/content.hpp"

namespace tt {
struct StorySource {
    fs::path story,font;
    std::string program;
};
std::vector<StorySource> storySources(const Content& content);
}
