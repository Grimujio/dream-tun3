#include "tt/story/story_runtime.hpp"

namespace tt {
void StoryRuntime::reset() {
    node.clear();
    lastOperation.clear();
    pendingEvent.reset();
    delay = 0;
    commands = 0;
    lastEvent.clear();
    choice = Choice::None;
    running = false;
    ready = true;
}

void StoryRuntime::start(const MapEventTarget& target) {
    node = target.node;
    lastEvent = node;
    commands = 0;
    running = ready = true;
}

void StoryRuntime::finish() {
    running = false;
    pendingEvent.reset();
}

void StoryRuntime::wait(unsigned ticks) {
    delay = uint16_t(ticks);
    ready = false;
}

bool StoryRuntime::tick() {
    if(!delay) return false;
    if(--delay) return false;
    ready = true;
    return true;
}
} // namespace tt
