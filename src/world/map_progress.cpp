#include "tt/world/map_progress.hpp"
#include "tt/render/scene.hpp"
#include "tt/story/campaign.hpp"
#include <limits>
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
    return { kind, { definition.node, 0 }, MapTriggerSource::Scene };
}
}

MapTriggers sceneTriggers(const WorldMapCatalog& catalog, unsigned map, unsigned visual, size_t cells) {
    if(map > std::numeric_limits<uint16_t>::max() || visual > std::numeric_limits<uint16_t>::max() || !cells ||
       cells > Scene::maxPassageCells)
        throw std::runtime_error("Invalid compiled map trigger scene");
    MapTriggers targets;
    for(const auto& row : catalog.sceneTriggers(uint16_t(map), uint16_t(visual))) {
        if(row.first >= cells) throw std::runtime_error("Invalid compiled map trigger cell");
        targets.emplace(row.first, trigger(row.second));
    }
    return targets;
}

void applyMapProgress(const WorldMapCatalog& catalog, uint16_t mapId, const Campaign& progress,
                      std::vector<Passage>& passage, MapTriggers& triggers) {
    if(passage.empty() || passage.size() > Scene::maxPassageCells) throw std::runtime_error("Invalid map passage size");
    for(const auto& rule : catalog.progressRules(mapId)) {
        if(rule.cell >= passage.size()) throw std::runtime_error("Map progress cell out of range");
        bool enabled=false;
        if(const auto constant = std::get_if<ConstantCondition>(&rule.when->value))
            enabled = constant->value;
        else if(const auto flag = std::get_if<FlagCondition>(&rule.when->value))
            enabled = progress.mapFlag(flag->flag);
        else
            throw std::runtime_error("Unsupported map progress condition");
        if(enabled){
            if(!rule.trigger)
                triggers.erase(rule.cell);
            else {
                auto value = trigger(*rule.trigger);
                value.source = MapTriggerSource::Progress;
                triggers.insert_or_assign(rule.cell, value);
            }
            passage[rule.cell] = rule.passage;
        }
    }
}
}
