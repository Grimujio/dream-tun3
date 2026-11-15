#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <set>
namespace tt {
struct OriginalSceneSequence {
    bool enabled=false;
    void configure(bool active,unsigned start);
    void step();
    std::vector<std::array<int,3>> commands() const;
    Json snapshot() const;
    void restore(const Json& state);
private:
    uint8_t phase=0;
    bool pendingFirstUpdate=false;
};
struct OriginalFalling {
    bool active=false;
    std::array<uint8_t,25> counts{};
    uint32_t displayMask=0;
    void begin(const Json& delays);
    bool step();
    std::vector<std::array<int,3>> commands() const;
    Json snapshot() const;
    void restore(const Json& state);
};
// Fixed scenery sprites: doors, bridges, switches and authored scene markers.
class OriginalDecorations {
public:
    Json definitions;
    explicit OriginalDecorations(const Content& content);
    std::vector<std::array<int,3>> commands(unsigned map,uint16_t cameraX,uint16_t cameraY,const std::set<std::string>& visible) const;
    const Json& object(const std::string& name) const;
    std::vector<std::array<int,3>> screenCommands(uint16_t frame,bool enabled) const;
    void requireFrames(unsigned map,unsigned first,unsigned last) const;
    unsigned pixel(unsigned map,unsigned tile,unsigned x,unsigned y) const;
private:
    std::map<std::string,std::vector<uint8_t>> banks;
};
}
