#include "tt/world/map_progress.hpp"
#include "tt/story/campaign.hpp"
#include <stdexcept>
#include <variant>

namespace tt {
namespace {
MapTrigger trigger(const MapTriggerDefinition& definition) {
    MapTriggerKind kind = MapTriggerKind::Step;
    switch(definition.action) {
    case MapTriggerAction::Step: kind = MapTriggerKind::Step; break;
    case MapTriggerAction::Bump: kind = MapTriggerKind::Bump; break;
    case MapTriggerAction::Interact: kind = MapTriggerKind::Interact; break;
    }
    return { kind, { definition.node, definition.number } };
}
}

MapTriggers sceneTriggers(const WorldMapCatalog& catalog, unsigned map, unsigned visual, size_t cells) {
    if(map > 65535 || visual > 65535) throw std::runtime_error("Invalid compiled map trigger scene");
    MapTriggers targets;
    for(const auto& row : catalog.sceneTriggers(uint16_t(map), uint16_t(visual))) {
        if(row.first >= cells) throw std::runtime_error("Invalid compiled map trigger cell");
        targets.emplace(row.first, trigger(row.second));
    }
    return targets;
}

void applyMapProgress(const WorldMapCatalog& catalog, uint16_t mapId, const Campaign& progress,
                      std::vector<uint8_t>& attributes, MapTriggers& triggers) {
    if(attributes.empty())throw std::runtime_error("Map attributes are empty");
    for(const auto& rule : catalog.progressRules(mapId)) {
        bool enabled=false;
        if(const auto constant = std::get_if<ConstantCondition>(&rule.when->value))
            enabled = constant->value;
        else if(const auto flag = std::get_if<FlagCondition>(&rule.when->value))
            enabled = progress.mapFlag(flag->flag);
        else
            throw std::runtime_error("Unsupported map progress condition");
        if(enabled){
            if(rule.cell >= attributes.size()) throw std::runtime_error("Map progress cell out of range");
            if(!rule.trigger) {
                const auto existing = triggers.find(rule.cell);
                if(existing != triggers.end() && existing->second.target.number != 0) triggers.erase(existing);
            } else
                triggers.insert_or_assign(rule.cell, trigger(*rule.trigger));
            attributes[rule.cell] = rule.attribute;
        }
    }
}
}
