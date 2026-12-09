#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
ReactionKind reactionKindOf(const std::string& value) {
    if(value == "pulse") return ReactionKind::Pulse;
    if(value == "cycle") return ReactionKind::Cycle;
    if(value == "drift") return ReactionKind::Drift;
    throw std::runtime_error("Unknown reaction effect: " + value);
}
} // namespace

bool WorldSession::executeSceneAction(const SceneInstruction& instruction, bool& immediate) {
    const auto& ins = instruction.operation;
    switch(ins.op) {
    case StoryOp::StageRoles: {
        auto candidate = instances;
        auto presented = presentedPartyRoles;
        std::set<std::string> declared;
        for(const auto& row : ins.placements) {
            const auto role = row.role.empty() ? row.actor : row.role;
            if(story.isPartyRole(role)) presented.insert(role);
            if(!declared.insert(role).second) throw std::runtime_error("Duplicate staged role: " + role);
            if(role == formationRole(0)) storyStage.castStandsForParty = true;
            const auto reference = row.reference.kind == StoryActorReference::Kind::Character
                                       ? SceneActorReference::character(row.reference.id)
                                       : SceneActorReference::npc(row.reference.id);
            ScenePosition position;
            position.x = row.x;
            position.y = row.y;
            position.setPose(row.pose);
            position.heading = ActorFacing::Keep;
            position.conversation = row.conversation;
            SceneActor actor{ "role/" + role, reference, std::move(position), SceneActorLifetime::Layout,
                              SceneActorSource::Story };
            actor.role = role;
            actor.visibility = visibilityForRole(role);
            actor.followsParty = row.followsParty || story.followsParty(role);
            actor.layout = row.layout.empty() ? story.roleLayout(role) : row.layout;
            if(const auto prior = candidate.forRole(SceneActorSource::Story, role)) candidate.erase(*prior);
            candidate.place(std::move(actor));
        }
        instances = std::move(candidate);
        for(const auto& name : declared) storyStage.storyActorNames.insert("role/" + name);
        presentedPartyRoles = std::move(presented);
        break;
    }
    case StoryOp::MoveRoles: queueRoleMovement(ins); break;
    case StoryOp::StepActor: queueRoleStep(ins); break;
    case StoryOp::SetPose:
    case StoryOp::PositionActor: {
        const auto role = ins.actor;
        if(const auto name = actorForScriptRole(role)) {
            auto position = instances.actor(*name).position;
            if(ins.op == StoryOp::SetPose) {
                position.setPose(ins.pose);
                position.heading = ActorFacing::Keep;
            } else {
                position.x = int(ins.x);
                position.y = int(ins.y);
            }
            instances.setPosition(*name, std::move(position));
        }
        break;
    }
    case StoryOp::RemoveActor: {
        const auto role = ins.actor;
        if(const auto name = actorForScriptRole(role)) {
            const auto source = instances.actor(*name).source;
            instances.remove(source, *name);
            if(source == SceneActorSource::Story) {
                storyStage.storyActorNames.erase(*name);
                if(isPartyRole(role)) presentedPartyRoles.erase(role);
            }
        }
        immediate = true;
        break;
    }
    case StoryOp::Reaction: {
        std::vector<std::array<int, 2>> positions;
        for(const auto& role : ins.actors)
            if(const auto name = actorForScriptRole(role)) {
                const auto& position = instances.actor(*name).position;
                positions.push_back({ position.x, position.y });
            }
        if(!positions.empty()) beginReaction(reactionKindOf(ins.effect), positions);
        break;
    }
    case StoryOp::RestoreParty: regroupSceneParty(); break;
    case StoryOp::GridWalkAnimation: freezeWalkAnimation = ins.frozen; break;
    case StoryOp::PixelWalkAnimation: {
        std::set<std::string> disabled;
        for(const auto& role : ins.roles) {
            if(!story.isRole(role) || !disabled.insert(role).second)
                throw std::runtime_error("Unknown or duplicate disabled animation role: " + role);
        }
        storyStage.disabledAnimationRoles = std::move(disabled);
        break;
    }
    case StoryOp::SetHiddenParty: {
        std::set<std::string> allowed, hidden;
        for(const auto& role : story.partyRoles()) allowed.insert(role);
        for(const auto& name : ins.roles)
            if(!allowed.count(name) || !hidden.insert(name).second)
                throw std::runtime_error("Invalid hidden party role: " + name);
        auto policy = storyStage.roleVisibility;
        auto scene = instances.snapshot();
        for(const auto& role : allowed)
            policy[role] = hidden.count(role) ? SceneActorVisibility::Hidden : SceneActorVisibility::Visible;
        for(auto& actor : scene.actors) {
            if(actor.source != SceneActorSource::Party) continue;
            const auto found = policy.find(actor.role);
            if(found != policy.end()) actor.visibility = found->second;
        }
        instances.restore(std::move(scene));
        storyStage.roleVisibility = std::move(policy);
        immediate = true;
        break;
    }
    case StoryOp::SetProgress:
    case StoryOp::ClearProgress:
    case StoryOp::ToggleProgress: {
        const bool enabled =
            ins.op == StoryOp::SetProgress || (ins.op == StoryOp::ToggleProgress && !campaign.mapFlag(ins.key));
        auto progress = campaign;
        if(progress.setMapFlag(ins.key, enabled)) {
            auto candidate = planTerrain(scene, mapId, visualId, progress);
            terrain = std::move(candidate);
            campaign = std::move(progress);
        }
        break;
    }
    case StoryOp::IncrementConversation:
    case StoryOp::SetConversation: {
        const auto& group = story.npcDialogueGroup(ins.group);
        if(ins.op == StoryOp::SetConversation)
            campaign.setConversationStage(ins.group, ins.stage, group);
        else
            campaign.advanceConversation(ins.group, group);
        break;
    }
    case StoryOp::BuildingCommand: {
        const auto action = parseBuildingAction(ins.action);
        const auto emitted = buildings.applyCommand({ ins.building, ins.part, action });
        dispatchBuildingEvents(emitted);
        if(ins.await && buildings.inTransition()) {
            awaitingBuildingTransition = true;
            storyRuntime.ready = false;
        }
        break;
    }
    case StoryOp::SetNpcVisibility: {
        const auto map = unsigned(ins.map);
        auto progress = campaign;
        progress.setMapNpcVisibility(map, ins.visibleActors, story.npcActors(uint16_t(map)));
        if(map == mapId) {
            auto candidate = instances.snapshot();
            for(auto& actor : candidate.actors)
                if(actor.source == SceneActorSource::Map)
                    actor.visibility = progress.mapNpcVisible(map, actor.name, false) ? SceneActorVisibility::Visible
                                                                                      : SceneActorVisibility::Hidden;
            instances.restore(std::move(candidate));
        }
        campaign = std::move(progress);
        break;
    }
    default: return false;
    }
    return true;
}
} // namespace tt
