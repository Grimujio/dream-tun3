#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include <set>
#include <stdexcept>

namespace tt {
namespace {
const StoryOperation& operationOf(const StoryInstruction& instruction) {
    return std::visit([](const auto& typed) -> const StoryOperation& { return typed.operation; }, instruction);
}

const std::vector<StoryParticipant>& participantsOf(const StoryInstruction& instruction) {
    return operationOf(instruction).participants;
}
} // namespace

MapEventTarget WorldSession::eventEntrance(uint16_t map, unsigned event) const {
    const auto entry = story.entrance(content.mapRegion(map), event);
    if(!entry)
        throw std::runtime_error("Undefined world event entrance: " + std::to_string(content.mapRegion(map)) + "/" +
                                 std::to_string(event));
    return { *entry, uint16_t(event) };
}

std::optional<MapEventTarget> WorldSession::eventEntranceByNode(const std::string& name) const {
    const auto entry = story.entranceByNode(name);
    if(!entry) return std::nullopt;
    return MapEventTarget{ name, uint16_t(entry->second) };
}

void WorldSession::startEvent(const MapEventTarget& target) {
    if(storyStage.nativeCastBase || !storyStage.storyActorNames.empty()) clearStoryActors();
    storyRuntime.start(target);
    savedCameraSpeed = uint8_t(camera.speed());
}

void WorldSession::pollEvent() {
    if(flow != Flow::Field || !storyRuntime.running || !storyRuntime.ready || awaitingBuildingTransition ||
       (storyStage.scriptedWalk && storyStage.scriptedWalk->awaitArrival) || motion.busy() || storyStage.pendingMotion)
        return;
    for(int budget = 0; budget < 256; ++budget) {
        const auto& ins = story.node(storyRuntime.node);
        const auto& op = operationOf(ins);
        storyRuntime.lastOperation = storyOperationName(op.op);
        bool immediate = false, handled = false, finished = false, countCommand = true;
        std::string next = op.next;
        std::visit(
            [&](const auto& typed) {
                using Type = std::decay_t<decltype(typed)>;
                if constexpr(std::is_same_v<Type, ControlInstruction>) {
                    switch(op.op) {
                    case StoryOp::End:
                        clearStoryActors();
                        storyRuntime.finish();
                        camera.setSpeed(savedCameraSpeed);
                        walkSpeed = 2;
                        restoreRetainedParty();
                        finished = true;
                        return;
                    case StoryOp::Invalid:
                    case StoryOp::Unsupported:
                        throw std::runtime_error("Undefined event " + storyRuntime.node + ": " + op.reason);
                    case StoryOp::Jump:
                    case StoryOp::Label: countCommand = false; break;
                    case StoryOp::BranchFacing: {
                        const auto index = unsigned(leader().position.facing);
                        if(index > 3) throw std::runtime_error("Facing branch without a cardinal leader");
                        next = op.facingTargets[index];
                        break;
                    }
                    case StoryOp::BranchFlagCount: {
                        std::set<std::string> unique;
                        unsigned count = 0;
                        for(const auto& flag : op.flags) {
                            if(!unique.insert(flag).second) throw std::runtime_error("Duplicate counted progress flag");
                            count += unsigned(campaign.mapFlag(flag));
                        }
                        requestAudio(content.soundCommand(SoundSignal(uint16_t(op.sound))));
                        const auto found = op.countedTargets.find(count);
                        if(found == op.countedTargets.end())
                            throw std::runtime_error("Counted progress branch outside the authored table");
                        next = found->second;
                        break;
                    }
                    case StoryOp::BranchChoice: next = storyRuntime.choice == StoryChoice::No ? op.no : op.yes; break;
                    case StoryOp::Condition:
                        next = campaign.matches(op.when, roster, inventory, &buildings) ? op.yes : op.no;
                        break;
                    default:
                        throw std::runtime_error("Undispatched control action " +
                                                 std::string(storyOperationName(op.op)));
                    }
                    immediate = true;
                    handled = true;
                } else if constexpr(std::is_same_v<Type, EventInstruction>) {
                    handled = executeEventAction(typed, next);
                } else {
                    handled = executeSceneAction(typed, immediate);
                }
            },
            ins);
        if(finished) return;
        if(!handled)
            throw std::runtime_error("Undispatched event action " + std::string(storyOperationName(op.op)) + " in " +
                                     storyRuntime.node);
        applySceneParticipants(participantsOf(ins));
        storyRuntime.node = std::move(next);
        if(countCommand) storyRuntime.countCommand();
        if(immediate) continue;
        return;
    }
    throw std::runtime_error("Event instruction budget exceeded");
}

bool WorldSession::tryCampaignTrigger(const std::string& on) {
    const auto& player = leader().position;
    int x = player.x / 32, y = player.y / 32;
    if(on == "interact") {
        constexpr int dx[4] = { 0, 0, -1, 1 }, dy[4] = { -1, 1, 0, 0 };
        const auto direction = player.heading ? unsigned(*player.heading) & 3 : 0;
        x += dx[direction];
        y += dy[direction];
    }
    auto entry = campaign.trigger(on, mapId, x, y, roster, inventory, &buildings);
    if(entry.empty()) return false;
    storyRuntime.startNode(std::move(entry));
    savedCameraSpeed = uint8_t(camera.speed());
    return true;
}
} // namespace tt
