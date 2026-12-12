#pragma once
#include "tt/core/content.hpp"
#include "tt/core/palette.hpp"
#include <array>
namespace tt {
struct PalettePulse {
    bool enabled=false,saved=false;
    uint8_t phase=0,rate=7;
    void toggle(){enabled=!enabled;if(enabled){phase=0;rate=7;}}
    void setEnabled(bool value){if(value&&!enabled){phase=0;rate=7;}enabled=value;saved=false;}
    void suspend(){saved=enabled;enabled=false;}
    void resume(){enabled=saved;phase=0;saved=false;}
    void step(uint32_t frame, const Palette& target, Palette& live);
    Json snapshot() const;
    void restore(const Json& state);
};
enum class WaveMode {Off,Growing,Shrinking};
struct WaveEffect {
    WaveMode mode=WaveMode::Off;
    uint16_t amplitude = 0, phase = 0;
    int64_t sampledVerticalScroll = 0;
    bool active() const {return mode!=WaveMode::Off;}
    std::string modeName() const;
    void setMode(const std::string& value);
    void step(int64_t verticalScroll);
    std::array<int16_t, 240> displacements(const std::array<uint8_t, 91>& quarter) const;
    Json snapshot() const;
    void restore(const Json& json);
};
}
