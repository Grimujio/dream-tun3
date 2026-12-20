#pragma once
#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt::test {
namespace story_fixture_detail {
inline StoryOp opcode(const std::string& name) {
    static const std::map<std::string, StoryOp, std::less<>> values{
        { "actor_reaction", StoryOp::ActorReaction },
        { "actor_state", StoryOp::ActorState },
        { "assemble_formation", StoryOp::AssembleFormation },
        { "await_camera", StoryOp::AwaitCamera },
        { "battle", StoryOp::Battle },
        { "building_command", StoryOp::BuildingCommand },
        { "cast_actors", StoryOp::CastActors },
        { "clear_progress", StoryOp::ClearProgress },
        { "commit_scene", StoryOp::CommitScene },
        { "credits", StoryOp::Credits },
        { "end", StoryOp::End },
        { "end_stage", StoryOp::EndStage },
        { "ending_card", StoryOp::EndingCard },
        { "fade_from_white", StoryOp::FadeFromWhite },
        { "fade_in", StoryOp::FadeIn },
        { "fade_out", StoryOp::FadeOut },
        { "fade_settings", StoryOp::FadeSettings },
        { "fade_white", StoryOp::FadeWhite },
        { "falling_effect", StoryOp::FallingEffect },
        { "field_wave", StoryOp::FieldWave },
        { "flash", StoryOp::Flash },
        { "full_screen_message", StoryOp::FullScreenMessage },
        { "grant_item", StoryOp::GrantItem },
        { "grid_walk_animation", StoryOp::GridWalkAnimation },
        { "increment_conversation", StoryOp::IncrementConversation },
        { "increment_variable", StoryOp::IncrementVariable },
        { "inn_restore", StoryOp::InnRestore },
        { "message", StoryOp::Message },
        { "move_actors", StoryOp::MoveActors },
        { "move_roles", StoryOp::MoveRoles },
        { "music", StoryOp::Music },
        { "palette_pulse", StoryOp::PalettePulse },
        { "pan_camera", StoryOp::PanCamera },
        { "pixel_walk_animation", StoryOp::PixelWalkAnimation },
        { "position_actor", StoryOp::PositionActor },
        { "prepare_scene", StoryOp::PrepareScene },
        { "reaction", StoryOp::Reaction },
        { "recruit_character", StoryOp::RecruitCharacter },
        { "release_actors", StoryOp::ReleaseActors },
        { "release_cast", StoryOp::ReleaseCast },
        { "remember_formation", StoryOp::RememberFormation },
        { "remove_actor", StoryOp::RemoveActor },
        { "request_map_music", StoryOp::RequestMapMusic },
        { "restore_formation", StoryOp::RestoreFormation },
        { "restore_health", StoryOp::RestoreHealth },
        { "reward", StoryOp::Reward },
        { "scene_object", StoryOp::SceneObject },
        { "scene_sequence", StoryOp::SceneSequence },
        { "screen_overlay", StoryOp::ScreenOverlay },
        { "select_party_tactic", StoryOp::SelectPartyTactic },
        { "set_actor_visibility", StoryOp::SetActorVisibility },
        { "set_conversation", StoryOp::SetConversation },
        { "set_formation", StoryOp::SetFormation },
        { "set_npc_visibility", StoryOp::SetNpcVisibility },
        { "set_pose", StoryOp::SetPose },
        { "set_progress", StoryOp::SetProgress },
        { "set_variable", StoryOp::SetVariable },
        { "set_walk_speed", StoryOp::SetWalkSpeed },
        { "shop", StoryOp::Shop },
        { "sound", StoryOp::Sound },
        { "stage_roles", StoryOp::StageRoles },
        { "step_actor", StoryOp::StepActor },
        { "toggle_palette_pulse", StoryOp::TogglePalettePulse },
        { "toggle_progress", StoryOp::ToggleProgress },
        { "toggle_screen_overlay", StoryOp::ToggleScreenOverlay },
        { "treasure", StoryOp::Treasure },
        { "wait", StoryOp::Wait },
        { "walk_leader", StoryOp::WalkLeader }
    };
    const auto found = values.find(name);
    if(found == values.end()) throw std::runtime_error("Unknown fixture operation: " + name);
    return found->second;
}

inline StoryActorTarget actorTarget(const Json& value) {
    StoryActorTarget result;
    result.actor = value.at("actor").get<std::string>();
    if(value.contains("lifetime")) result.layoutLifetime = value.at("lifetime") == "layout";
    if(value.contains("reference")) {
        StoryActorReference reference;
        reference.kind = value.at("reference").at("kind") == "character" ? StoryActorReference::Kind::Character
                                                                         : StoryActorReference::Kind::Npc;
        reference.id = value.at("reference").at("id").get<unsigned>();
        result.reference = reference;
    }
    if(value.contains("position"))
        result.position =
            std::array<int, 2>{ value.at("position").at(0).get<int>(), value.at("position").at(1).get<int>() };
    if(value.contains("pose")) result.pose = value.at("pose").get<uint8_t>();
    return result;
}

inline StoryPlacement placement(const Json& value) {
    StoryPlacement result;
    result.actor = value.at("actor").get<std::string>();
    const auto kind = value.at("reference").at("kind").get<std::string>();
    if(kind != "character" && kind != "npc") throw std::runtime_error("Unknown fixture actor reference kind");
    result.reference.kind = kind == "character" ? StoryActorReference::Kind::Character : StoryActorReference::Kind::Npc;
    result.reference.id = value.at("reference").at("id").get<unsigned>();
    result.x = value.at("position").at(0).get<int>();
    result.y = value.at("position").at(1).get<int>();
    result.pose = value.at("position").at(2).get<uint8_t>();
    if(value.contains("conversation")) result.conversation = value.at("conversation").get<std::string>();
    if(value.contains("role")) result.role = value.at("role").get<std::string>();
    if(value.contains("layout")) result.layout = value.at("layout").get<std::string>();
    if(value.contains("follows_party")) result.followsParty = value.at("follows_party").get<bool>();
    return result;
}

inline StoryMotionTarget motion(const Json& value) {
    StoryMotionTarget result;
    result.actor = value.at("actor").get<std::string>();
    result.x = value.at("position").at(0).get<int>();
    result.y = value.at("position").at(1).get<int>();
    result.pose = value.at("position").at(2).get<uint8_t>();
    return result;
}
} // namespace story_fixture_detail

inline StoryInstruction instruction(const Json& value) {
    try {
        using namespace story_fixture_detail;
        StoryOperation result;
        result.op = opcode(value.at("op").get<std::string>());
        if(value.contains("next")) result.next = value.at("next").get<std::string>();
        for(const char* field : { "yes",    "no",     "success",  "failure", "dialogue", "key",    "flag",
                                  "group",  "stage",  "building", "part",    "action",   "actor",  "direction",
                                  "effect", "policy", "mode",     "object",  "shop",     "reason", "space" })
            if(value.contains(field)) {
                const auto text = value.at(field).get<std::string>();
                if(std::string(field) == "key" || std::string(field) == "flag")
                    result.key = text;
                else if(std::string(field) == "group")
                    result.group = text;
                else if(std::string(field) == "stage")
                    result.stage = text;
                else if(std::string(field) == "building")
                    result.building = text;
                else if(std::string(field) == "part")
                    result.part = text;
                else if(std::string(field) == "action")
                    result.action = text;
                else if(std::string(field) == "actor")
                    result.actor = text;
                else if(std::string(field) == "direction")
                    result.direction = text;
                else if(std::string(field) == "effect")
                    result.effect = text;
                else if(std::string(field) == "policy")
                    result.policy = text;
                else if(std::string(field) == "mode")
                    result.mode = text;
                else if(std::string(field) == "object")
                    result.object = text;
                else if(std::string(field) == "shop")
                    result.shop = text;
                else if(std::string(field) == "reason")
                    result.reason = text;
                else if(std::string(field) == "space")
                    result.space = text;
                else if(std::string(field) == "yes")
                    result.yes = text;
                else if(std::string(field) == "no")
                    result.no = text;
                else if(std::string(field) == "success")
                    result.success = text;
                else if(std::string(field) == "failure")
                    result.failure = text;
                else if(std::string(field) == "dialogue")
                    result.dialogue = text;
            }
        for(const char* field : { "value", "x", "y", "speed", "phase", "map", "visual", "mask", "rate", "sound" }) {
            if(!value.contains(field)) continue;
            if(std::string(field) == "value" &&
               (result.op == StoryOp::SetVariable || result.op == StoryOp::IncrementVariable)) {
                result.counterValue = value.at(field).get<uint64_t>();
                continue;
            }
            const auto number = value.at(field).get<unsigned>();
            if(std::string(field) == "value")
                result.value = number;
            else if(std::string(field) == "x")
                result.x = number;
            else if(std::string(field) == "y")
                result.y = number;
            else if(std::string(field) == "speed")
                result.speed = number;
            else if(std::string(field) == "phase")
                result.phase = number;
            else if(std::string(field) == "map")
                result.map = number;
            else if(std::string(field) == "visual")
                result.visual = number;
            else if(std::string(field) == "mask")
                result.mask = number;
            else if(std::string(field) == "rate")
                result.rate = number;
            else if(std::string(field) == "sound")
                result.sound = number;
        }
        if(value.contains("pose")) result.pose = value.at("pose").get<uint8_t>();
        for(const char* field : { "enabled", "visible", "await", "asynchronous", "frozen", "follow_formation",
                                  "inherit_leader", "choice", "from_backup", "await_arrival", "hide_party" })
            if(value.contains(field) && !value.at(field).is_array()) {
                if(!value.at(field).is_boolean())
                    throw std::runtime_error(std::string(field) + " must be a JSON boolean");
                const bool enabled = value.at(field).get<bool>();
                if(std::string(field) == "enabled")
                    result.enabled = enabled;
                else if(std::string(field) == "visible")
                    result.visible = enabled;
                else if(std::string(field) == "await")
                    result.await = enabled;
                else if(std::string(field) == "asynchronous")
                    result.asynchronous = enabled;
                else if(std::string(field) == "frozen")
                    result.frozen = enabled;
                else if(std::string(field) == "follow_formation")
                    result.followFormation = enabled;
                else if(std::string(field) == "inherit_leader")
                    result.inheritLeader = enabled;
                else if(std::string(field) == "choice")
                    result.choice = enabled;
                else if(std::string(field) == "from_backup")
                    result.fromBackup = enabled;
                else if(std::string(field) == "await_arrival")
                    result.await = enabled;
                else if(std::string(field) == "hide_party")
                    result.hideParty = enabled;
            }
        if(value.contains("anchor_actor")) result.actor = value.at("anchor_actor").get<std::string>();
        for(const char* field : { "members", "retain" })
            if(value.contains(field)) {
                auto& target = std::string(field) == "members" ? result.members : result.retain;
                for(const auto& item : value.at(field)) target.push_back(item.get<unsigned>());
            }
        for(const char* field : { "flags", "roles", "actors", "disabled_roles", "hidden_actors", "visible" })
            if(value.contains(field) && !value.at(field).is_array() && std::string(field) != "visible")
                throw std::runtime_error(std::string(field) + " must be a JSON array");
            else if(value.contains(field) && value.at(field).is_array()) {
                if(std::string(field) == "actors" && result.op == StoryOp::StageRoles) continue;
                auto& target = std::string(field) == "flags"            ? result.flags
                               : std::string(field) == "roles"          ? result.roles
                               : std::string(field) == "actors"         ? result.actors
                               : std::string(field) == "disabled_roles" ? result.roles
                               : std::string(field) == "hidden_actors"  ? result.roles
                                                                        : result.visibleActors;
                for(const auto& item : value.at(field)) target.push_back(item.get<std::string>());
            }
        if(value.contains("reward")) {
            const auto& reward = value.at("reward");
            const auto kind = reward.at("kind").get<std::string>();
            result.reward.kind = kind == "tactic" ? StoryReward::Kind::Tactic
                                 : kind == "cash" ? StoryReward::Kind::Cash
                                 : kind == "key"  ? StoryReward::Kind::Key
                                                  : StoryReward::Kind::Item;
            if(reward.contains("id")) result.reward.id = reward.at("id").get<unsigned>();
            if(reward.contains("amount")) result.reward.amount = reward.at("amount").get<uint64_t>();
        }
        if(value.contains("actors") && value.at("actors").is_array() && result.op == StoryOp::StageRoles)
            for(const auto& row : value.at("actors")) result.placements.push_back(placement(row));
        if(value.contains("operations"))
            for(const auto& row : value.at("operations")) result.placements.push_back(placement(row));
        if(value.contains("targets") && value.at("targets").is_array()) {
            if(result.op == StoryOp::MoveActors) {
                for(const auto& row : value.at("targets")) result.motions.push_back(motion(row));
            } else {
                for(const auto& row : value.at("targets")) result.actorTargets.push_back(actorTarget(row));
            }
        }
        if(value.contains("paths"))
            for(const auto& row : value.at("paths")) result.motions.push_back(motion(row));
        if(value.contains("followers")) {
            const auto& followers = value.at("followers");
            result.partyFollowers = followers.value("kind", std::string{}) == "party";
            if(followers.contains("ids"))
                for(const auto& id : followers.at("ids")) result.followerIds.push_back(id.get<unsigned>());
        }
        if(value.contains("outcomes")) {
            result.battleVictory = value.at("outcomes").at("victory").get<std::string>();
            result.battleDefeat = value.at("outcomes").at("defeat").get<std::string>();
        }
        if(value.contains("party_source")) result.battleBackup = value.at("party_source") == "backup";
    if(result.op == StoryOp::Battle && value.contains("value")) {
        result.battleKind = StoryBattleKind::Formation;
        result.battleId = uint16_t(value.at("value").get<unsigned>());
    }
        const auto executor = storyOperationExecutor(result.op);
        if(executor == StoryExecutor::Event) return EventInstruction{ std::move(result) };
        if(executor == StoryExecutor::Scene) return SceneInstruction{ std::move(result) };
        return ControlInstruction{ std::move(result) };
    } catch(const std::exception& error) {
        throw std::runtime_error("fixture instruction " + value.dump() + ": " + error.what());
    }
}

inline std::vector<StoryParticipant> participants(const Json& value) {
    std::vector<StoryParticipant> result;
    for(const auto& row : value.at("participants")) {
        StoryParticipant participant;
        participant.when =
            std::make_shared<const ConditionExpr>(ConditionExpr{ ConstantCondition{ row.at("when").get<bool>() } });
        const auto& operation = row.at("operation");
        if(operation.at("op") == "place_actor")
            participant.placement = story_fixture_detail::placement(operation);
        else
            participant.movement = story_fixture_detail::motion(operation);
        result.push_back(std::move(participant));
    }
    return result;
}

inline EventInstruction event(const Json& value) { return std::get<EventInstruction>(instruction(value)); }

inline SceneInstruction scene(const Json& value) { return std::get<SceneInstruction>(instruction(value)); }

inline Condition condition(const Json& value) {
    if(value.is_boolean())
        return std::make_shared<const ConditionExpr>(ConditionExpr{ ConstantCondition{ value.get<bool>() } });
    const auto row = value.begin();
    const auto& op = row.key();
    const auto& argument = row.value();
    if(op == "state") {
        StateCondition state;
        state.name = argument.at("name").get<std::string>();
        if(argument.contains("equals"))
            state.equals = argument.at("equals").get<uint64_t>();
        else
            state.atLeast = argument.at("at_least").get<uint64_t>();
        return std::make_shared<const ConditionExpr>(ConditionExpr{ std::move(state) });
    }
    if(op == "item")
        return std::make_shared<const ConditionExpr>(ConditionExpr{
            ItemCondition{ argument.at("id").get<unsigned>(), argument.at("at_least").get<unsigned>() } });
    if(op == "flag")
        return std::make_shared<const ConditionExpr>(ConditionExpr{ FlagCondition{ argument.get<std::string>() } });
    if(op == "building_state")
        return std::make_shared<const ConditionExpr>(ConditionExpr{
            BuildingCondition{ argument.at("building").get<std::string>(), argument.at("part").get<std::string>(),
                               argument.at("state").get<std::string>() } });
    if(op == "not") return std::make_shared<const ConditionExpr>(ConditionExpr{ NotCondition{ condition(argument) } });
    if(op == "all" || op == "any") {
        std::vector<Condition> children;
        for(const auto& child : argument) children.push_back(condition(child));
        if(op == "all")
            return std::make_shared<const ConditionExpr>(ConditionExpr{ AllCondition{ std::move(children) } });
        return std::make_shared<const ConditionExpr>(ConditionExpr{ AnyCondition{ std::move(children) } });
    }
    if(op == "in_party" || op == "active")
        return std::make_shared<const ConditionExpr>(
            ConditionExpr{ PartyCondition{ argument.get<unsigned>(), op == "active" } });
    throw std::runtime_error("Unsupported fixture condition");
}
} // namespace tt::test
