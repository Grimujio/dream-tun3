#include "tt/world/session.hpp"
#include "tt/story/event_schema.hpp"
#include "tt/content/audio_requests.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
namespace tt {
MapEventTarget WorldSession::eventEntrance(uint16_t map, unsigned event) const {
    const auto region = std::to_string(content.mapRegion(map)), trigger = std::to_string(event);
    const auto& entries = events.at("entries");
    if(!entries.contains(region) || !entries.at(region).contains(trigger))
        throw std::runtime_error("Undefined world event entrance: " + region + "/" + trigger);
    return { entries.at(region).at(trigger).get<std::string>(), uint16_t(event) };
}
std::optional<MapEventTarget> WorldSession::eventEntranceByNode(const std::string& node) const {
    const auto& entries = events.at("entries");
    for(const auto& region : entries) {
        for(const auto& entry : region.items()) {
            if(entry.value().get<std::string>() != node) continue;
            const auto number = std::stoul(entry.key());
            if(number > 65535) continue;
            return MapEventTarget{ node, uint16_t(number) };
        }
    }
    return std::nullopt;
}
void WorldSession::startEvent(const MapEventTarget& target) {
    if(nativeCastBase || !storyActorNames.empty()) clearStoryActors();
    node = target.node;
    lastEvent = target.number;
    commands = 0;
    eventRunning = eventReady = true;
    savedCameraSpeed = uint8_t(camera.speed());
}
void WorldSession::pollEvent() {
    if(flow != Flow::Field || !eventRunning || !eventReady || awaitingBuildingTransition ||
       (scriptedWalk && scriptedWalk->awaitArrival) || motion.busy() || pendingMotion)
        return;
    for(int budget = 0; budget < 256; ++budget) {
        const auto& ins = events.at("nodes").at(node);
        lastOperation = ins.at("op");
        const auto& op = lastOperation;
        unsigned value = ins.value("value", 0u);
        bool immediate = false;
        if(op == "end") {
            clearStoryActors();
            eventRunning = false;
            pendingEvent.reset();
            camera.setSpeed(savedCameraSpeed);
            walkSpeed = 2;
            restoreRetainedParty();
            return;
        }
        if(op == "unsupported" || op == "invalid")
            throw std::runtime_error("Undefined event " + node + ": " + ins.value("reason", std::string()));
        std::string next = ins.value("next", std::string());
        if(op == "label" || op == "jump") {
            node = next;
            continue;
        }
        if(op == "branch_facing") {
            static const char* const facings[4] = { "north", "south", "west", "east" };
            const auto index = unsigned(leader().position.facing);
            if(index > 3) throw std::runtime_error("Facing branch without a cardinal leader");
            node = ins.at("targets").at(facings[index]);
            ++commands;
            continue;
        }
        if(op == "branch_flag_count") {
            const auto& flags = ins.at("flags");
            if(!flags.is_array() || flags.empty() || flags.size() > 255)
                throw std::runtime_error("Invalid counted progress flags");
            std::set<std::string> unique;
            unsigned count = 0;
            for(const auto& value : flags) {
                const auto flag = value.get<std::string>();
                const auto& declared = mapProgress.at("flags");
                if(std::find(declared.begin(), declared.end(), Json(flag)) == declared.end() ||
                   !unique.insert(flag).second)
                    throw std::runtime_error("Unknown or duplicate counted progress flag");
                count += unsigned(campaign.mapFlag(flag));
            }
            requestAudio(readSoundId(ins.at("sound")));
            const auto key = std::to_string(count);
            if(!ins.at("targets").contains(key))
                throw std::runtime_error("Counted progress branch outside the authored table");
            node = ins.at("targets").at(key);
            ++commands;
            continue;
        }
        if(op == "branch_choice") {
            node = ins.at(choice == StoryChoice::No ? "no" : "yes");
            ++commands;
            continue;
        }
        if(op == "condition") {
            node = ins.at(campaign.matches(ins.at("when"), roster, inventory, &buildings) ? "yes" : "no");
            ++commands;
            continue;
        }
        const auto executor = eventExecutor(op);
        const bool handled = executor == EventExecutor::Event
                                 ? executeEventAction(ins, value, next)
                                 : executor == EventExecutor::Scene && executeSceneAction(ins, immediate);
        if(!handled) throw std::runtime_error("Undispatched event action " + op + " in " + node);
        applySceneParticipants(ins);
        node = next;
        ++commands;
        if(immediate) continue;
        return;
    }
    throw std::runtime_error("Original event instruction budget exceeded");
}

bool WorldSession::tryCampaignTrigger(const std::string& on) {
    const auto& player = leader().position;
    int x = player.x / 32, y = player.y / 32;
    if(on == "interact") {
        constexpr int dx[4] = { 0, 0, -1, 1 }, dy[4] = { -1, 1, 0, 0 };
        const auto direction = unsigned(player.heading) & 3;
        x += dx[direction];
        y += dy[direction];
    }
    auto entry = campaign.trigger(on, mapId, x, y, roster, inventory, &buildings);
    if(entry.empty()) return false;
    node = std::move(entry);
    commands = 0;
    eventRunning = eventReady = true;
    savedCameraSpeed = uint8_t(camera.speed());
    return true;
}
}
