#include "tt/content/world_map_catalog.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <cctype>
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

int signedNumber(const Json& value, const std::string& location, int minimum, int maximum) {
    if(!value.is_number_integer()) invalid(location, "expected an integer");
    const auto result = value.get<int64_t>();
    if(result < minimum || result > maximum) invalid(location, "number outside range");
    return int(result);
}

bool boolean(const Json& value, const std::string& location) {
    if(!value.is_boolean()) invalid(location, "expected a boolean");
    return value.get<bool>();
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

uint16_t mapIdentity(const std::string& key, const std::string& location) {
    if(key.empty() || key.size() > 5) invalid(location, "invalid map identity");
    const auto value = std::stoul(key);
    if(std::to_string(value) != key || value > 65535) invalid(location, "noncanonical map identity");
    return uint16_t(value);
}

MapTriggerDefinition trigger(const Json& value, const std::string& location) {
    fields(value, { "on", "target", "number" }, {}, location);
    const auto on = text(value.at("on"), location + ".on");
    MapTriggerDefinition result;
    if(on == "step") result.action = MapTriggerAction::Step;
    else if(on == "bump") result.action = MapTriggerAction::Bump;
    else if(on == "interact") result.action = MapTriggerAction::Interact;
    else invalid(location + ".on", "unknown map trigger operation");
    result.node = text(value.at("target"), location + ".target");
    if(result.node.empty()) invalid(location + ".target", "empty map trigger target");
    result.number = uint16_t(number(value.at("number"), location + ".number", 65535));
    return result;
}
} // namespace

WorldMapCatalog::WorldMapCatalog(const Content& content) {
    const ResourceBundle resources(content);
    const auto npcSceneDocument = resources.jsonDocument("npc_scenes.json");
    const auto progressDocument = resources.jsonDocument("map_progress.json");
    const auto triggerDocument = resources.jsonDocument("map_triggers.json");
    if(npcSceneDocument->at("schema") != 2 || progressDocument->at("schema") != 2 ||
       triggerDocument->at("schema") != 1)
        invalid("world map resources", "unsupported schema");

    for(const auto& entry : npcSceneDocument->at("maps").items()) {
        const auto map = mapIdentity(entry.key(), "npc_scenes/maps");
        fields(entry.value(), { "actors" }, {}, "npc_scenes/" + entry.key());
        const auto& actors = entry.value().at("actors");
        if(!actors.is_array()) invalid("npc_scenes/actors", "expected an array");
        MapNpcScene scene;
        std::set<std::string> names;
        for(const auto& row : actors) {
            fields(row, { "name", "graphic", "position", "facing", "conversation", "visible", "layout" },
                   { "role", "roaming" }, "npc_scenes/actor");
            MapNpcActor actor;
            actor.name = text(row.at("name"), "npc_scenes/name");
            if(actor.name.empty() || !names.insert(actor.name).second) invalid("npc_scenes/name", "duplicate NPC name");
            actor.graphic = number(row.at("graphic"), "npc_scenes/graphic", 65535);
            const auto& at = row.at("position");
            if(!at.is_array() || at.size() != 3) invalid("npc_scenes/position", "expected x, y and pose");
            actor.x = signedNumber(at.at(0), "npc_scenes/position.x", -1048576, 1048576);
            actor.y = signedNumber(at.at(1), "npc_scenes/position.y", -1048576, 1048576);
            actor.pose = uint8_t(number(at.at(2), "npc_scenes/pose", 16));
            actor.facing = uint8_t(number(row.at("facing"), "npc_scenes/facing", 255));
            actor.conversation = text(row.at("conversation"), "npc_scenes/conversation");
            actor.visible = boolean(row.at("visible"), "npc_scenes/visible");
            actor.layout = text(row.at("layout"), "npc_scenes/layout");
            if(row.contains("role")) actor.role = text(row.at("role"), "npc_scenes/role");
            if(row.contains("roaming")) {
                fields(row.at("roaming"), { "area" }, {}, "npc_scenes/roaming");
                const auto& area = row.at("roaming").at("area");
                if(!area.is_array() || area.size() != 4) invalid("npc_scenes/roaming", "expected an area");
                actor.roaming = std::array<int, 4>{
                    signedNumber(area.at(0), "npc_scenes/roaming", -1048576, 1048576),
                    signedNumber(area.at(1), "npc_scenes/roaming", -1048576, 1048576),
                    signedNumber(area.at(2), "npc_scenes/roaming", -1048576, 1048576),
                    signedNumber(area.at(3), "npc_scenes/roaming", -1048576, 1048576),
                };
            }
            scene.actors.push_back(std::move(actor));
        }
        npcScenes.emplace(map, std::move(scene));
    }

    for(const auto& entry : progressDocument->at("maps").items()) {
        const auto map = mapIdentity(entry.key(), "map_progress/maps");
        if(!entry.value().is_array()) invalid("map_progress/maps", "expected an array");
        std::vector<MapProgressRule> rules;
        rules.reserve(entry.value().size());
        for(const auto& row : entry.value()) {
            fields(row, { "when", "cell", "attribute" }, { "trigger" }, "map_progress/" + entry.key());
            MapProgressRule rule;
            rule.when = decodeCondition(row.at("when"), "map_progress/" + entry.key() + "/when");
            if(!rule.when ||
               (!std::holds_alternative<ConstantCondition>(rule.when->value) &&
                !std::holds_alternative<FlagCondition>(rule.when->value)))
                invalid("map_progress/when", "unsupported map progress condition");
            rule.cell = number(row.at("cell"), "map_progress/cell");
            rule.attribute = uint8_t(number(row.at("attribute"), "map_progress/attribute", 255));
            rules.push_back(std::move(rule));
        }
        progress.emplace(map, std::move(rules));
    }

    const auto& triggerProgress = triggerDocument->at("progress");
    if(!triggerProgress.is_object()) invalid("map_triggers/progress", "expected an object");
    for(const auto& entry : triggerProgress.items()) {
        const auto map = mapIdentity(entry.key(), "map_triggers/progress");
        const auto found = progress.find(map);
        if(found == progress.end()) invalid("map_triggers/progress", "trigger changes without map progress rules");
        if(!entry.value().is_array() || entry.value().size() != found->second.size())
            invalid("map_triggers/progress", "map progress trigger table mismatch");
        for(size_t index = 0; index < entry.value().size(); ++index) {
            const auto& change = entry.value().at(index);
            if(change.is_null()) continue;
            found->second[index].trigger = trigger(change, "map_triggers/progress/" + entry.key() + "/" +
                                                               std::to_string(index));
        }
    }
    for(const auto& entry : progress)
        if(!triggerProgress.contains(std::to_string(entry.first)))
            invalid("map_triggers/progress", "missing map progress trigger table");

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
            if(row.key().empty()) invalid("map_triggers/scenes", "invalid trigger cell");
            const auto cell = std::stoul(row.key());
            if(std::to_string(cell) != row.key()) invalid("map_triggers/scenes", "noncanonical trigger cell");
            rows.emplace(unsigned(cell), trigger(row.value(), "map_triggers/scenes/" + key));
        }
        sceneTriggerRows.emplace(std::pair<uint16_t, uint16_t>{ uint16_t(hex(0)), uint16_t(hex(5)) },
                                 std::move(rows));
    }
}

const MapNpcScene& WorldMapCatalog::npcScene(uint16_t map) const {
    const auto found = npcScenes.find(map);
    if(found == npcScenes.end()) throw std::runtime_error("Missing NPC map: " + std::to_string(map));
    return found->second;
}

const std::vector<MapProgressRule>& WorldMapCatalog::progressRules(uint16_t map) const {
    const auto found = progress.find(map);
    if(found == progress.end()) throw std::runtime_error("Missing map progress declaration: " + std::to_string(map));
    return found->second;
}

const std::map<unsigned, MapTriggerDefinition>& WorldMapCatalog::sceneTriggers(uint16_t map, uint16_t visual) const {
    const auto found = sceneTriggerRows.find({ map, visual });
    if(found == sceneTriggerRows.end()) throw std::runtime_error("Invalid compiled map trigger table");
    return found->second;
}
} // namespace tt
