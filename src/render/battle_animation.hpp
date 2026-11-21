#pragma once
#include "tt/core/content.hpp"

namespace tt {
inline unsigned advanceBattleAnimation(const Json& clip,unsigned& index,unsigned& tick,unsigned& frame,bool& stopped){
    if(stopped)return 0;
    tick=(tick-1)&255;if(tick)return 0;
    unsigned next=index+1,signals=0;for(auto at:clip.at("signals"))if(at==next)++signals;
    const auto& frames=clip.at("frames");
    if(next>=frames.size()){if(!clip.at("loop").get<bool>()){stopped=true;return signals;}next=0;}
    index=next;frame=frames.at(index).at(0);tick=frames.at(index).at(1);return signals;
}
}
