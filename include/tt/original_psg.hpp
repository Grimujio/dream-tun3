#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <cstdint>
#include <vector>
namespace tt {
class OriginalPsgDriver {
public:
    struct Voice {unsigned priority=0,pending=0,program=0,cursor=0,volume=0;bool active=false;};
    std::array<Voice,3> voices{};
    std::vector<uint8_t> writes;
    std::vector<std::array<unsigned,2>> pcmRequests;
    explicit OriginalPsgDriver(const fs::path& content);
    void reset();
    void onMusicRequest();
    void request(unsigned command);
    void step();
private:
    Json definitions;
};
// Sega VDP PSG: 3 ten-bit tone counters, 16-bit noise LFSR and 2dB attenuators.
class OriginalPsgSynth {
public:
    void reset();
    void write(uint8_t value);
    int sample();
private:
    std::array<unsigned,3> periods{},counters{};
    std::array<bool,3> high{};
    std::array<unsigned,4> volumes{{15,15,15,15}};
    unsigned latched=0,noise=0,noiseCount=16;bool noiseHigh=false;
    uint16_t lfsr=0x8000;
    uint64_t clock=0;
    void tick();
};
}
