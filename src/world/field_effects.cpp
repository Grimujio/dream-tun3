#include "tt/world/field_effects.hpp"
#include <algorithm>

namespace tt {
void FieldEffects::reset() {
    fadeModeValue = 0;
    fadeStepValue = 0;
    fadeMaskValue = 15;
    fadeRateValue = 1;
    characterPaletteShift = 0;
    fieldWave = OriginalWave{};
    palettePulse = OriginalPalettePulse{};
    falling = OriginalFalling{};
    sceneSequence = OriginalSceneSequence{};
    flash.reset();
}

void FieldEffects::beginFade(uint8_t mode) {
    fadeModeValue = mode;
    fadeStepValue = 0;
}

bool FieldEffects::update(uint32_t frame, FieldPalette& live, const FieldPalette& target) {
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
            for(size_t bank = 0; bank < 4; ++bank)
                if(fadeMaskValue & (1u << bank))
                    for(size_t index = ((task == 0 || task == 2) && bank == 0) ? 1 : 0; index < 16; ++index) {
                        size_t at = bank * 16 + index;
                        uint16_t color = 0;
                        for(int shift = 1; shift <= 9; shift += 4) {
                            unsigned current = (live[at] >> shift) & 7, goal = (target[at] >> shift) & 7;
                            if(task == 0) {
                                if(current) --current;
                            } else if(task == 1) {
                                if(current < goal) ++current;
                            } else if(task == 2) {
                                if(current < 7) ++current;
                            } else if(current > goal)
                                --current;
                            color |= uint16_t(current << shift);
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
