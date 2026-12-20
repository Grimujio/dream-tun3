#include "tt/world/session.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
SceneActorReference actorReference(const StoryActorReference& reference) {
    return reference.kind == StoryActorReference::Kind::Character ? SceneActorReference::character(reference.id)
                                                                  : SceneActorReference::npc(reference.id);
}

const SceneActor& namedActor(const SceneActors& actors, const StoryActorTarget& target) {
    const auto& actor = actors.actor(target.actor);
    if(target.layoutLifetime) {
        if(!target.reference || actor.source != SceneActorSource::Story ||
           actor.lifetime != SceneActorLifetime::Layout || actor.reference.kind != SceneActorKind::Npc ||
           actor.reference.id != target.reference->id)
            throw std::runtime_error("Existing NPC target identity mismatch");
    } else if(actor.source != SceneActorSource::Story || actor.lifetime != SceneActorLifetime::Transient) {
        throw std::runtime_error("Expected a transient scene actor");
    }
    return actor;
}

ScenePosition actorPosition(const StoryActorTarget& target, ScenePosition current) {
    if(target.position) {
        current.x = (*target.position)[0];
        current.y = (*target.position)[1];
    }
    if(target.pose) {
        current.setPose(*target.pose);
        current.heading.reset();
    }
    return current;
}

ReactionKind reactionKindOf(const std::string& value) {
    if(value == "pulse") return ReactionKind::Pulse;
    if(value == "cycle") return ReactionKind::Cycle;
    if(value == "drift") return ReactionKind::Drift;
    throw std::runtime_error("Unknown reaction effect: " + value);
}
} // namespace

void WorldSession::stageNativeCast(const std::vector<StoryPlacement>& operations) {
    if(motion.busy() || storyStage.pendingMotion || storyStage.scriptedWalk)
        throw std::runtime_error("Cannot replace a cast during movement");
    if(operations.empty()) throw std::runtime_error("Invalid scene placement batch");
    auto candidate = instances;
    std::set<std::string> names;
    for(const auto& action : operations) {
        if(story.isPartyRole(action.actor))
            throw std::runtime_error("Story actor cannot occupy party slot: " + action.actor);
        if(!names.insert(action.actor).second) throw std::runtime_error("Duplicate scene placement: " + action.actor);
        if(candidate.contains(action.actor)) candidate.remove(SceneActorSource::Story, action.actor);
        ScenePosition position;
        position.x = action.x;
        position.y = action.y;
        position.setPose(action.pose);
        position.heading.reset();
        SceneActor instance{ action.actor, actorReference(action.reference), std::move(position),
                             SceneActorLifetime::Transient, SceneActorSource::Story };
        instance.role = action.role;
        instance.layout = action.layout;
        instance.followsParty = false;
        candidate.place(std::move(instance));
    }
    instances = std::move(candidate);
    storyStage.storyActorNames.insert(names.begin(), names.end());
}

void WorldSession::beginReaction(ReactionKind kind, const std::vector<std::array<int, 2>>& positions) {
    std::vector<std::array<int, 2>> origins;
    for(const auto& position : positions) origins.push_back({ position[0] - camera.x(), position[1] - camera.y() });
    reaction.begin(kind, std::move(origins));
    storyRuntime.ready = false;
}

void WorldSession::releaseNamedActors(const StoryOperation& instruction) {
    if(motion.busy() || storyStage.pendingMotion || storyStage.scriptedWalk)
        throw std::runtime_error("Cannot release actors during movement");
    auto candidate = instances;
    auto owned = storyStage.storyActorNames;
    for(const auto& target : instruction.actorTargets) {
        const auto& actor = namedActor(candidate, target);
        if(actor.lifetime != SceneActorLifetime::Transient)
            throw std::runtime_error("Actor does not belong to the current cast");
        const std::string actorName = actor.name;
        candidate.remove(SceneActorSource::Story, actorName);
        owned.erase(actorName);
    }
    instances = std::move(candidate);
    storyStage.storyActorNames = std::move(owned);
}

void WorldSession::applyNamedActorState(const StoryOperation& instruction) {
    if(motion.busy() || storyStage.pendingMotion || storyStage.scriptedWalk)
        throw std::runtime_error("Cannot edit actor state during movement");
    std::vector<std::pair<std::string, ScenePosition>> changes;
    for(const auto& target : instruction.actorTargets) {
        const auto& actor = namedActor(instances, target);
        changes.emplace_back(actor.name, actorPosition(target, actor.position));
    }
    instances.applyPositions(changes);
}

void WorldSession::beginNamedReaction(const StoryOperation& instruction) {
    std::vector<std::array<int, 2>> positions;
    for(const auto& target : instruction.actorTargets) {
        const auto& actor = namedActor(instances, target);
        positions.push_back({ actor.position.x, actor.position.y });
    }
    beginReaction(reactionKindOf(instruction.effect), positions);
}

void WorldSession::beginNamedMovement(const StoryOperation& instruction) {
    if(motion.busy() || storyStage.pendingMotion || storyStage.scriptedWalk)
        throw std::runtime_error("Cannot replace an active movement batch");
    auto candidateActors = instances;
    auto candidateMotion = motion;
    std::vector<SceneMotionTarget> targets;
    std::vector<std::string> participants;
    for(const auto& row : instruction.motions) {
        const auto& actor = candidateActors.actor(row.actor);
        targets.push_back({ actor.name, row.x, row.y, row.pose });
        participants.push_back(actor.name);
    }
    SceneMotionOptions options;
    options.speed = uint8_t(instruction.speed ? instruction.speed : 2);
    options.onlyTargetAnimation = true;
    options.freezeGridAnimation = instruction.freezeGridAnimation;
    for(const auto& role : instruction.disabledAnimation)
        if(const auto name = actorForScriptRole(role)) options.disabledAnimation.insert(*name);
    for(const auto& role : instruction.alternateAnimation)
        if(const auto name = actorForScriptRole(role)) options.alternateAnimation.insert(*name);
    candidateMotion.begin(candidateActors,
                          instruction.space == "pixel" ? SceneMotionKind::Pixel : SceneMotionKind::Grid, targets,
                          options, std::move(participants));
    instances = std::move(candidateActors);
    motion = std::move(candidateMotion);
    storyRuntime.ready = false;
}
} // namespace tt
