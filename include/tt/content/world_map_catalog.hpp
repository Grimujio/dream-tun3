#pragma once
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

struct MapNpcActor {
    std::string name;
    unsigned graphic = 0;
    int x = 0, y = 0;
    uint8_t pose = 0;
    uint8_t facing = 0;
    std::string conversation;
    bool visible = false;
    std::string layout;
    std::string role;
    std::optional<std::array<int, 4>> roaming;
};

struct MapNpcScene {
    std::vector<MapNpcActor> actors;
};

struct MapTriggerDefinition {
    MapTriggerAction action = MapTriggerAction::Step;
    std::string node;
    uint16_t number = 0;
};

struct MapProgressRule {
    Condition when;
    unsigned cell = 0;
    uint8_t attribute = 0;
    std::optional<MapTriggerDefinition> trigger;
};

class WorldMapCatalog {
public:
    explicit WorldMapCatalog(const Content& content);

    const MapNpcScene& npcScene(uint16_t map) const;
    const std::vector<MapProgressRule>& progressRules(uint16_t map) const;
    const std::map<unsigned, MapTriggerDefinition>& sceneTriggers(uint16_t map, uint16_t visual) const;

private:
    std::map<uint16_t, MapNpcScene> npcScenes;
    std::map<uint16_t, std::vector<MapProgressRule>> progress;
    std::map<std::pair<uint16_t, uint16_t>, std::map<unsigned, MapTriggerDefinition>> sceneTriggerRows;
};
} // namespace tt
