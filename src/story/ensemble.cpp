#include "tt/world/session.hpp"
#include "tt/scene/ensemble.hpp"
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
        current.heading = ActorFacing::Keep;
    }
    return current;
}

SceneCastBackup placeTypedCast(SceneActors& actors, const std::vector<StoryPlacement>& operations) {
    if(operations.empty()) throw std::runtime_error("Invalid scene placement batch");
    auto candidate = actors;
    SceneCastBackup displaced;
    for(const auto& actor : actors.snapshot().actors) displaced.drawOrder.push_back(actor.name);
    std::set<std::string> names;
    std::set<unsigned> characters;
    for(const auto& action : operations) {
        if(!names.insert(action.actor).second || candidate.contains(action.actor))
            throw std::runtime_error("Invalid or duplicate scene placement: " + action.actor);
        const auto reference = actorReference(action.reference);
        std::string inheritedRole;
        if(action.reference.kind == StoryActorReference::Kind::Character) {
            if(!characters.insert(action.reference.id).second)
                throw std::runtime_error("Duplicate character in scene placement batch");
            auto snapshot = candidate.snapshot();
            for(const auto& actor : snapshot.actors)
                if(actor.source == SceneActorSource::Story && actor.reference.kind == SceneActorKind::Character &&
                   actor.reference.id == action.reference.id) {
                    displaced.actors.push_back(actor);
                    if(!actor.role.empty()) {
                        if(!inheritedRole.empty())
                            throw std::runtime_error("Character occupies multiple scene roles: " + action.actor);
                        inheritedRole = actor.role;
                    }
                }
            snapshot.actors.erase(std::remove_if(snapshot.actors.begin(), snapshot.actors.end(),
                                                 [&](const auto& actor) {
                                                     return actor.source == SceneActorSource::Story &&
                                                            actor.reference.kind == SceneActorKind::Character &&
                                                            actor.reference.id == action.reference.id;
                                                 }),
                                  snapshot.actors.end());
            candidate.restore(std::move(snapshot));
        }
        ScenePosition position;
        position.x = action.x;
        position.y = action.y;
        position.setPose(action.pose);
        position.heading = ActorFacing::Keep;
        SceneActor instance{ action.actor, reference, std::move(position), SceneActorLifetime::Transient,
                             SceneActorSource::Story };
        instance.role = action.role.empty() ? inheritedRole : action.role;
        instance.layout = action.layout;
        instance.followsParty = action.followsParty;
        candidate.place(std::move(instance));
    }
    actors.restore(candidate.snapshot());
    return displaced;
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
    auto candidate = instances;
    if(storyStage.nativeCastBase) restoreSceneCast(candidate, *storyStage.nativeCastBase, storyStage.nativeCastNames);
    auto owned = storyStage.storyActorNames;
    for(const auto& name : storyStage.nativeCastNames) owned.erase(name);
    auto displaced = placeTypedCast(candidate, operations);
    std::set<std::string> names;
    for(const auto& operation : operations) names.insert(operation.actor);
    owned.insert(names.begin(), names.end());
    instances = std::move(candidate);
    storyStage.nativeCastBase = std::move(displaced);
    storyStage.nativeCastNames = std::move(names);
    storyStage.storyActorNames = std::move(owned);
}

void WorldSession::restoreNativeCast() {
    if(!storyStage.nativeCastBase) return;
    if(motion.busy() || storyStage.pendingMotion) throw std::runtime_error("Cannot restore a cast during movement");
    auto candidate = instances;
    restoreSceneCast(candidate, *storyStage.nativeCastBase, storyStage.nativeCastNames);
    instances = std::move(candidate);
    storyStage.nativeCastBase.reset();
    for(const auto& name : storyStage.nativeCastNames) storyStage.storyActorNames.erase(name);
    storyStage.nativeCastNames.clear();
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
        if(actor.lifetime != SceneActorLifetime::Transient || !storyStage.nativeCastNames.count(actor.name))
            throw std::runtime_error("Actor does not belong to the current cast");
        candidate.remove(SceneActorSource::Story, actor.name);
        owned.erase(actor.name);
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
