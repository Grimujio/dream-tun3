#include "tt/content/world_map_catalog.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/scene.hpp"
#include <cctype>
#include <limits>
#include <set>
#include <stdexcept>
#include <variant>

namespace tt {
namespace {
[[noreturn]] void invalid(const std::string& location, const std::string& message) {
    throw std::runtime_error(location + ": " + message);
}

const std::string& text(const Json& value, const std::string& location) {
    if(!value.is_string()) invalid(location, "expected a string");
    return value.get_ref<const std::string&>();
}

unsigned number(const Json& value, const std::string& location, unsigned maximum = 0xffffffffu) {
    static_cast<void>(location);
    return unsigned(json_checks::bounded(value, maximum));
}

void fields(const Json& value, const std::set<std::string>& required, const std::set<std::string>& optional = {},
            const std::string& location = {}) {
    if(!value.is_object()) invalid(location, "expected an object");
    for(const auto& field : required)
        if(!value.contains(field)) invalid(location, "missing field " + field);
    for(const auto& field : value.items())
        if(!required.count(field.key()) && !optional.count(field.key()))
            invalid(location, "unknown field " + field.key());
}

unsigned decimalKey(const std::string& key, unsigned maximum, const std::string& location) {
    if(key.empty() || key.size() > 5 || (key.size() > 1 && key.front() == '0'))
        invalid(location, "invalid decimal key");
    unsigned value = 0;
    for(const auto digit : key) {
        if(digit < '0' || digit > '9') invalid(location, "invalid decimal key");
        value = value * 10 + unsigned(digit - '0');
    }
    if(value > maximum) invalid(location, "decimal key out of range");
    return value;
}

MapTriggerDefinition trigger(const Json& value, const std::string& location) {
    fields(value, { "on", "target" }, {}, location);
    const auto on = text(value.at("on"), location + ".on");
    MapTriggerDefinition result;
    if(on == "step") result.action = MapTriggerAction::Step;
    else if(on == "bump") result.action = MapTriggerAction::Bump;
    else if(on == "interact") result.action = MapTriggerAction::Interact;
    else invalid(location + ".on", "unknown map trigger operation");
    result.node = text(value.at("target"), location + ".target");
    if(result.node.empty()) invalid(location + ".target", "empty map trigger target");
    return result;
}
} // namespace

WorldMapCatalog::WorldMapCatalog(const Content& content) {
    const ResourceBundle resources(content);
    const auto progressDocument = resources.jsonDocument("map_progress.json");
    const auto triggerDocument = resources.jsonDocument("map_triggers.json");
    if(progressDocument->at("schema") != 3 || triggerDocument->at("schema") != 2)
        invalid("world map resources", "unsupported schema");

    for(const auto& entry : progressDocument->at("maps").items()) {
        const auto map = uint16_t(decimalKey(entry.key(), std::numeric_limits<uint16_t>::max(), "map_progress/maps"));
        if(!entry.value().is_array()) invalid("map_progress/maps", "expected an array");
        if(entry.value().size() > Scene::maxPassageCells) invalid("map_progress/maps", "too many progress rules");
        std::vector<MapProgressRule> rules;
        rules.reserve(entry.value().size());
        for(const auto& row : entry.value()) {
            fields(row, { "when", "cell", "passage" }, { "trigger" }, "map_progress/" + entry.key());
            MapProgressRule rule;
            rule.when = decodeCondition(row.at("when"), "map_progress/" + entry.key() + "/when");
            if(!rule.when ||
               (!std::holds_alternative<ConstantCondition>(rule.when->value) &&
                !std::holds_alternative<FlagCondition>(rule.when->value)))
                invalid("map_progress/when", "unsupported map progress condition");
            rule.cell = number(row.at("cell"), "map_progress/cell", Scene::maxPassageCells - 1);
            rule.passage = parsePassage(text(row.at("passage"), "map_progress/passage"));
            if(row.contains("trigger")) rule.trigger = trigger(row.at("trigger"), "map_progress/trigger");
            rules.push_back(std::move(rule));
        }
        if(!rules.empty()) progress.emplace(map, std::move(rules));
    }

    const auto& triggerScenes = triggerDocument->at("scenes");
    if(!triggerScenes.is_object()) invalid("map_triggers/scenes", "expected an object");
    for(const auto& entry : triggerScenes.items()) {
        const auto& key = entry.key();
        if(key.size() != 9 || key[4] != '_') invalid("map_triggers/scenes", "invalid scene identity");
        const auto hex = [&](size_t at) {
            unsigned value = 0;
            for(size_t index = at; index < at + 4; ++index) {
                const auto digit = static_cast<unsigned char>(key[index]);
                if(!std::isdigit(digit) && !(digit >= 'A' && digit <= 'F'))
                    invalid("map_triggers/scenes", "noncanonical scene identity");
                value = value * 16 + (digit <= '9' ? unsigned(digit - '0') : unsigned(digit - 'A' + 10));
            }
            return value;
        };
        if(!entry.value().is_object()) invalid("map_triggers/scenes", "expected a trigger table");
        std::map<unsigned, MapTriggerDefinition> rows;
        for(const auto& row : entry.value().items()) {
            const auto cell = decimalKey(row.key(), Scene::maxPassageCells - 1, "map_triggers/scenes/" + key);
            rows.emplace(cell, trigger(row.value(), "map_triggers/scenes/" + key));
        }
        sceneTriggerRows.emplace(std::pair<uint16_t, uint16_t>{ uint16_t(hex(0)), uint16_t(hex(5)) },
                                 std::move(rows));
    }
}

const std::vector<MapProgressRule>& WorldMapCatalog::progressRules(uint16_t map) const {
    static const std::vector<MapProgressRule> empty;
    const auto found = progress.find(map);
    return found == progress.end() ? empty : found->second;
}

const std::map<unsigned, MapTriggerDefinition>& WorldMapCatalog::sceneTriggers(uint16_t map, uint16_t visual) const {
    static const std::map<unsigned, MapTriggerDefinition> empty;
    const auto found = sceneTriggerRows.find({ map, visual });
    return found == sceneTriggerRows.end() ? empty : found->second;
}
} // namespace tt
