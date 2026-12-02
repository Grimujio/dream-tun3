#include "tt/original_battle_view.hpp"
#include <algorithm>

namespace tt {
void OriginalBattleView::beginOpening(){
    partyBrightness=-7;
    openingPalette=palette;palette={};openingLines={};openingTicks=0;openingActive=true;
    for(unsigned i=0;i<36;++i)openingDelays[i]=uint8_t(i+1);
}
bool OriginalBattleView::stepOpening(){
    if(!openingActive)return false;
    if(openingTicks<16){
        if(!(openingTicks&1))for(unsigned i=0;i<64;++i){unsigned result=0;for(unsigned shift=0;shift<=8;shift+=4){unsigned mask=14u<<shift,value=palette[i]&mask;if(value<(openingPalette[i]&mask))value+=2u<<shift;result|=value;}palette[i]=uint16_t(result);}
        if(!(openingTicks&1))partyBrightness=std::min(0,partyBrightness+1);
        ++openingTicks;return true;
    }
    bool changed=false;for(unsigned i=0;i<36;++i){if(openingDelays[i]&&--openingDelays[i])continue;unsigned left=35-i,right=36+i;if(openingLines[left]>=256)continue;openingLines[left]+=16;openingLines[right]+=16;changed=true;}
    ++openingTicks;openingActive=changed;return changed;
}
}
