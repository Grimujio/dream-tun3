#include "tt/world/building_system.hpp"
#include "tt/render/pixel_ops.hpp"
#include <stdexcept>

namespace tt {
namespace {
MapTriggerKind toTriggerKind(BuildingTriggerMode mode) {
    switch(mode) {
    case BuildingTriggerMode::Step: return MapTriggerKind::Step;
    case BuildingTriggerMode::Bump: return MapTriggerKind::Bump;
    case BuildingTriggerMode::Interact: return MapTriggerKind::Interact;
    case BuildingTriggerMode::None: break;
    }
    throw std::runtime_error("Building part has no trigger mode");
}

const char* stateToString(BuildingPartState state) { return state == BuildingPartState::Open ? "open" : "closed"; }

BuildingPartState stringToState(const std::string& value) {
    if(value == "open") return BuildingPartState::Open;
    if(value == "closed") return BuildingPartState::Closed;
    throw std::runtime_error("Unknown building state: " + value);
}
} // namespace

BuildingAction parseBuildingAction(const std::string& action) {
    if(action == "open") return BuildingAction::Open;
    if(action == "close") return BuildingAction::Close;
    if(action == "set_open") return BuildingAction::SetOpen;
    if(action == "set_closed") return BuildingAction::SetClosed;
    if(action == "toggle") return BuildingAction::Toggle;
    throw std::runtime_error("Unknown building action: " + action);
}

BuildingSystem::BuildingSystem(std::shared_ptr<const BuildingCatalog> catalog)
    : catalog_(catalog ? std::move(catalog) : std::make_shared<BuildingCatalog>()) {
    reset();
}

void BuildingSystem::reset() {
    states_.clear();
    for(const auto& inst : catalog_->instances()) {
        for(const auto& part : inst.parts) {
            states_.emplace(PartKey{ inst.id, part.name },
                            BuildingPartRuntime{ part.defaultState, BuildingTransition::None, 0 });
        }
    }
}

std::vector<BuildingEvent> BuildingSystem::applyCommand(const BuildingCommand& command) {
    const auto* partDef = catalog_->part(command.building, command.part);
    if(!partDef) throw std::runtime_error("Unknown building part: " + command.building + "." + command.part);
    const PartKey key{ command.building, command.part };
    auto candidate = states_;
    auto& runtime = candidate.at(key);
    std::vector<BuildingEvent> events;

    if(command.action == BuildingAction::SetOpen || command.action == BuildingAction::SetClosed) {
        const auto target =
            command.action == BuildingAction::SetOpen ? BuildingPartState::Open : BuildingPartState::Closed;
        const bool changed = runtime.stable != target || runtime.transition != BuildingTransition::None;
        runtime.stable = target;
        runtime.transition = BuildingTransition::None;
        runtime.remainingTicks = 0;
        if(changed) events.push_back({ BuildingEventKind::TerrainChanged, command.building, command.part, 0 });
        states_ = std::move(candidate);
        return events;
    }

    const bool toggling = command.action == BuildingAction::Toggle;
    const bool opening =
        command.action == BuildingAction::Open || (toggling && runtime.stable == BuildingPartState::Closed);
    const auto target =
        toggling ? (runtime.stable == BuildingPartState::Open ? BuildingPartState::Closed : BuildingPartState::Open)
                 : (opening ? BuildingPartState::Open : BuildingPartState::Closed);
    if(runtime.transition != BuildingTransition::None) {
        throw std::runtime_error("Building part is already transitioning: " + command.building + "." + command.part);
    }
    if(runtime.stable == target) { return events; }
    const auto soundId = opening ? partDef->soundOpenId : partDef->soundCloseId;
    if(soundId) events.push_back({ BuildingEventKind::PlaySound, command.building, command.part, *soundId });

    if(partDef->transitionTicks == 0) {
        runtime.stable = target;
        runtime.transition = BuildingTransition::None;
        runtime.remainingTicks = 0;
        events.push_back({ BuildingEventKind::TerrainChanged, command.building, command.part, 0 });
    } else {
        // Commit visual transition immediately; final stable state & passability publish when ticks reach zero.
        runtime.transition = opening ? BuildingTransition::Opening : BuildingTransition::Closing;
        runtime.remainingTicks = partDef->transitionTicks;
        events.push_back({ BuildingEventKind::TransitionStarted, command.building, command.part, 0 });
        events.push_back({ BuildingEventKind::TerrainChanged, command.building, command.part, 0 });
    }
    states_ = std::move(candidate);
    return events;
}

std::vector<BuildingEvent> BuildingSystem::step() {
    std::vector<BuildingEvent> events;
    for(auto& entry : states_) {
        auto& runtime = entry.second;
        if(runtime.transition == BuildingTransition::None) continue;
        if(runtime.remainingTicks > 0) --runtime.remainingTicks;
        if(runtime.remainingTicks == 0) {
            runtime.stable =
                runtime.transition == BuildingTransition::Opening ? BuildingPartState::Open : BuildingPartState::Closed;
            runtime.transition = BuildingTransition::None;
            events.push_back({ BuildingEventKind::TerrainChanged, entry.first.first, entry.first.second, 0 });
            events.push_back({ BuildingEventKind::TransitionFinished, entry.first.first, entry.first.second, 0 });
        }
    }
    return events;
}

bool BuildingSystem::inTransition() const {
    for(const auto& entry : states_) {
        if(entry.second.transition != BuildingTransition::None) return true;
    }
    return false;
}

BuildingPartState BuildingSystem::partState(const std::string& building, const std::string& part) const {
    const auto found = states_.find(PartKey{ building, part });
    if(found == states_.end()) throw std::runtime_error("Unknown building part: " + building + "." + part);
    return found->second.stable;
}

BuildingPartRuntime BuildingSystem::partRuntime(const std::string& building, const std::string& part) const {
    const auto found = states_.find(PartKey{ building, part });
    if(found == states_.end()) throw std::runtime_error("Unknown building part: " + building + "." + part);
    return found->second;
}

bool BuildingSystem::matchesState(const std::string& building, const std::string& part,
                                  const std::string& stateName) const {
    return partState(building, part) == stringToState(stateName);
}

BuildingPartState BuildingSystem::effectiveVisualState(const BuildingPartRuntime& runtime) const {
    if(runtime.transition == BuildingTransition::Opening) return BuildingPartState::Open;
    if(runtime.transition == BuildingTransition::Closing) return BuildingPartState::Closed;
    return runtime.stable;
}

void BuildingSystem::applyTerrain(unsigned map, unsigned visual, unsigned width, unsigned height,
                                  std::vector<uint8_t>& attributes, MapTriggers& triggers) const {
    for(const auto* inst : catalog_->forMap(map, visual)) {
        for(const auto& part : inst->parts) {
            if(part.presentationOnly) continue;
            const auto& runtime = states_.at(PartKey{ inst->id, part.name });
            // During transitions, keep closed collision & suppress open-only triggers so movement never clips doors.
            const bool isOpen =
                runtime.transition == BuildingTransition::None && runtime.stable == BuildingPartState::Open;
            const uint8_t attr = isOpen ? part.openAttribute : part.closedAttribute;
            for(const auto& cell : part.cells) {
                const int gx = cell[0], gy = cell[1];
                if(gx < 0 || gy < 0 || unsigned(gx) >= width || unsigned(gy) >= height) continue;
                const unsigned index = unsigned(gy) * width + unsigned(gx);
                if(index < attributes.size()) attributes[index] = attr;
                triggers.erase(index);
                if(part.triggerMode != BuildingTriggerMode::None && !part.targetEvent.empty()) {
                    const bool enabled = part.triggerWhen == BuildingTriggerState::Any ||
                                         (part.triggerWhen == BuildingTriggerState::Open && isOpen) ||
                                         (part.triggerWhen == BuildingTriggerState::Closed && !isOpen);
                    if(enabled) {
                        triggers.emplace(index, MapTrigger{ toTriggerKind(part.triggerMode),
                                                            MapEventTarget{ part.targetEvent, 0 } });
                    }
                }
            }
        }
    }
}

std::vector<std::array<int, 3>> BuildingSystem::sceneryCommands(unsigned map, unsigned visual, uint16_t cameraX,
                                                                uint16_t cameraY) const {
    std::vector<std::array<int, 3>> result;
    auto signedWord = [](uint16_t value) { return value < 32768 ? int(value) : int(value) - 65536; };
    for(const auto* inst : catalog_->forMap(map, visual)) {
        for(const auto& part : inst->parts) {
            if(part.renderMode != BuildingRenderMode::SceneryFrame) continue;
            const auto& runtime = states_.at(PartKey{ inst->id, part.name });
            if(effectiveVisualState(runtime) != part.visibleWhen) continue;
            const unsigned worldX = unsigned(inst->originX * 32 + part.offsetX);
            const unsigned worldY = unsigned(inst->originY * 32 + part.offsetY);
            const auto toScreen = [&](unsigned world, uint16_t camera) {
                return signedWord(uint16_t(world - camera + oamOrigin));
            };
            const int x = toScreen(worldX, cameraX);
            const int y = toScreen(worldY, cameraY);
            if(x < 64 || y < 64 || x > 448 || y > 368) continue;
            result.push_back({ x, y, int(part.frame) });
        }
    }
    return result;
}

std::optional<std::string> BuildingSystem::overlayForTrigger(unsigned map, unsigned visual, int cellX,
                                                             int cellY) const {
    for(const auto* inst : catalog_->forMap(map, visual)) {
        for(const auto& part : inst->parts) {
            if(part.renderMode != BuildingRenderMode::Overlay) continue;
            for(const auto& cell : part.cells) {
                if(cell[0] == cellX && cell[1] == cellY) return part.overlayKind;
            }
        }
    }
    return std::nullopt;
}

Json BuildingSystem::encode() const {
    Json result = Json::object();
    for(const auto& entry : states_) {
        const auto* partDef = catalog_->part(entry.first.first, entry.first.second);
        if(!partDef) continue;
        if(entry.second.stable != partDef->defaultState) {
            result[entry.first.first][entry.first.second] = stateToString(entry.second.stable);
        }
    }
    return result;
}

void BuildingSystem::restore(const Json& state) {
    if(!state.is_object()) throw std::runtime_error("Invalid saved building states");
    auto candidate = states_;
    // Reset to defaults first so omitted keys inherit catalog defaults cleanly.
    for(const auto& inst : catalog_->instances()) {
        for(const auto& part : inst.parts) {
            candidate[PartKey{ inst.id, part.name }] =
                BuildingPartRuntime{ part.defaultState, BuildingTransition::None, 0 };
        }
    }
    for(const auto& bRow : state.items()) {
        const auto* inst = catalog_->instance(bRow.key());
        if(!inst) throw std::runtime_error("Unknown building in save: " + bRow.key());
        if(!bRow.value().is_object()) throw std::runtime_error("Invalid building part table in save: " + bRow.key());
        for(const auto& pRow : bRow.value().items()) {
            if(!inst->part(pRow.key()))
                throw std::runtime_error("Unknown building part in save: " + bRow.key() + "." + pRow.key());
            const auto restoredState = stringToState(pRow.value().get<std::string>());
            candidate[PartKey{ bRow.key(), pRow.key() }] =
                BuildingPartRuntime{ restoredState, BuildingTransition::None, 0 };
        }
    }
    states_ = std::move(candidate);
}

} // namespace tt
