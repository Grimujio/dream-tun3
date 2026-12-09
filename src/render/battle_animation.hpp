#pragma once
#include "tt/content/battle_art_catalog.hpp"

namespace tt {
inline unsigned advanceBattleAnimation(const BattleClip& clip, unsigned& index, unsigned& tick, unsigned& frame,
                                       bool& stopped) {
    if(stopped)return 0;
    // Decoded frame durations are 1..255. A particle that has not been primed
    // yet keeps the single legacy countdown step before its first advance.
    constexpr unsigned unprimedTicks = 255;
    tick = tick ? tick - 1 : unprimedTicks;
    if(tick) return 0;
    unsigned next = index + 1, signals = 0;
    for(auto at : clip.signals)
        if(at == next) ++signals;
    const auto& frames = clip.frames;
    if(next >= frames.size()) {
        if(!clip.loop) {
            stopped = true;
            return signals;
        }
        next = 0;
    }
    index = next;
    frame = frames.at(index).frame;
    tick = frames.at(index).ticks;
    return signals;
}
}
