#pragma once
#include "tt/scene/flash.hpp"
#include "tt/world/decorations.hpp"
#include "tt/world/wave.hpp"
#include <array>
#include <cstdint>
#include <string>

namespace tt {
// The four 16-colour banks the field palette transitions operate on.
using FieldPalette = std::array<uint16_t, 4 * 16>;
// Presentation-only field effect state. Gameplay state stays on the session;
// this object owns the transient fade, flash, wave, falling and pulse clocks.
class FieldEffects {
public:
    void reset();
    void beginFade(uint8_t mode);
    void setFadeMask(uint8_t mask) { fadeMaskValue = mask; }
    void setFadeRate(uint8_t rate) { fadeRateValue = rate; }
    bool update(uint32_t frame, FieldPalette& live, const FieldPalette& target);
    void stepWave(int verticalScroll) { fieldWave.step(verticalScroll); }
    bool stepFalling() { return falling.step(); }
    void stepSequence() { sceneSequence.step(); }
    void stepPalette(uint16_t frame, const FieldPalette& target, FieldPalette& live) {
        palettePulse.step(frame, target, live);
    }
    void beginFlash() { flash.begin(); }
    void setWaveMode(const std::string& mode) { fieldWave.setMode(mode); }
    void startFalling(const Json& delays) { falling.begin(delays); }
    void configureSequence(bool enabled, unsigned phase) { sceneSequence.configure(enabled, phase); }
    void suspendPalette() { palettePulse.suspend(); }
    void resumePalette() { palettePulse.resume(); }
    void setPaletteEnabled(bool enabled) { palettePulse.setEnabled(enabled); }
    void togglePalette() { palettePulse.toggle(); }
    bool fading() const { return fadeModeValue != 0; }
    uint8_t fadeMode() const { return fadeModeValue; }
    uint8_t fadeStep() const { return fadeStepValue; }
    uint8_t fadeMask() const { return fadeMaskValue; }
    uint8_t fadeRate() const { return fadeRateValue; }
    int paletteShift() const { return characterPaletteShift; }
    void setPaletteShift(int value) { characterPaletteShift = value; }
    OriginalWave& wave() { return fieldWave; }
    const OriginalWave& wave() const { return fieldWave; }
    OriginalPalettePulse& palette() { return palettePulse; }
    const OriginalPalettePulse& palette() const { return palettePulse; }
    OriginalFalling& fallingEffect() { return falling; }
    const OriginalFalling& fallingEffect() const { return falling; }
    OriginalSceneSequence& sequence() { return sceneSequence; }
    const OriginalSceneSequence& sequence() const { return sceneSequence; }
    SceneFlash& flashEffect() { return flash; }
    const SceneFlash& flashEffect() const { return flash; }

private:
    uint8_t fadeModeValue = 0;
    uint8_t fadeStepValue = 0;
    uint8_t fadeMaskValue = 15;
    uint8_t fadeRateValue = 1;
    int characterPaletteShift = 0;
    OriginalWave fieldWave;
    OriginalPalettePulse palettePulse;
    OriginalFalling falling;
    OriginalSceneSequence sceneSequence;
    SceneFlash flash;
};
} // namespace tt
