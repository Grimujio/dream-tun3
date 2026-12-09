#pragma once
#include "tt/content/passage.hpp"
#include "tt/content/story_catalog.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tt {
struct Content;

enum class MapTriggerAction : uint8_t { Step, Bump, Interact };

struct MapTriggerDefinition {
    MapTriggerAction action = MapTriggerAction::Step;
    std::string node;
};

struct MapProgressRule {
    Condition when;
    unsigned cell = 0;
    Passage passage = Passage::Blocked;
    std::optional<MapTriggerDefinition> trigger;
};

class WorldMapCatalog {
public:
    explicit WorldMapCatalog(const Content& content);

    const std::vector<MapProgressRule>& progressRules(uint16_t map) const;
    const std::map<unsigned, MapTriggerDefinition>& sceneTriggers(uint16_t map, uint16_t visual) const;

private:
    std::map<uint16_t, std::vector<MapProgressRule>> progress;
    std::map<std::pair<uint16_t, uint16_t>, std::map<unsigned, MapTriggerDefinition>> sceneTriggerRows;
};
} // namespace tt
