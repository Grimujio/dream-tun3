#pragma once
#include "tt/core/content.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/core/palette.hpp"
#include <array>
#include <optional>
namespace tt {
// The staff credits and the ending card. Their images keep a palette place per pixel, so the
// highlight and fade cycles of the 64-color credits palette reach every pixel.
class Credits {
public:
    explicit Credits(const Content& content);
    bool active=false,terminal=false;
    unsigned phase=0;
    int card=-1;
    Palette palette{}, target{};
    void reset();
    void begin();
    void beginEnding();
    void step(uint32_t frame);
    std::vector<uint32_t> render() const;
    Json snapshot() const;
    static uint32_t highlight(uint32_t color);
    static uint32_t approach(uint32_t color, uint32_t target);

private:
    std::array<std::string, 7> cards;
    std::string background, endingImage;
    std::array<uint32_t, 32> definedPalette{};
    std::array<uint32_t, 16> definedEndingPalette{};
    std::optional<SpriteBank> sprites;
    unsigned age=0,steps=0;
};
}
