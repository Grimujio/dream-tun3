#include "tt/world/field_effects.hpp"
#include "tt/render/palette.hpp"
#include <algorithm>

namespace tt {
void FieldEffects::reset() {
    fadeModeValue = 0;
    fadeStepValue = 0;
    fadeMaskValue = 15;
    fadeRateValue = 1;
    characterPaletteShift = 0;
    fieldWave = WaveEffect{};
    palettePulse = PalettePulse{};
    falling = FallingEffect{};
    sceneSequence = SceneSequence{};
    flash.reset();
}

void FieldEffects::beginFade(uint8_t mode) {
    fadeModeValue = mode;
    fadeStepValue = 0;
}

bool FieldEffects::update(uint32_t frame, Palette& live, const Palette& target) {
    if(fadeModeValue) {
        if(fadeStepValue == 7) {
            if(fadeModeValue == 2) palettePulse.resume();
            fadeModeValue = 0;
            return true;
        }
        if((frame & fadeRateValue) == 0) {
            const int task = fadeModeValue - 1;
            if(fadeMaskValue & 8) {
                if(task == 0)
                    characterPaletteShift = std::max(-7, characterPaletteShift - 1);
                else if(task == 1)
                    characterPaletteShift = std::min(0, characterPaletteShift + 1);
                else if(task == 2)
                    characterPaletteShift = std::min(7, characterPaletteShift + 1);
                else
                    characterPaletteShift = std::max(0, characterPaletteShift - 1);
            }
            if(live.size() != target.size()) throw std::invalid_argument("Mismatched scene palettes");
            for(size_t bank = 0; bank < live.size() / Palette::rowSize; ++bank)
                if(fadeMaskValue == 15 || (bank < 8 && (fadeMaskValue & (1u << bank))))
                    for(size_t index = ((task == 0 || task == 2) && bank == 0) ? 1 : 0; index < 16; ++index) {
                        size_t at = bank * 16 + index;
                        uint32_t color = 0;
                        for(unsigned shift : { 0u, 8u, 16u }) {
                            int current = int((live[at] >> shift) & 255), goal = int((target[at] >> shift) & 255);
                            if(task == 0)
                                current = std::max(0, current - int(paletteStep));
                            else if(task == 1)
                                current = std::min(goal, current + int(paletteStep));
                            else if(task == 2)
                                current = std::min(255, current + int(paletteStep));
                            else if(current > goal)
                                current = std::max(goal, current - int(paletteStep));
                            else if(current < goal)
                                current = std::min(goal, current + int(paletteStep));
                            color |= uint32_t(current) << shift;
                        }
                        live[at] = color;
                    }
            ++fadeStepValue;
        }
    }
    flash.step();
    return false;
}
} // namespace tt
