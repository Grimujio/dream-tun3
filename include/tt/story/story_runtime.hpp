#pragma once
#include "tt/world/terrain.hpp"
#include <cstdint>
#include <optional>
#include <string>

namespace tt {
// Mutable story cursor and wait state. Instructions are still dispatched by the
// owning world session; this type only owns the lifecycle facts.
struct StoryRuntime {
    enum class Choice : uint8_t { None, Yes, No };

    std::string node;
    std::string lastOperation;
    std::optional<MapEventTarget> pendingEvent;
    uint16_t delay = 0;
    uint32_t commands = 0;
    unsigned lastEvent = 0;
    Choice choice = Choice::None;
    bool running = false;
    bool ready = true;

    void reset();
    void start(const MapEventTarget& target);
    void startNode(std::string next);
    void finish();
    void wait(unsigned ticks);
    bool tick();
    void countCommand() { ++commands; }
};
} // namespace tt
