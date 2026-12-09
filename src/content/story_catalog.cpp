#include "tt/content/story_catalog.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
using namespace std::string_literals;

[[noreturn]] void invalid(const std::string& location, const std::string& message) {
    throw std::runtime_error(location + ": " + message);
}

const std::string& text(const Json& value, const std::string& location) {
    try {
        if(!value.is_string()) invalid(location, "expected a string");
        return value.get_ref<const std::string&>();
    } catch(const Json::exception& error) { invalid(location, error.what()); }
}

unsigned number(const Json& value, const std::string& location, unsigned maximum = 0xffffffffu) {
    static_cast<void>(location);
    return unsigned(json_checks::bounded(value, maximum));
}

uint8_t facingIndex(const std::string& value, const std::string& location) {
    if(value == "north") return 0;
    if(value == "south") return 1;
    if(value == "west") return 2;
    if(value == "east") return 3;
    invalid(location, "unknown facing");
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

Condition condition(const Json& value, const std::string& location) {
    if(value.is_boolean())
        return std::make_shared<const ConditionExpr>(ConditionExpr{ ConstantCondition{ value.get<bool>() } });
    if(!value.is_object() || value.size() != 1) invalid(location, "invalid condition");
    const auto row = value.begin();
    const auto& op = row.key();
    const auto& argument = row.value();
    if(op == "state") {
        fields(argument, { "name" }, { "equals", "at_least" }, location);
        if(argument.contains("equals") == argument.contains("at_least"))
            invalid(location, "state needs one comparison");
        StateCondition state;
        state.name = text(argument.at("name"), location + ".name");
        if(argument.contains("equals"))
            state.equals = number(argument.at("equals"), location + ".equals", 65535);
        else
            state.atLeast = number(argument.at("at_least"), location + ".at_least", 65535);
        return std::make_shared<const ConditionExpr>(ConditionExpr{ std::move(state) });
    }
    if(op == "item") {
        fields(argument, { "id", "at_least" }, {}, location);
        return std::make_shared<const ConditionExpr>(
            ConditionExpr{ ItemCondition{ number(argument.at("id"), location + ".id", 65535),
                                          number(argument.at("at_least"), location + ".at_least", 65535) } });
    }
    if(op == "flag")
        return std::make_shared<const ConditionExpr>(ConditionExpr{ FlagCondition{ text(argument, location) } });
    if(op == "building_state") {
        fields(argument, { "building", "part", "state" }, {}, location);
        BuildingCondition result{ text(argument.at("building"), location + ".building"),
                                  text(argument.at("part"), location + ".part"),
                                  text(argument.at("state"), location + ".state") };
        if(result.state != "open" && result.state != "closed") invalid(location, "unknown building state");
        return std::make_shared<const ConditionExpr>(ConditionExpr{ std::move(result) });
    }
    if(op == "not")
        return std::make_shared<const ConditionExpr>(ConditionExpr{ NotCondition{ condition(argument, location) } });
    if(op == "all" || op == "any") {
        if(!argument.is_array() || argument.empty() || argument.size() > 16)
            invalid(location, "invalid condition list");
        std::vector<Condition> children;
        for(size_t i = 0; i < argument.size(); ++i)
            children.push_back(condition(argument.at(i), location + "/" + std::to_string(i)));
        if(op == "all")
            return std::make_shared<const ConditionExpr>(ConditionExpr{ AllCondition{ std::move(children) } });
        return std::make_shared<const ConditionExpr>(ConditionExpr{ AnyCondition{ std::move(children) } });
    }
    if(op == "in_party" || op == "active")
        return std::make_shared<const ConditionExpr>(
            ConditionExpr{ PartyCondition{ number(argument, location, 65535), op == "active" } });
    invalid(location, "unknown condition " + op);
}

StoryReward reward(const Json& value, const std::string& location) {
    fields(value, { "kind" }, { "id", "amount" }, location);
    StoryReward result;
    const auto kind = text(value.at("kind"), location + ".kind");
    if(kind == "item")
        result.kind = StoryReward::Kind::Item;
    else if(kind == "tactic")
        result.kind = StoryReward::Kind::Tactic;
    else if(kind == "cash")
        result.kind = StoryReward::Kind::Cash;
    else if(kind == "key")
        result.kind = StoryReward::Kind::Key;
    else
        invalid(location, "unknown reward kind");
    if(value.contains("id")) result.id = number(value.at("id"), location + ".id", 65535);
    if(value.contains("amount")) result.amount = number(value.at("amount"), location + ".amount", 0xffffffffu);
    if(result.kind != StoryReward::Kind::Cash && !value.contains("id")) invalid(location, "reward needs an id");
    return result;
}

StoryActorReference reference(const Json& value, const std::string& location) {
    fields(value, { "kind", "id" }, {}, location);
    StoryActorReference result;
    const auto kind = text(value.at("kind"), location + ".kind");
    if(kind == "character")
        result.kind = StoryActorReference::Kind::Character;
    else if(kind == "npc")
        result.kind = StoryActorReference::Kind::Npc;
    else
        invalid(location, "unknown actor reference kind");
    result.id = number(value.at("id"), location + ".id");
    return result;
}

StoryPlacement placement(const Json& value, const std::string& location) {
    fields(value, { "actor", "reference", "position" }, { "op", "conversation", "role", "layout", "follows_party" },
           location);
    StoryPlacement result;
    result.actor = text(value.at("actor"), location + ".actor");
    result.reference = reference(value.at("reference"), location + ".reference");
    const auto& at = value.at("position");
    if(!at.is_array() || at.size() != 3) invalid(location + ".position", "expected x, y and pose");
    result.x = signedNumber(at.at(0), location + ".position.x", -1048576, 1048576);
    result.y = signedNumber(at.at(1), location + ".position.y", -1048576, 1048576);
    result.pose = uint8_t(number(at.at(2), location + ".position.pose", 16));
    if(value.contains("conversation")) result.conversation = text(value.at("conversation"), location + ".conversation");
    if(value.contains("role")) result.role = text(value.at("role"), location + ".role");
    if(value.contains("layout")) result.layout = text(value.at("layout"), location + ".layout");
    if(value.contains("follows_party"))
        result.followsParty = boolean(value.at("follows_party"), location + ".follows_party");
    return result;
}

StoryActorTarget actorTarget(const Json& value, const std::string& location) {
    fields(value, { "actor" }, { "lifetime", "reference", "position", "pose" }, location);
    StoryActorTarget result;
    result.actor = text(value.at("actor"), location + ".actor");
    if(value.contains("lifetime")) {
        if(text(value.at("lifetime"), location + ".lifetime") != "layout")
            invalid(location, "unsupported actor lifetime");
        result.layoutLifetime = true;
    }
    if(value.contains("reference")) result.reference = reference(value.at("reference"), location + ".reference");
    if(value.contains("position")) {
        const auto& at = value.at("position");
        if(!at.is_array() || at.size() != 2) invalid(location + ".position", "expected x and y");
        result.position = std::array<int, 2>{ signedNumber(at.at(0), location + ".position.x", -1048576, 1048576),
                                              signedNumber(at.at(1), location + ".position.y", -1048576, 1048576) };
    }
    if(value.contains("pose")) result.pose = uint8_t(number(value.at("pose"), location + ".pose", 16));
    if(!result.position && !result.pose) invalid(location, "actor target needs a position or pose");
    return result;
}

StoryMotionTarget motionTarget(const Json& value, const std::string& location) {
    const auto& at = value.at("position");
    if(!at.is_array() || at.size() != 3) invalid(location + ".position", "expected x, y and pose");
    return { text(value.at("actor"), location + ".actor"),
             signedNumber(at.at(0), location + ".position.x", -1048576, 1048576),
             signedNumber(at.at(1), location + ".position.y", -1048576, 1048576),
             uint8_t(number(at.at(2), location + ".position.pose", 16)) };
}

StoryParticipant participant(const Json& value, const std::string& location) {
    fields(value, { "when", "operation" }, {}, location);
    StoryParticipant result;
    result.when = condition(value.at("when"), location + ".when");
    const auto& operation = value.at("operation");
    const auto op = text(operation.at("op"), location + ".operation.op");
    if(op == "place_actor")
        result.placement = placement(operation, location + ".operation");
    else if(op == "move_actor")
        result.movement = motionTarget(operation, location + ".operation");
    else
        invalid(location + ".operation", "unsupported participant operation");
    return result;
}

StoryDialogueToken token(const Json& value, const std::string& location) {
    fields(value, { "type" }, { "value" }, location);
    StoryDialogueToken result;
    const auto type = text(value.at("type"), location + ".type");
    if(type == "authored_glyph") {
        result.kind = StoryDialogueToken::Kind::Glyph;
        result.value = int(number(value.at("value"), location + ".value", 0x10ffff));
    } else if(type == "newline") {
        result.kind = StoryDialogueToken::Kind::Newline;
    } else if(type == "speed") {
        result.kind = StoryDialogueToken::Kind::Speed;
        result.value = int(number(value.at("value"), location + ".value", 255));
    } else if(type == "ink_toggle") {
        result.kind = StoryDialogueToken::Kind::InkToggle;
    } else {
        invalid(location, "unknown dialogue token");
    }
    return result;
}

StoryDialogueSegment segment(const Json& value, const std::string& location) {
    fields(value, { "tokens", "end_action" }, { "speaker", "event" }, location);
    StoryDialogueSegment result;
    if(value.contains("speaker")) result.speaker = text(value.at("speaker"), location + ".speaker");
    const auto action = text(value.at("end_action"), location + ".end_action");
    if(action == "next")
        result.endAction = DialogueEndAction::NextSegment;
    else if(action == "close")
        result.endAction = DialogueEndAction::Close;
    else if(action == "choice")
        result.endAction = DialogueEndAction::Choice;
    else if(action == "event") {
        result.endAction = DialogueEndAction::TriggerEvent;
        if(!value.contains("event")) invalid(location + ".event", "missing event number");
        result.endEvent = number(value.at("event"), location + ".event", 65535);
        if(!result.endEvent) invalid(location + ".event", "event number must be positive");
    } else {
        invalid(location + ".end_action", "unknown dialogue end action");
    }
    if(result.endAction != DialogueEndAction::TriggerEvent && value.contains("event"))
        invalid(location + ".event", "only an event end action carries an event number");
    const auto& tokens = value.at("tokens");
    if(!tokens.is_array()) invalid(location + ".tokens", "expected an array");
    for(size_t i = 0; i < tokens.size(); ++i)
        result.tokens.push_back(token(tokens.at(i), location + "/tokens/" + std::to_string(i)));
    return result;
}

StoryContinuationTarget continuationTarget(const Json& value, const std::string& location) {
    if(value.is_string()) return { text(value, location), {} };
    fields(value, { "regions" }, {}, location);
    const auto& regions = value.at("regions");
    if(!regions.is_object()) invalid(location + ".regions", "expected an object");
    StoryContinuationTarget result;
    for(const auto& row : regions.items()) {
        const auto map = std::stoul(row.key());
        if(std::to_string(map) != row.key() || map > 65535) invalid(location, "invalid map identity");
        result.regions.emplace(unsigned(map), text(row.value(), location + "/" + row.key()));
    }
    return result;
}

StoryDialogue decodeDialogue(const Json& value, const std::string& location) {
    StoryDialogue result;
    const auto& segments = value.at("segments");
    if(!segments.is_array()) invalid(location + ".segments", "expected an array");
    for(size_t i = 0; i < segments.size(); ++i)
        result.segments.push_back(segment(segments.at(i), location + "/segments/" + std::to_string(i)));
    if(value.contains("variants")) {
        const auto& variants = value.at("variants");
        if(!variants.is_array()) invalid(location + ".variants", "expected an array");
        for(size_t i = 0; i < variants.size(); ++i) {
            const auto& row = variants.at(i);
            fields(row, { "when", "mode", "before", "segments" }, {}, location + "/variants/" + std::to_string(i));
            StoryDialogueVariant variant;
            variant.when = condition(row.at("when"), location + "/variants/" + std::to_string(i) + "/when");
            const auto mode = text(row.at("mode"), location + "/variants/" + std::to_string(i) + "/mode");
            if(mode == "insert")
                variant.mode = StoryDialogueVariant::Mode::Insert;
            else if(mode == "replace")
                variant.mode = StoryDialogueVariant::Mode::Replace;
            else
                invalid(location, "unknown dialogue variant mode");
            variant.before = number(row.at("before"), location + "/variants/" + std::to_string(i) + "/before", 255);
            const auto& rows = row.at("segments");
            if(!rows.is_array()) invalid(location, "dialogue variant segments must be an array");
            for(size_t j = 0; j < rows.size(); ++j)
                variant.segments.push_back(segment(rows.at(j), location + "/variants/" + std::to_string(i) +
                                                                   "/segments/" + std::to_string(j)));
            result.variants.push_back(std::move(variant));
        }
    }
    if(value.contains("continuation")) {
        const auto& row = value.at("continuation");
        fields(row, {}, { "next", "yes", "no" }, location + ".continuation");
        StoryDialogueContinuation continuation;
        if(row.contains("next"))
            continuation.next = continuationTarget(row.at("next"), location + ".continuation.next");
        if(row.contains("yes")) continuation.yes = continuationTarget(row.at("yes"), location + ".continuation.yes");
        if(row.contains("no")) continuation.no = continuationTarget(row.at("no"), location + ".continuation.no");
        if(!continuation.next && !continuation.yes && !continuation.no)
            invalid(location, "empty dialogue continuation");
        result.continuation = std::move(continuation);
    }
    if(result.segments.empty()) invalid(location, "dialogue has no segments");
    return result;
}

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
        { "restore_party", StoryOp::RestoreParty },
        { "reward", StoryOp::Reward },
        { "scene_object", StoryOp::SceneObject },
        { "scene_sequence", StoryOp::SceneSequence },
        { "screen_overlay", StoryOp::ScreenOverlay },
        { "select_party_tactic", StoryOp::SelectPartyTactic },
        { "set_conversation", StoryOp::SetConversation },
        { "set_formation", StoryOp::SetFormation },
        { "set_hidden_party", StoryOp::SetHiddenParty },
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
    result.value = unsignedField("value");
    result.x = unsignedField("x");
    result.y = unsignedField("y");
    result.speed = unsignedField("speed", 4);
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
        result.speed = unsignedField("speed", 4);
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
        result.speed = unsignedField("speed", 4);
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
    case StoryOp::PixelWalkAnimation:
        for(const auto& row : value.at("disabled_roles"))
            result.roles.push_back(text(row, location + ".disabled_roles"));
        break;
    case StoryOp::SetHiddenParty:
        for(const auto& row : value.at("hidden_roles")) result.roles.push_back(text(row, location + ".hidden_roles"));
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
    case StoryOp::InnRestore:
    case StoryOp::RestoreHealth:
    case StoryOp::RecruitCharacter:
    case StoryOp::SetWalkSpeed:
    case StoryOp::Music:
    case StoryOp::Sound: result.value = unsignedField("value", 65535); break;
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
} // namespace

Condition decodeCondition(const Json& value, const std::string& location) { return condition(value, location); }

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
    case StoryOp::RestoreParty: return "restore_party";
    case StoryOp::Reward: return "reward";
    case StoryOp::SceneObject: return "scene_object";
    case StoryOp::SceneSequence: return "scene_sequence";
    case StoryOp::ScreenOverlay: return "screen_overlay";
    case StoryOp::SelectPartyTactic: return "select_party_tactic";
    case StoryOp::SetConversation: return "set_conversation";
    case StoryOp::SetFormation: return "set_formation";
    case StoryOp::SetHiddenParty: return "set_hidden_party";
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
    case StoryOp::GridWalkAnimation:
    case StoryOp::IncrementConversation:
    case StoryOp::MoveRoles:
    case StoryOp::PixelWalkAnimation:
    case StoryOp::PositionActor:
    case StoryOp::Reaction:
    case StoryOp::RemoveActor:
    case StoryOp::RestoreParty:
    case StoryOp::SetConversation:
    case StoryOp::SetHiddenParty:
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

std::string StoryContinuationTarget::resolve(unsigned region) const {
    if(node) return *node;
    const auto found = regions.find(region);
    if(found == regions.end())
        throw std::runtime_error("Dialogue continuation has no target for map region " + std::to_string(region));
    return found->second;
}

StoryCatalog::StoryCatalog(const Content& content) {
    const ResourceBundle resources(content);
    const auto events = resources.jsonDocument("events.json");
    const auto npcDialogues = resources.jsonDocument("npc_dialogues.json");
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
    for(const auto& row : events->at("role_layouts").items())
        layouts.emplace(row.key(), text(row.value(), "role_layouts"));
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
        campaignState.emplace(row.key(), number(row.value(), "campaign/state", 65535));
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
    startValue.gold = number(start.at("gold"), "start/gold", 9999999);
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

std::string StoryCatalog::roleLayout(const std::string& role) const {
    const auto found = layouts.find(role);
    return found == layouts.end() ? std::string{} : found->second;
}
} // namespace tt
