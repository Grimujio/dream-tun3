#include "story_catalog_internal.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/scene/motion.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
namespace story_decode {
using namespace std::string_literals;
StoryOp opcode(const std::string& name, const std::string& location) {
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
        { "condition", StoryOp::Condition },
        { "branch_choice", StoryOp::BranchChoice },
        { "branch_facing", StoryOp::BranchFacing },
        { "branch_flag_count", StoryOp::BranchFlagCount },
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
        { "invalid", StoryOp::Invalid },
        { "jump", StoryOp::Jump },
        { "label", StoryOp::Label },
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
        { "unsupported", StoryOp::Unsupported },
        { "wait", StoryOp::Wait },
        { "walk_leader", StoryOp::WalkLeader }
    };
    const auto found = values.find(name);
    if(found == values.end()) invalid(location, "unknown operation " + name);
    return found->second;
}

StoryOperation operation(const Json& value, const std::string& location) {
    if(!value.is_object() || !value.contains("op")) invalid(location, "expected an operation object");
    StoryOperation result;
    result.op = opcode(text(value.at("op"), location + ".op"), location);
    if(value.contains("next")) result.next = text(value.at("next"), location + ".next");
    const auto stringField = [&](const char* name) {
        if(value.contains(name)) return text(value.at(name), location + "." + name);
        return std::string{};
    };
    const auto unsignedField = [&](const char* name, unsigned maximum = 0xffffffffu) {
        return value.contains(name) ? number(value.at(name), location + "." + name, maximum) : 0u;
    };
    const auto boolField = [&](const char* name) {
        return value.contains(name) && value.at(name).is_boolean() && value.at(name).get<bool>();
    };
    result.yes = stringField("yes");
    result.no = stringField("no");
    result.success = stringField("success");
    result.failure = stringField("failure");
    result.dialogue = stringField("dialogue");
    result.key = stringField("key");
    result.group = stringField("group");
    result.stage = stringField("stage");
    result.building = stringField("building");
    result.part = stringField("part");
    result.action = stringField("action");
    result.actor = stringField("actor");
    result.direction = stringField("direction");
    result.effect = stringField("effect");
    result.policy = stringField("policy");
    result.mode = stringField("mode");
    result.space = stringField("space");
    result.object = stringField("object");
    result.shop = stringField("shop");
    result.reason = stringField("reason");
    if(result.op == StoryOp::SetVariable || result.op == StoryOp::IncrementVariable)
        result.counterValue = json_checks::bounded(value.at("value"), UINT64_MAX);
    else
        result.value = unsignedField("value");
    result.x = unsignedField("x");
    result.y = unsignedField("y");
    result.phase = unsignedField("phase", 30);
    result.map = unsignedField("map", 65535);
    result.visual = unsignedField("visual", 65535);
    result.mask = unsignedField("mask", 255);
    result.rate = unsignedField("rate", 255);
    result.sound = unsignedField("sound", 65535);
    if(value.contains("pose")) result.pose = uint8_t(number(value.at("pose"), location + ".pose", 16));
    result.enabled = boolField("enabled");
    result.visible = boolField("visible");
    result.await = boolField("await");
    result.asynchronous = boolField("asynchronous");
    result.frozen = boolField("frozen");
    result.followFormation = boolField("follow_formation");
    result.inheritLeader = boolField("inherit_leader");
    result.choice = boolField("choice");
    result.fromBackup = boolField("from_backup");
    result.hideParty = boolField("hide_party");

    switch(result.op) {
    case StoryOp::Condition: result.when = condition(value.at("when"), location + ".when"); break;
    case StoryOp::BranchFacing: {
        const auto& targets = value.at("targets");
        fields(targets, {}, { "north", "south", "west", "east" }, location + ".targets");
        if(targets.contains("north")) result.facingTargets[0] = text(targets.at("north"), location + ".north");
        if(targets.contains("south")) result.facingTargets[1] = text(targets.at("south"), location + ".south");
        if(targets.contains("west")) result.facingTargets[2] = text(targets.at("west"), location + ".west");
        if(targets.contains("east")) result.facingTargets[3] = text(targets.at("east"), location + ".east");
        break;
    }
    case StoryOp::BranchFlagCount: {
        const auto& flags = value.at("flags");
        if(!flags.is_array() || flags.empty() || flags.size() > 255)
            invalid(location + ".flags", "expected a bounded array");
        for(const auto& flag : flags) result.flags.push_back(text(flag, location + ".flags"));
        const auto& targets = value.at("targets");
        if(!targets.is_object()) invalid(location + ".targets", "expected an object");
        for(const auto& row : targets.items()) {
            const auto key = std::stoul(row.key());
            if(std::to_string(key) != row.key() || key > flags.size())
                invalid(location, "invalid counted branch target");
            result.countedTargets.emplace(unsigned(key), text(row.value(), location + ".targets"));
        }
        break;
    }
    case StoryOp::Battle:
        if(value.contains("value")) {
            result.battleKind = StoryBattleKind::Formation;
            result.battleId = uint16_t(unsignedField("value", 65535));
        }
        result.battleBackup = value.contains("party_source") && text(value.at("party_source"), location) == "backup";
        if(value.contains("outcomes")) {
            fields(value.at("outcomes"), { "victory", "defeat" }, {}, location + ".outcomes");
            result.battleVictory = text(value.at("outcomes").at("victory"), location + ".outcomes.victory");
            result.battleDefeat = text(value.at("outcomes").at("defeat"), location + ".outcomes.defeat");
        }
        break;
    case StoryOp::GrantItem: result.value = unsignedField("value", 65535); break;
    case StoryOp::Reward:
    case StoryOp::Treasure:
    case StoryOp::SelectPartyTactic: result.reward = reward(value.at("reward"), location + ".reward"); break;
    case StoryOp::SetFormation:
    case StoryOp::AssembleFormation:
        result.members = {};
        for(const auto& member : value.at("members")) result.members.push_back(number(member, location + ".members"));
        if(value.contains("retain"))
            for(const auto& member : value.at("retain")) result.retain.push_back(number(member, location + ".retain"));
        break;
    case StoryOp::CastActors:
        for(const auto& row : value.at("operations"))
            result.placements.push_back(placement(row, location + ".operations"));
        break;
    case StoryOp::StageRoles:
        for(const auto& row : value.at("actors")) result.placements.push_back(placement(row, location + ".actors"));
        if(value.contains("participants"))
            for(const auto& row : value.at("participants"))
                result.participants.push_back(participant(row, location + ".participants"));
        break;
    case StoryOp::MoveActors:
        result.speed = unsignedField("speed", maximumSceneMotionSpeed);
        for(const auto& row : value.at("targets")) result.motions.push_back(motionTarget(row, location + ".targets"));
        if(value.contains("animation")) {
            const auto& animation = value.at("animation");
            fields(animation, { "freeze_grid", "disabled", "alternate" }, {}, location + ".animation");
            result.freezeGridAnimation = boolean(animation.at("freeze_grid"), location + ".animation.freeze_grid");
            for(const auto& row : animation.at("disabled"))
                result.disabledAnimation.push_back(text(row, location + ".animation.disabled"));
            for(const auto& row : animation.at("alternate"))
                result.alternateAnimation.push_back(text(row, location + ".animation.alternate"));
        }
        break;
    case StoryOp::MoveRoles:
        result.speed = unsignedField("speed", maximumSceneMotionSpeed);
        for(const auto& row : value.at("paths")) result.motions.push_back(motionTarget(row, location + ".paths"));
        if(value.contains("participants"))
            for(const auto& row : value.at("participants"))
                result.participants.push_back(participant(row, location + ".participants"));
        break;
    case StoryOp::ActorReaction:
        for(const auto& row : value.at("targets"))
            result.actorTargets.push_back(actorTarget(row, location + ".targets"));
        break;
    case StoryOp::ActorState:
    case StoryOp::ReleaseActors:
        for(const auto& row : value.at("targets"))
            result.actorTargets.push_back(actorTarget(row, location + ".targets"));
        break;
    case StoryOp::Reaction:
        for(const auto& row : value.at("actors")) result.actors.push_back(text(row, location + ".actors"));
        break;
    case StoryOp::EndStage: result.actor = stringField("anchor_actor"); break;
    case StoryOp::PixelWalkAnimation:
        for(const auto& row : value.at("disabled_roles"))
            result.roles.push_back(text(row, location + ".disabled_roles"));
        break;
    case StoryOp::SetActorVisibility:
        for(const auto& row : value.at("hidden_actors")) result.roles.push_back(text(row, location + ".hidden_actors"));
        break;
    case StoryOp::SetNpcVisibility:
        result.map = unsignedField("map", 65535);
        for(const auto& row : value.at("visible")) result.visibleActors.push_back(text(row, location + ".visible"));
        break;
    case StoryOp::SetConversation:
        result.group = stringField("group");
        result.stage = stringField("stage");
        break;
    case StoryOp::SetProgress:
    case StoryOp::ClearProgress:
    case StoryOp::ToggleProgress: result.key = stringField("flag"); break;
    case StoryOp::BuildingCommand: break;
    case StoryOp::SceneObject: result.visible = boolField("visible"); break;
    case StoryOp::SceneSequence:
        result.enabled = boolField("enabled");
        result.phase = unsignedField("phase", 30);
        break;
    case StoryOp::WalkLeader: {
        result.speed = unsignedField("speed", maximumSceneMotionSpeed);
        const auto& followers = value.at("followers");
        fields(followers, { "kind" }, { "ids" }, location + ".followers");
        const auto kind = text(followers.at("kind"), location + ".followers.kind");
        if(kind == "party")
            result.partyFollowers = true;
        else if(kind == "selected")
            for(const auto& id : followers.at("ids"))
                result.followerIds.push_back(number(id, location + ".followers.ids"));
        else
            invalid(location, "unknown walk follower kind");
        result.await = boolField("await_arrival");
        break;
    }
    case StoryOp::PanCamera:
        result.x = unsignedField("x", 65535);
        result.y = unsignedField("y", 65535);
        result.speed = unsignedField("speed", 4);
        result.asynchronous = boolField("asynchronous");
        result.policy = stringField("policy");
        break;
    case StoryOp::FadeSettings:
        result.mask = unsignedField("mask", 255);
        result.rate = unsignedField("rate", 255);
        break;
    case StoryOp::PrepareScene:
        result.map = unsignedField("map", 65535);
        result.visual = unsignedField("visual", 65535);
        break;
    case StoryOp::FullScreenMessage:
    case StoryOp::RecruitCharacter: result.value = unsignedField("value", UINT32_MAX); break;
    case StoryOp::InnRestore:
    case StoryOp::RestoreHealth:
    case StoryOp::Music:
    case StoryOp::Sound: result.value = unsignedField("value", 65535); break;
    case StoryOp::SetWalkSpeed: result.value = unsignedField("value", maximumSceneMotionSpeed); break;
    case StoryOp::StepActor: result.direction = stringField("direction"); break;
    case StoryOp::Invalid:
    case StoryOp::Unsupported:
        if(result.reason.empty()) invalid(location, "invalid node needs a reason");
        break;
    default: break;
    }
    return result;
}

StoryInstruction instruction(const Json& value, const std::string& location) {
    auto parsed = operation(value, location);
    const auto executor = storyOperationExecutor(parsed.op);
    if(executor == StoryExecutor::Control) return ControlInstruction{ std::move(parsed) };
    if(executor == StoryExecutor::Event) return EventInstruction{ std::move(parsed) };
    return SceneInstruction{ std::move(parsed) };
}

const StoryOperation& operationOf(const StoryInstruction& value) {
    return std::visit([](const auto& row) -> const StoryOperation& { return row.operation; }, value);
}

bool isNode(const std::map<std::string, StoryInstruction>& nodes, const std::string& name) {
    return nodes.find(name) != nodes.end();
}

void checkNode(const std::map<std::string, StoryInstruction>& nodes, const std::string& name,
               const std::string& location) {
    if(!name.empty() && !isNode(nodes, name)) invalid(location, "unknown node " + name);
}
} // namespace story_decode
const char* storyOperationName(StoryOp op) {
    switch(op) {
    case StoryOp::ActorReaction: return "actor_reaction";
    case StoryOp::ActorState: return "actor_state";
    case StoryOp::AssembleFormation: return "assemble_formation";
    case StoryOp::AwaitCamera: return "await_camera";
    case StoryOp::Battle: return "battle";
    case StoryOp::BuildingCommand: return "building_command";
    case StoryOp::Cancel: return "cancel";
    case StoryOp::CastActors: return "cast_actors";
    case StoryOp::ClearProgress: return "clear_progress";
    case StoryOp::CommitScene: return "commit_scene";
    case StoryOp::Condition: return "condition";
    case StoryOp::BranchChoice: return "branch_choice";
    case StoryOp::BranchFacing: return "branch_facing";
    case StoryOp::BranchFlagCount: return "branch_flag_count";
    case StoryOp::Credits: return "credits";
    case StoryOp::End: return "end";
    case StoryOp::EndStage: return "end_stage";
    case StoryOp::EndingCard: return "ending_card";
    case StoryOp::FadeFromWhite: return "fade_from_white";
    case StoryOp::FadeIn: return "fade_in";
    case StoryOp::FadeOut: return "fade_out";
    case StoryOp::FadeSettings: return "fade_settings";
    case StoryOp::FadeWhite: return "fade_white";
    case StoryOp::FallingEffect: return "falling_effect";
    case StoryOp::FieldWave: return "field_wave";
    case StoryOp::Flash: return "flash";
    case StoryOp::FullScreenMessage: return "full_screen_message";
    case StoryOp::GrantItem: return "grant_item";
    case StoryOp::GridWalkAnimation: return "grid_walk_animation";
    case StoryOp::IncrementConversation: return "increment_conversation";
    case StoryOp::IncrementVariable: return "increment_variable";
    case StoryOp::InnRestore: return "inn_restore";
    case StoryOp::Invalid: return "invalid";
    case StoryOp::Jump: return "jump";
    case StoryOp::Label: return "label";
    case StoryOp::Message: return "message";
    case StoryOp::MoveActors: return "move_actors";
    case StoryOp::MoveRoles: return "move_roles";
    case StoryOp::Music: return "music";
    case StoryOp::PalettePulse: return "palette_pulse";
    case StoryOp::PanCamera: return "pan_camera";
    case StoryOp::PixelWalkAnimation: return "pixel_walk_animation";
    case StoryOp::PositionActor: return "position_actor";
    case StoryOp::PrepareScene: return "prepare_scene";
    case StoryOp::Reaction: return "reaction";
    case StoryOp::RecruitCharacter: return "recruit_character";
    case StoryOp::ReleaseActors: return "release_actors";
    case StoryOp::ReleaseCast: return "release_cast";
    case StoryOp::RememberFormation: return "remember_formation";
    case StoryOp::RemoveActor: return "remove_actor";
    case StoryOp::RequestMapMusic: return "request_map_music";
    case StoryOp::RestoreFormation: return "restore_formation";
    case StoryOp::RestoreHealth: return "restore_health";
    case StoryOp::Reward: return "reward";
    case StoryOp::SceneObject: return "scene_object";
    case StoryOp::SceneSequence: return "scene_sequence";
    case StoryOp::ScreenOverlay: return "screen_overlay";
    case StoryOp::SelectPartyTactic: return "select_party_tactic";
    case StoryOp::SetActorVisibility: return "set_actor_visibility";
    case StoryOp::SetConversation: return "set_conversation";
    case StoryOp::SetFormation: return "set_formation";
    case StoryOp::SetNpcVisibility: return "set_npc_visibility";
    case StoryOp::SetPose: return "set_pose";
    case StoryOp::SetProgress: return "set_progress";
    case StoryOp::SetVariable: return "set_variable";
    case StoryOp::SetWalkSpeed: return "set_walk_speed";
    case StoryOp::Shop: return "shop";
    case StoryOp::Sound: return "sound";
    case StoryOp::StageRoles: return "stage_roles";
    case StoryOp::StepActor: return "step_actor";
    case StoryOp::TogglePalettePulse: return "toggle_palette_pulse";
    case StoryOp::ToggleProgress: return "toggle_progress";
    case StoryOp::ToggleScreenOverlay: return "toggle_screen_overlay";
    case StoryOp::Treasure: return "treasure";
    case StoryOp::Unsupported: return "unsupported";
    case StoryOp::Wait: return "wait";
    case StoryOp::WalkLeader: return "walk_leader";
    }
    return "unknown";
}

StoryExecutor storyOperationExecutor(StoryOp op) {
    switch(op) {
    case StoryOp::BuildingCommand:
    case StoryOp::ClearProgress:
    case StoryOp::EndStage:
    case StoryOp::GridWalkAnimation:
    case StoryOp::IncrementConversation:
    case StoryOp::MoveRoles:
    case StoryOp::PixelWalkAnimation:
    case StoryOp::PositionActor:
    case StoryOp::Reaction:
    case StoryOp::RemoveActor:
    case StoryOp::SetActorVisibility:
    case StoryOp::SetConversation:
    case StoryOp::SetNpcVisibility:
    case StoryOp::SetPose:
    case StoryOp::SetProgress:
    case StoryOp::StageRoles:
    case StoryOp::StepActor:
    case StoryOp::ToggleProgress: return StoryExecutor::Scene;
    case StoryOp::End:
    case StoryOp::Jump:
    case StoryOp::Label:
    case StoryOp::Condition:
    case StoryOp::BranchChoice:
    case StoryOp::BranchFacing:
    case StoryOp::BranchFlagCount:
    case StoryOp::Invalid:
    case StoryOp::Unsupported: return StoryExecutor::Control;
    default: return StoryExecutor::Event;
    }
}
} // namespace tt
