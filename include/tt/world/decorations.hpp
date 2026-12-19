#pragma once
#include "tt/core/content.hpp"
#include "tt/core/palette.hpp"
#include "tt/render/sprite_bank.hpp"
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>
namespace tt {
struct SceneSequence {
    bool enabled = false;
    void configure(bool active, unsigned start);
    void step();
    std::vector<std::array<int, 3>> commands(unsigned first) const;
    Json snapshot() const;
    void restore(const Json& state);

private:
    uint8_t phase = 0;
    bool pendingFirstUpdate = false;
};
struct FallingEffect {
    bool active = false;
    std::array<uint8_t, 25> counts{};
    uint32_t displayMask = 0;
    void begin(const std::vector<uint8_t>& delays);
    bool step();
    std::vector<std::array<int, 3>> commands(unsigned first) const;
    Json snapshot() const;
    void restore(const Json& state);
};
// Fixed scenery sprites: doors, bridges, switches and authored scene markers. Each map tile bank
// supplies the frames its maps can show; a frame a bank does not hold cannot be drawn there.
class Decorations {
public:
    struct EffectFrames {
        unsigned first = 0, count = 0;
    };
    explicit Decorations(const Content& content);
    std::vector<std::array<int, 3>> commands(unsigned map, uint16_t cameraX, uint16_t cameraY,
                                             const std::set<std::string>& visible) const;
    void requireObject(const std::string& name) const;
    std::vector<std::array<int, 3>> screenCommands(uint16_t frame, bool enabled) const;
    void requireFrames(unsigned map, unsigned first, unsigned last) const;
    void requireFrames(unsigned map, const EffectFrames& frames) const;
    const EffectFrames& screenOverlayFrames() const { return screenOverlay; }
    const EffectFrames& sequenceFrames() const { return sequence; }
    const EffectFrames& fallingFrames() const { return falling; }
    const SpriteBank& images() const { return *sprites; }
    // Image parts of a scenery frame on a map, in publication order: the last part draws first.
    const std::vector<SpritePart>& parts(unsigned map, unsigned frame) const;
    // Scenery whose rings change colour in turn while its map is shown: the live
    // palette entries advance one slot per step, so fades and pulses survive.
    struct PaletteCycleClock {
        unsigned map = 0, phase = 0;
    };
    void stepPaletteCycle(unsigned map, uint32_t frame, Palette& live, PaletteCycleClock& clock) const;

private:
    struct DecorationObject {
        std::string name;
        unsigned map = 0, x = 0, y = 0, frame = 0;
    };
    struct PaletteCycle {
        unsigned bank = 0, interval = 1;
        std::array<uint8_t, 15> slots{};
        uint8_t count = 0;
    };
    const Content& content;
    std::optional<SpriteBank> sprites;
    struct Bank {
        std::string name;
        std::vector<unsigned> maps;
        std::optional<unsigned> group;
        std::vector<unsigned> frames;
    };
    std::vector<Bank> banks;
    std::map<unsigned, size_t> mapBanks;
    std::map<unsigned, size_t> groupBanks;
    std::vector<DecorationObject> objects;
    std::map<unsigned, PaletteCycle> cycles;
    std::unordered_set<std::string> objectNames;
    std::vector<std::array<int, 3>> screenCommandRows;
    EffectFrames screenOverlay{}, sequence{}, falling{};
};
}
