#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void WorldSession::beginSceneOverlay(OverlayKind kind){
    const auto& at=leader().position;
    overlay=SceneOverlay::place(kind,at.x,at.y);
    if(kind == OverlayKind::Door) requestAudio(content.soundCommand(SoundSignal::DoorOpen));
}

void WorldSession::dispatchBuildingEvents(const std::vector<BuildingEvent>& buildingEvents) {
    bool refreshTerrain = false;
    for(const auto& ev : buildingEvents) {
        if(ev.kind == BuildingEventKind::PlaySound) {
            requestAudio(content.soundCommand(SoundSignal(uint16_t(ev.soundId))));
        } else if(ev.kind == BuildingEventKind::TerrainChanged) {
            refreshTerrain = true;
        } else if(ev.kind == BuildingEventKind::TransitionFinished) {
            if(awaitingBuildingTransition && !buildings.inTransition()) {
                awaitingBuildingTransition = false;
                storyRuntime.ready = true;
            }
        }
    }
    if(refreshTerrain && terrain.valid()) applyProgress();
}

void WorldSession::updateEffects() {
    dispatchBuildingEvents(buildings.step());
    storyRuntime.tick();
    if(effects.update(frame, livePalette, targetPalette)) storyRuntime.ready = true;
}

void WorldSession::updateReactions() {
    if(reaction.step()) storyRuntime.ready = true;
}
}
