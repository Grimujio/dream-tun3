#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace tt {

enum class BuildingPartKind : uint8_t { Gate, Door, Exit };
enum class BuildingPartState : uint8_t { Closed, Open };
enum class BuildingRenderMode : uint8_t { None, SceneryFrame, Overlay };
enum class BuildingTriggerMode : uint8_t { None, Step, Bump, Interact };
enum class BuildingTriggerState : uint8_t { Any, Open, Closed };

// Scene terrain bytes: a passable cell, a cell that opens on demand and a
// blocked cell. The values mirror the terrain classes the scene decoder reads.
inline constexpr uint8_t openTerrainAttribute = 0;
inline constexpr uint8_t conditionalTerrainAttribute = 80;
inline constexpr uint8_t blockedTerrainAttribute = 81;

struct BuildingAnchor {
    int x = 0;
    int y = 0;
    uint8_t pose = 0;
};

struct BuildingPartDef {
    unsigned numericId = 0;
    std::string name;
    BuildingPartKind kind = BuildingPartKind::Door;
    BuildingPartState defaultState = BuildingPartState::Closed;
    std::vector<std::array<int, 2>> cells;
    uint8_t closedAttribute = conditionalTerrainAttribute;
    uint8_t openAttribute = openTerrainAttribute;
    uint16_t transitionTicks = 0;
    BuildingTriggerMode triggerMode = BuildingTriggerMode::None;
    BuildingTriggerState triggerWhen = BuildingTriggerState::Any;
    std::string targetEvent;
    std::string targetScene;
    BuildingRenderMode renderMode = BuildingRenderMode::None;
    unsigned frame = 0;
    int offsetX = 0;
    int offsetY = 0;
    BuildingPartState visibleWhen = BuildingPartState::Closed;
    bool presentationOnly = false;
    std::string replacesSceneObject;
    std::string overlayKind;
    std::optional<unsigned> soundOpenId;
    std::optional<unsigned> soundCloseId;
};

struct BuildingInstanceDef {
    unsigned numericId = 0;
    std::string id;
    std::string prototype;
    unsigned prototypeId = 0;
    unsigned map = 0;
    std::vector<unsigned> visuals;
    int originX = 0;
    int originY = 0;
    int width = 0;
    int height = 0;
    std::map<std::string, BuildingAnchor> anchors;
    std::vector<BuildingPartDef> parts;

    bool matchesVisual(unsigned visual) const;
    const BuildingPartDef* part(const std::string& partName) const;
    const BuildingAnchor* anchor(const std::string& anchorName) const;
};

class BuildingCatalog {
public:
    explicit BuildingCatalog(const Content& content);
    BuildingCatalog() = default;

    bool empty() const { return instances_.empty(); }
    const std::vector<BuildingInstanceDef>& instances() const { return instances_; }
    const BuildingInstanceDef* instance(const std::string& id) const;
    const BuildingPartDef* part(const std::string& buildingId, const std::string& partName) const;
    const BuildingAnchor* anchor(const std::string& buildingId, const std::string& anchorName) const;
    bool replacesSceneObject(const std::string& name) const { return replacedSceneObjects_.count(name) != 0; }
    std::vector<const BuildingInstanceDef*> forMap(unsigned map, unsigned visual) const;

private:
    std::vector<BuildingInstanceDef> instances_;
    std::unordered_map<std::string, size_t> byId_;
    std::unordered_map<unsigned, std::vector<size_t>> byMap_;
    std::unordered_set<std::string> replacedSceneObjects_;
};

} // namespace tt
