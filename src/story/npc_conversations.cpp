#include "tt/world/session.hpp"

namespace tt {
void WorldSession::continueNpcDialogue() {
    const auto& continuation = *dialogue.profile->continuation;
    const auto* target = continuation.yes
                             ? (storyRuntime.choice == StoryChoice::No ? &*continuation.no : &*continuation.yes)
                             : &*continuation.next;
    if(!target) throw std::runtime_error("NPC dialogue continuation has no selected target");
    storyRuntime.node = target->resolve(content.mapRegion(mapId));
    storyRuntime.pendingEvent.reset();
    storyRuntime.commands = 0;
    storyRuntime.running = storyRuntime.ready = true;
    savedCameraSpeed = uint8_t(camera.speed());
}
}
