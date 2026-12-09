#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <map>
#include <vector>
namespace tt {
class Narration {
public:
    explicit Narration(const Content& content);
    bool active=false;
    unsigned phase=0,brightness=0,cells=0,visible=0;
    std::array<int,144> glyphs{};
    void begin(unsigned id);
    void reset();
    void step();
    std::vector<uint32_t> render(const Content& content) const;
    Json snapshot() const;
private:
    struct Command {
        enum class Kind { End, Blank, Interval, Glyph };
        Kind kind = Kind::End;
        uint32_t glyph = 0;
        uint16_t frames = 0;
    };
    std::map<unsigned, std::vector<Command>> programs;
    const std::vector<Command>* program = nullptr;
    size_t cursor=0;
    uint16_t tick=0;
    uint16_t interval = 1, fadeInterval = 2;
    uint8_t fadeStep = 0;
};
}
