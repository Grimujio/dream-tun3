#include "tt/content/building_catalog.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
using json_checks::bounded;

BuildingPartKind parseKind(const std::string& value) {
    if(value == "gate") return BuildingPartKind::Gate;
    if(value == "door") return BuildingPartKind::Door;
    if(value == "exit") return BuildingPartKind::Exit;
    throw std::runtime_error("Unknown building part kind: " + value);
}

BuildingPartState parseState(const std::string& value) {
    if(value == "closed") return BuildingPartState::Closed;
    if(value == "open") return BuildingPartState::Open;
    throw std::runtime_error("Unknown building part state: " + value);
}

BuildingRenderMode parseRenderMode(const std::string& value) {
    if(value == "none") return BuildingRenderMode::None;
    if(value == "scenery_frame") return BuildingRenderMode::SceneryFrame;
    if(value == "overlay") return BuildingRenderMode::Overlay;
    throw std::runtime_error("Unknown building render mode: " + value);
}

BuildingTriggerMode parseTriggerMode(const std::string& value) {
    if(value == "step") return BuildingTriggerMode::Step;
    if(value == "bump") return BuildingTriggerMode::Bump;
    if(value == "interact") return BuildingTriggerMode::Interact;
    throw std::runtime_error("Unknown building trigger mode: " + value);
}

BuildingTriggerState parseTriggerState(const std::string& value) {
    if(value == "any") return BuildingTriggerState::Any;
    if(value == "open") return BuildingTriggerState::Open;
    if(value == "closed") return BuildingTriggerState::Closed;
    throw std::runtime_error("Unknown building trigger state: " + value);
}
} // namespace

bool BuildingInstanceDef::matchesVisual(unsigned visual) const {
    return visuals.empty() || std::find(visuals.begin(), visuals.end(), visual) != visuals.end();
}

const BuildingPartDef* BuildingInstanceDef::part(const std::string& partName) const {
    const auto found =
        std::find_if(parts.begin(), parts.end(), [&](const BuildingPartDef& p) { return p.name == partName; });
    return found == parts.end() ? nullptr : &*found;
}

const BuildingAnchor* BuildingInstanceDef::anchor(const std::string& anchorName) const {
    const auto found = anchors.find(anchorName);
    return found == anchors.end() ? nullptr : &found->second;
}

BuildingCatalog::BuildingCatalog(const Content& content) {
    const ResourceBundle resources(content);
    if(!resources.contains("buildings.json")) return;
    const auto doc = resources.jsonDocument("buildings.json");
    if(doc->at("schema") != 1) throw std::runtime_error("Unsupported buildings catalog schema");
    for(const auto& row : doc->at("instances")) {
        BuildingInstanceDef inst;
        inst.numericId = unsigned(bounded(row.at("numeric_id"), 65535));
        inst.id = row.at("id").get<std::string>();
        inst.prototype = row.at("prototype").get<std::string>();
        inst.prototypeId = unsigned(bounded(row.at("prototype_id"), 65535));
        inst.map = unsigned(bounded(row.at("map"), 65535));
        for(const auto& v : row.at("visuals")) inst.visuals.push_back(unsigned(bounded(v, 65535)));
        inst.originX = row.at("origin").at(0).get<int>();
        inst.originY = row.at("origin").at(1).get<int>();
        inst.width = row.at("size").at(0).get<int>();
        inst.height = row.at("size").at(1).get<int>();
        for(const auto& entry : row.at("anchors").items()) {
            const auto& pos = entry.value();
            inst.anchors.emplace(entry.key(), BuildingAnchor{ pos.at(0).get<int>(), pos.at(1).get<int>(),
                                                              uint8_t(bounded(pos.at(2), 16)) });
        }
        for(const auto& p : row.at("parts")) {
            BuildingPartDef part;
            part.numericId = unsigned(bounded(p.at("numeric_id"), 65535));
            part.name = p.at("name").get<std::string>();
            part.kind = parseKind(p.at("kind").get<std::string>());
            part.defaultState = parseState(p.at("default_state").get<std::string>());
            for(const auto& c : p.at("cells")) part.cells.push_back({ c.at(0).get<int>(), c.at(1).get<int>() });
            part.closedPassage = parsePassage(p.at("closed_passage").get<std::string>());
            part.openPassage = parsePassage(p.at("open_passage").get<std::string>());
            part.transitionTicks = uint16_t(bounded(p.at("transition_ticks"), 600));
            if(p.contains("trigger") && !p.at("trigger").is_null()) {
                const auto& trig = p.at("trigger");
                part.triggerMode = parseTriggerMode(trig.at("on").get<std::string>());
                part.triggerWhen = parseTriggerState(trig.at("when_state").get<std::string>());
            }
            part.targetEvent = p.value("target", std::string());
            part.targetScene = p.value("target_scene", std::string());
            const auto& vis = p.at("visual");
            part.renderMode = parseRenderMode(vis.at("render_mode").get<std::string>());
            if(part.renderMode == BuildingRenderMode::SceneryFrame) {
                part.frame = unsigned(bounded(vis.at("frame"), 65535));
                part.offsetX = vis.at("offset").at(0).get<int>();
                part.offsetY = vis.at("offset").at(1).get<int>();
                part.visibleWhen = parseState(vis.value("visible_when", std::string("closed")));
            } else if(part.renderMode == BuildingRenderMode::Overlay) {
                part.overlayKind = parseOverlayKind(vis.at("overlay").get<std::string>());
                if(!part.overlayKind) throw std::runtime_error("Building part overlay kind is unknown");
            }
            part.presentationOnly = vis.value("presentation_only", false);
            part.replacesSceneObject = vis.value("replaces_object", std::string());
            if(!part.replacesSceneObject.empty() && !replacedSceneObjects_.insert(part.replacesSceneObject).second)
                throw std::runtime_error("Building part replaces a scene object twice");
            if(vis.contains("sound_open_id")) part.soundOpenId = unsigned(bounded(vis.at("sound_open_id"), 65535));
            if(vis.contains("sound_close_id")) part.soundCloseId = unsigned(bounded(vis.at("sound_close_id"), 65535));
            inst.parts.push_back(std::move(part));
        }
        const size_t index = instances_.size();
        if(!byId_.emplace(inst.id, index).second)
            throw std::runtime_error("Duplicate building instance id in catalog: " + inst.id);
        byMap_[inst.map].push_back(index);
        instances_.push_back(std::move(inst));
    }
}

const BuildingInstanceDef* BuildingCatalog::instance(const std::string& id) const {
    const auto found = byId_.find(id);
    return found == byId_.end() ? nullptr : &instances_[found->second];
}

const BuildingPartDef* BuildingCatalog::part(const std::string& buildingId, const std::string& partName) const {
    const auto* inst = instance(buildingId);
    return inst ? inst->part(partName) : nullptr;
}

const BuildingAnchor* BuildingCatalog::anchor(const std::string& buildingId, const std::string& anchorName) const {
    const auto* inst = instance(buildingId);
    return inst ? inst->anchor(anchorName) : nullptr;
}

std::vector<const BuildingInstanceDef*> BuildingCatalog::forMap(unsigned map, unsigned visual) const {
    std::vector<const BuildingInstanceDef*> result;
    const auto found = byMap_.find(map);
    if(found == byMap_.end()) return result;
    for(const size_t idx : found->second) {
        if(instances_[idx].matchesVisual(visual)) result.push_back(&instances_[idx]);
    }
    return result;
}

} // namespace tt
