#pragma once
#include "tt/audio/requests.hpp"
#include <array>
#include <cstdint>
#include <variant>
#include <vector>
namespace tt {
class ResourceBundle;
class PcmPlayer;
class PsgDriver {
public:
    struct Voice {unsigned priority=0,pending=0,program=0,cursor=0,volume=0;bool active=false;};
    std::array<Voice,3> voices{};
    std::vector<uint8_t> writes;
    struct PcmCommand {unsigned code,attenuation;};
    std::vector<PcmCommand> pcmRequests;
    PsgDriver(const ResourceBundle& resources,const PcmPlayer& pcm);
    void reset();
    void onMusicRequest();
    // Returns true when the command starts a native PCM sample.
    bool request(PsgCommand command);
    void step();
private:
    bool execute(unsigned command);
    struct ToneCommand {unsigned voice,priority,program;};
    using Command = std::variant<ToneCommand,PcmCommand>;
    enum class Opcode {End,Rest,Volume,Sound,Write};
    struct Instruction {Opcode opcode;unsigned first=0,second=0;};
    std::vector<Command> commands;
    std::vector<std::vector<Instruction>> programs;
};
// Sega VDP PSG: 3 ten-bit tone counters, 16-bit noise LFSR and 2dB attenuators.
class PsgSynth {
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
