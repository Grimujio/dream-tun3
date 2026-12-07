#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void WorldSession::beginSceneOverlay(OverlayKind kind){
    const auto& at=leader().position;
    overlay=SceneOverlay::place(kind,at.x,at.y);
}

void WorldSession::dispatchBuildingEvents(const std::vector<BuildingEvent>& buildingEvents) {
    bool refreshTerrain = false;
    for(const auto& ev : buildingEvents) {
        if(ev.kind == BuildingEventKind::PlaySound) {
            requestAudio(readSoundId(Json(ev.soundId)));
        } else if(ev.kind == BuildingEventKind::TerrainChanged) {
            refreshTerrain = true;
        } else if(ev.kind == BuildingEventKind::TransitionFinished) {
            if(awaitingBuildingTransition && !buildings.inTransition()) {
                awaitingBuildingTransition = false;
                eventReady = true;
            }
        }
    }
    if(refreshTerrain && terrain.valid()) applyProgress();
}

void WorldSession::updateEffects() {
    dispatchBuildingEvents(buildings.step());
    if(delay&&--delay==0)eventReady=true;
    if(fadeMode){
        if(fadeStep==7){if(fadeMode==2)palettePulse.resume();fadeMode=0;eventReady=true;return;}
        if((frame&fadeRate)==0){
            int task=fadeMode-1;
            if(fadeMask&8){if(task==0)characterPaletteShift=std::max(-7,characterPaletteShift-1);else if(task==1)characterPaletteShift=std::min(0,characterPaletteShift+1);else if(task==2)characterPaletteShift=std::min(7,characterPaletteShift+1);else characterPaletteShift=std::max(0,characterPaletteShift-1);}
            for(size_t bank=0;bank<4;++bank)if(fadeMask&(1u<<bank))for(size_t index=((task==0||task==2)&&bank==0)?1:0;index<16;++index){size_t at=bank*16+index;uint16_t color=0;
                for(int shift=1;shift<=9;shift+=4){unsigned current=(livePalette[at]>>shift)&7,target=(targetPalette[at]>>shift)&7;
                    if(task==0){if(current)--current;}else if(task==1){if(current<target)++current;}else if(task==2){if(current<7)++current;}else if(current>target)--current;color|=uint16_t(current<<shift);
                }livePalette[at]=color;
            }++fadeStep;
        }
    }
    flash.step();
}

void WorldSession::updateReactions(){if(reaction.step())eventReady=true;}
}
