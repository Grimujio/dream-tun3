#pragma once
#include "tt/core/content.hpp"
#include <array>
namespace tt {
class Narration {
public:
    bool active=false;
    unsigned phase=0,brightness=0,cells=0,visible=0;
    std::array<int,144> glyphs{};
    void begin(const Json& profile);
    void reset();
    void step();
    std::vector<uint32_t> render(const Content& content) const;
    Json snapshot() const;
private:
    Json program;
    size_t cursor=0;
    uint16_t tick=0;
    uint16_t interval = 1, fadeInterval = 2;
    uint8_t fadeStep = 0;
};
}
