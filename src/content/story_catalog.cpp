#include "story_catalog_internal.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
using namespace story_decode;
using namespace std::string_literals;
std::string StoryContinuationTarget::resolve(unsigned region) const {
    if(node) return *node;
    const auto found = regions.find(region);
    if(found == regions.end())
        throw std::runtime_error("Dialogue continuation has no target for map region " + std::to_string(region));
    return found->second;
}

StoryCatalog::StoryCatalog(const Content& content) {
    const ResourceBundle resources(content);
    const auto packedJson = [&](const char* name) {
        const auto raw = resources.byteData(name);
        return std::make_shared<const Json>(Json::parse(decompressResource(*raw)));
    };
    const auto events = packedJson("events.json");
    const auto npcDialogues = packedJson("npc_dialogues.json");
    const auto npcScenes = resources.jsonDocument("npc_scenes.json");
    const auto progressFlags = resources.jsonDocument("progress_flags.json");

    if(events->at("schema") != 6) invalid("events.json", "unsupported event schema");
    if(npcDialogues->at("schema") != 3 || npcScenes->at("schema") != 3 || progressFlags->at("schema") != 1)
        invalid("story resources", "unsupported NPC/progress flag schema");

    const auto& roleRows = events->at("party_roles");
    if(!roleRows.is_array() || roleRows.empty()) invalid("events.json/party_roles", "expected a nonempty array");
    for(const auto& row : roleRows) partyRoleNames.push_back(text(row, "party_roles"));
    for(const auto& row : events->at("roles")) roleNames.push_back(text(row, "roles"));
    for(const auto& row : events->at("following_roles")) followingRoleNames.push_back(text(row, "following_roles"));
    for(const auto& row : events->at("retained_party_members"))
        retainedMembers.push_back(number(row, "retained_party_members"));
    const auto& fallingRows = events->at("falling_effect_delays");
    if(!fallingRows.is_array() || fallingRows.size() != 25)
        invalid("events.json/falling_effect_delays", "expected 25 delays");
    for(const auto& row : fallingRows) fallingDelays.push_back(uint8_t(number(row, "falling_effect_delays", 60)));

    for(const auto& row : events->at("map_regions").items()) {
        if(row.key().empty() || row.key().size() > 5) invalid("map_regions", "invalid map identity");
        const auto map = std::stoul(row.key());
        if(std::to_string(map) != row.key() || map > 65535) invalid("map_regions", "noncanonical map identity");
        regions.emplace(uint16_t(map), uint16_t(number(row.value(), "map_regions", 65535)));
    }
    for(const auto& row : events->at("map_music").items()) {
        const auto map = std::stoul(row.key());
        if(std::to_string(map) != row.key() || map > 65535) invalid("map_music", "noncanonical map identity");
        music.emplace(uint16_t(map), number(row.value(), "map_music"));
    }

    const auto& entriesValue = events->at("entries");
    if(!entriesValue.is_object() || entriesValue.empty()) invalid("events.json/entries", "expected an object");
    for(const auto& region : entriesValue.items()) {
        const auto regionId = std::stoul(region.key());
        if(std::to_string(regionId) != region.key() || regionId > 65535) invalid("entries", "invalid region identity");
        if(!region.value().is_object()) invalid("entries", "region entries must be an object");
        for(const auto& entry : region.value().items()) {
            const auto event = std::stoul(entry.key());
            if(std::to_string(event) != entry.key() || event > 0xffffffffu)
                invalid("entries", "invalid event identity");
            const auto node = text(entry.value(), "entries");
            if(!entries[uint16_t(regionId)].emplace(unsigned(event), node).second)
                invalid("entries", "duplicate entrance");
            reverseEntries.emplace(node, std::pair<uint16_t, unsigned>{ uint16_t(regionId), unsigned(event) });
        }
    }

    const auto& nodeValue = events->at("nodes");
    if(!nodeValue.is_object() || nodeValue.empty()) invalid("events.json/nodes", "expected an object");
    for(const auto& row : nodeValue.items()) nodes.emplace(row.key(), instruction(row.value(), "nodes/" + row.key()));

    for(const auto& entry : events->at("dialogues").items()) {
        if(!entry.value().is_object()) invalid("dialogues", "dialogue must be an object");
        dialogues.emplace(entry.key(), decodeDialogue(entry.value(), "dialogues/" + entry.key()));
    }
    for(const auto& entry : npcDialogues->at("groups").items()) {
        const auto& source = entry.value();
        fields(source, { "order", "profiles" }, {}, "npc_dialogues/" + entry.key());
        NpcDialogueGroup group;
        for(const auto& stage : source.at("order")) group.order.push_back(text(stage, "npc_dialogues/order"));
        for(const auto& profile : source.at("profiles").items())
            group.profiles.emplace(
                profile.key(), decodeDialogue(profile.value(), "npc_dialogues/" + entry.key() + "/" + profile.key()));
        if(group.profiles.empty() || group.order.empty()) invalid("npc_dialogues", "empty NPC dialogue group");
        for(const auto& stage : group.order)
            if(!group.profiles.count(stage)) invalid("npc_dialogues", "NPC dialogue order names an unknown profile");
        npcGroups.emplace(entry.key(), std::move(group));
    }
    for(const auto& entry : npcScenes->at("maps").items()) {
        const auto map = std::stoul(entry.key());
        if(std::to_string(map) != entry.key() || map > 65535) invalid("npc_scenes", "invalid map identity");
        const auto& actors = entry.value().at("actors");
        if(!actors.is_array()) invalid("npc_scenes", "actors must be an array");
        auto& result = npcMaps[uint16_t(map)];
        for(const auto& row : actors) {
            fields(row, { "name", "graphic", "position", "facing", "conversation", "visible", "layout" },
                   { "role", "roaming", "frame", "pose", "heading" }, "npc_scenes/actor");
            NpcSceneActor actor;
            actor.name = text(row.at("name"), "npc_scenes/name");
            actor.graphic = number(row.at("graphic"), "npc_scenes/graphic", 65535);
            const auto& at = row.at("position");
            if(!at.is_array() || at.size() != 2) invalid("npc_scenes/position", "expected x and y");
            actor.x = signedNumber(at.at(0), "npc_scenes/position.x", -1048576, 1048576);
            actor.y = signedNumber(at.at(1), "npc_scenes/position.y", -1048576, 1048576);
            actor.facing = facingIndex(text(row.at("facing"), "npc_scenes/facing"), "npc_scenes/facing");
            if(row.contains("frame")) actor.frame = uint8_t(number(row.at("frame"), "npc_scenes/frame", 3));
            if(row.contains("pose")) {
                if(text(row.at("pose"), "npc_scenes/pose") != "special")
                    invalid("npc_scenes/pose", "expected \"special\"");
                actor.specialPose = true;
            }
            if(row.contains("heading"))
                actor.heading = facingIndex(text(row.at("heading"), "npc_scenes/heading"), "npc_scenes/heading");
            if(actor.heading && !row.contains("roaming"))
                invalid("npc_scenes/heading", "only a roaming NPC declares a heading");
            actor.conversation = text(row.at("conversation"), "npc_scenes/conversation");
            actor.visible = boolean(row.at("visible"), "npc_scenes/visible");
            actor.layout = text(row.at("layout"), "npc_scenes/layout");
            if(row.contains("role")) actor.role = text(row.at("role"), "npc_scenes/role");
            if(row.contains("roaming")) {
                const auto& area = row.at("roaming").at("area");
                if(!area.is_array() || area.size() != 4) invalid("npc_scenes/roaming", "expected an area");
                actor.roaming = std::array<int, 4>{ int(area.at(0).get<int64_t>()), int(area.at(1).get<int64_t>()),
                                                    int(area.at(2).get<int64_t>()), int(area.at(3).get<int64_t>()) };
            }
            result.push_back(std::move(actor));
        }
    }

    const auto& progress = events->at("campaign");
    fields(progress, { "state", "triggers" }, {}, "campaign");
    for(const auto& row : progress.at("state").items())
        campaignState.emplace(row.key(), json_checks::bounded(row.value(), UINT64_MAX));
    for(const auto& row : progress.at("triggers")) {
        fields(row, { "name", "on", "map", "entry", "when", "once" }, { "at", "order" }, "campaign/triggers");
        CampaignTrigger trigger;
        trigger.name = text(row.at("name"), "campaign/name");
        trigger.on = text(row.at("on"), "campaign/on");
        trigger.map = uint16_t(number(row.at("map"), "campaign/map", 65535));
        trigger.entry = text(row.at("entry"), "campaign/entry");
        trigger.when = condition(row.at("when"), "campaign/when");
        trigger.once = boolean(row.at("once"), "campaign/once");
        if(row.contains("at")) {
            const auto& at = row.at("at");
            if(!at.is_array() || at.size() != 2) invalid("campaign/at", "expected x and y");
            trigger.at = std::array<int, 2>{ int(at.at(0).get<int64_t>()), int(at.at(1).get<int64_t>()) };
        }
        if(row.contains("order")) trigger.order = number(row.at("order"), "campaign/order", 65535);
        triggers.push_back(std::move(trigger));
    }
    const auto& flags = progressFlags->at("flags");
    if(!flags.is_array() || flags.empty()) invalid("progress_flags/flags", "expected a nonempty array");
    for(const auto& flag : flags) {
        const auto value = text(flag, "progress_flags/flags");
        if(mapFlags.size() >= 65536) invalid("progress_flags/flags", "too many progress flags");
        if(!mapFlagIds.emplace(value, uint16_t(mapFlags.size())).second)
            invalid("progress_flags/flags", "duplicate progress flag");
        mapFlags.push_back(value);
    }

    const auto& start = events->at("start");
    fields(start, { "map", "visual", "event", "gold", "members", "visible_objects" }, {}, "start");
    startValue.map = uint16_t(number(start.at("map"), "start/map", 65535));
    startValue.visual = uint16_t(number(start.at("visual"), "start/visual", 65535));
    startValue.event = number(start.at("event"), "start/event");
    startValue.gold = json_checks::bounded(start.at("gold"), UINT64_MAX);
    for(const auto& member : start.at("members")) startValue.members.push_back(number(member, "start/members"));
    for(const auto& object : start.at("visible_objects"))
        startValue.visibleObjects.push_back(text(object, "start/visible_objects"));
    systemBattle = text(events->at("system_battle"), "system_battle");

    for(const auto& row : nodes) {
        const auto& ins = operationOf(row.second);
        const auto location = "nodes/" + row.first;
        checkNode(nodes, ins.next, location + "/next");
        checkNode(nodes, ins.yes, location + "/yes");
        checkNode(nodes, ins.no, location + "/no");
        checkNode(nodes, ins.success, location + "/success");
        checkNode(nodes, ins.failure, location + "/failure");
        if(ins.battleVictory) checkNode(nodes, *ins.battleVictory, location + "/victory");
        if(ins.battleDefeat) checkNode(nodes, *ins.battleDefeat, location + "/defeat");
        for(const auto& target : ins.facingTargets) checkNode(nodes, target, location + "/facing");
        for(const auto& target : ins.countedTargets) checkNode(nodes, target.second, location + "/counted");
        if(!ins.dialogue.empty() && !dialogues.count(ins.dialogue)) invalid(location + "/dialogue", "unknown dialogue");
        for(const auto& flag : ins.flags)
            if(std::find(mapFlags.begin(), mapFlags.end(), flag) == mapFlags.end())
                invalid(location + "/flags", "unknown progress flag");
        if(!ins.group.empty() && !npcGroups.count(ins.group))
            invalid(location + "/group", "unknown NPC dialogue group");
        if(!ins.group.empty() && npcGroups.count(ins.group)) {
            const auto& group = npcGroups.at(ins.group);
            if(!ins.stage.empty() && !group.profiles.count(ins.stage))
                invalid(location + "/stage", "unknown NPC dialogue stage");
        }
        for(const auto& actor : ins.roles)
            if(!isRole(actor) && !isPartyRole(actor)) invalid(location + "/roles", "unknown role " + actor);
        for(const auto& actor : ins.visibleActors) {
            bool found = false;
            for(const auto& scene : npcMaps[uint16_t(ins.map)])
                if(scene.name == actor) found = true;
            if(!found) invalid(location + "/visible", "unknown NPC in visibility list");
        }
    }
    const auto startRegion = regions.find(startValue.map);
    if(startRegion == regions.end()) invalid("start/map", "map has no region");
    if(!entrance(startRegion->second, startValue.event)) invalid("start/event", "event entrance is missing");
    if(!isNode(nodes, systemBattle)) invalid("system_battle", "node is missing");
    for(const auto& trigger : triggers) {
        if(!isNode(nodes, trigger.entry)) invalid("campaign/triggers", "unknown entry node " + trigger.entry);
        if(trigger.on != "ready" && trigger.on != "step" && trigger.on != "interact")
            invalid("campaign/triggers", "unknown trigger operation");
    }
}

const StoryInstruction& StoryCatalog::node(const std::string& name) const {
    const auto found = nodes.find(name);
    if(found == nodes.end()) throw std::runtime_error("Unknown story node: " + name);
    return found->second;
}

const StoryInstruction* StoryCatalog::findNode(const std::string& name) const {
    const auto found = nodes.find(name);
    return found == nodes.end() ? nullptr : &found->second;
}

std::string StoryCatalog::nextNode(const std::string& name) const { return operationOf(node(name)).next; }

const std::string* StoryCatalog::entrance(uint16_t region, unsigned event) const {
    const auto rows = entries.find(region);
    if(rows == entries.end()) return nullptr;
    const auto found = rows->second.find(event);
    return found == rows->second.end() ? nullptr : &found->second;
}

std::optional<std::pair<uint16_t, unsigned>> StoryCatalog::entranceByNode(const std::string& name) const {
    const auto found = reverseEntries.find(name);
    if(found == reverseEntries.end()) return std::nullopt;
    return found->second;
}

uint16_t StoryCatalog::mapRegion(uint16_t map) const {
    const auto found = regions.find(map);
    if(found == regions.end()) throw std::runtime_error("Unknown map region: " + std::to_string(map));
    return found->second;
}

unsigned StoryCatalog::mapMusic(uint16_t map) const {
    const auto found = music.find(map);
    if(found == music.end()) throw std::runtime_error("Unknown map music: " + std::to_string(map));
    return found->second;
}

const StoryDialogue& StoryCatalog::dialogue(const std::string& id) const {
    const auto found = dialogues.find(id);
    if(found == dialogues.end()) throw std::runtime_error("Unknown dialogue: " + id);
    return found->second;
}

const NpcDialogueGroup& StoryCatalog::npcDialogueGroup(const std::string& id) const {
    const auto found = npcGroups.find(id);
    if(found == npcGroups.end()) throw std::runtime_error("Unknown NPC dialogue group: " + id);
    return found->second;
}

const std::vector<NpcSceneActor>& StoryCatalog::npcActors(uint16_t map) const {
    static const std::vector<NpcSceneActor> empty;
    const auto found = npcMaps.find(map);
    return found == npcMaps.end() ? empty : found->second;
}

std::optional<uint16_t> StoryCatalog::progressFlagId(const std::string& flag) const {
    const auto found = mapFlagIds.find(flag);
    return found == mapFlagIds.end() ? std::nullopt : std::optional<uint16_t>(found->second);
}

bool StoryCatalog::isPartyRole(const std::string& role) const {
    return std::find(partyRoleNames.begin(), partyRoleNames.end(), role) != partyRoleNames.end();
}

bool StoryCatalog::followsParty(const std::string& role) const {
    return std::find(followingRoleNames.begin(), followingRoleNames.end(), role) != followingRoleNames.end();
}

bool StoryCatalog::isRole(const std::string& role) const {
    return std::find(roleNames.begin(), roleNames.end(), role) != roleNames.end();
}
} // namespace tt
