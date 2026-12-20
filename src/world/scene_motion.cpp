#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void WorldSession::queueRoleStep(const StoryOperation& instruction) {
    const auto actor = actorForScriptRole(instruction.actor);
    if(!actor)
        throw std::runtime_error("Scene role is unavailable: " + instruction.actor + " at " + storyRuntime.node + " (" +
                                 storyRuntime.lastOperation + ")");
    const auto& at = instances.actor(*actor).position;
    static const std::array<std::string, 4> names = { "north", "south", "west", "east" };
    const auto found = std::find(names.begin(), names.end(), instruction.direction);
    if(found == names.end()) throw std::runtime_error("Unknown step direction: " + instruction.direction);
    const auto index = size_t(found - names.begin());
    constexpr int dx[4] = { 0, 0, -1, 1 }, dy[4] = { -1, 1, 0, 0 };
    const auto cell = [](int pixel) { return pixel / 32 - (pixel % 32 < 0 ? 1 : 0); };
    const int x = cell(at.x) + dx[index], y = cell(at.y) + dy[index];
    if(x < 0 || y < 0 || x >= scene.width || y >= scene.height)
        throw std::runtime_error("Scripted step leaves the scene");
    StoryOperation movement;
    movement.op = StoryOp::MoveRoles;
    movement.space = "grid";
    movement.followFormation = true;
    movement.motions.push_back({ instruction.actor, x, y, uint8_t(index * sceneGaitPoseCount) });
    queueRoleMovement(movement);
}

void WorldSession::queueRoleMovement(const StoryOperation& instruction) {
    if(storyStage.pendingMotion || motion.busy() || storyStage.scriptedWalk)
        throw std::runtime_error("Cannot replace an active scene movement");
    if(instruction.space != "grid" && instruction.space != "pixel")
        throw std::runtime_error("Unknown scene movement space");
    if(!instruction.followFormation)
        throw std::runtime_error("Scene movement needs an explicit party following policy");
    StoryStageState::MovementRequest request;
    std::set<SceneActorSource> participantSources;
    request.kind = instruction.space == "grid" ? SceneMotionKind::Grid : SceneMotionKind::Pixel;
    request.options.speed = uint8_t(instruction.speed ? instruction.speed : walkSpeed);
    request.options.freezeGridAnimation = freezeWalkAnimation;
    std::set<std::string> targeted;
    for(const auto& path : instruction.motions) {
        if(!targeted.insert(path.actor).second) throw std::runtime_error("Duplicate movement role: " + path.actor);
        const auto actor = actorForScriptRole(path.actor);
        if(!actor) throw std::runtime_error("Unknown scene movement role: " + path.actor);
        participantSources.insert(instances.actor(*actor).source);
        request.targets.push_back({ *actor, path.x, path.y, path.pose });
    }
    if(request.kind == SceneMotionKind::Grid) {
        for(const auto& actor : instances.snapshot().actors)
            if(participantSources.count(actor.source) && actor.followsParty) request.participants.push_back(actor.name);
        for(const auto& target : request.targets)
            if(std::find(request.participants.begin(), request.participants.end(), target.actor) ==
               request.participants.end())
                request.participants.push_back(target.actor);
    }
    for(const auto& role : storyStage.disabledAnimationActors)
        if(const auto actor = actorForScriptRole(role)) request.options.disabledAnimation.insert(*actor);
    storyStage.pendingMotion = std::move(request);
    storyRuntime.ready = false;
}
} // namespace tt
