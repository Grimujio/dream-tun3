#include "tt/world/session.hpp"

namespace tt {
void WorldSession::continueNpcDialogue() {
    const auto& continuation = *dialogue.profile->continuation;
    const auto* target =
        continuation.yes ? (choice == StoryChoice::No ? &*continuation.no : &*continuation.yes) : &*continuation.next;
    if(!target) throw std::runtime_error("NPC dialogue continuation has no selected target");
    node = target->resolve(content.mapRegion(mapId));
    pendingEvent.reset();
    commands = 0;
    eventRunning = eventReady = true;
    savedCameraSpeed = uint8_t(camera.speed());
}
}
