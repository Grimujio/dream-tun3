#pragma once
#include "tt/content/building_catalog.hpp"
#include "tt/world/terrain.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tt {

enum class BuildingAction : uint8_t { Open, Close, SetOpen, SetClosed, Toggle };
enum class BuildingTransition : uint8_t { None, Opening, Closing };

struct BuildingCommand {
    std::string building;
    std::string part;
    BuildingAction action = BuildingAction::Open;
};

enum class BuildingEventKind : uint8_t { PlaySound, TerrainChanged, TransitionStarted, TransitionFinished };

struct BuildingEvent {
    BuildingEventKind kind = BuildingEventKind::TerrainChanged;
    std::string building;
    std::string part;
    unsigned soundId = 0;
};

struct BuildingPartRuntime {
    BuildingPartState stable = BuildingPartState::Closed;
    BuildingTransition transition = BuildingTransition::None;
    uint16_t remainingTicks = 0;
};

class BuildingSystem {
public:
    explicit BuildingSystem(std::shared_ptr<const BuildingCatalog> catalog);

    void reset();
    const BuildingCatalog& catalog() const { return *catalog_; }

    // Validate against candidate state and commit atomically. Throws on invalid command without mutating state.
    std::vector<BuildingEvent> applyCommand(const BuildingCommand& command);
    std::vector<BuildingEvent> step();

    bool inTransition() const;
    BuildingPartState partState(const std::string& building, const std::string& part) const;
    BuildingPartRuntime partRuntime(const std::string& building, const std::string& part) const;
    bool matchesState(const std::string& building, const std::string& part, const std::string& stateName) const;

    // Derive terrain attributes and triggers from the single authoritative building state.
    void applyTerrain(unsigned map, unsigned visual, unsigned width, unsigned height,
                      std::vector<uint8_t>& attributes,
                      MapTriggers& triggers) const;

    // Derive read-only scenery draw commands {oamX, oamY, frame} for the current map.
    std::vector<std::array<int, 3>> sceneryCommands(unsigned map, unsigned visual,
                                                    uint16_t cameraX, uint16_t cameraY) const;

    // Derive overlay kind ("door" / "exit") if a triggered cell belongs to an overlay building part.
    std::optional<std::string> overlayForTrigger(unsigned map, unsigned visual, int cellX, int cellY) const;

    // Save only stable dynamic states; defaults, geometry, triggers and transition timers are never serialized.
    Json encode() const;
    void restore(const Json& state);

private:
    using PartKey = std::pair<std::string, std::string>;
    std::shared_ptr<const BuildingCatalog> catalog_;
    std::map<PartKey, BuildingPartRuntime> states_;

    static BuildingAction parseAction(const std::string& action);
    BuildingPartState effectiveVisualState(const BuildingPartRuntime& runtime) const;
};

BuildingAction parseBuildingAction(const std::string& action);

} // namespace tt
