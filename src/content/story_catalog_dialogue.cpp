#include "story_catalog_internal.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
namespace story_decode {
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

unsigned number(const Json& value, const std::string& location, unsigned maximum) {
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

void fields(const Json& value, const std::set<std::string>& required, const std::set<std::string>& optional,
            const std::string& location) {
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
            state.equals = json_checks::bounded(argument.at("equals"), UINT64_MAX);
        else
            state.atLeast = json_checks::bounded(argument.at("at_least"), UINT64_MAX);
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
    if(value.contains("id"))
        result.id = number(value.at("id"), location + ".id",
                           result.kind == StoryReward::Kind::Tactic ? UINT32_MAX : UINT16_MAX);
    if(result.kind == StoryReward::Kind::Cash) result.amount = json_checks::positive(value.at("amount"), UINT64_MAX);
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

} // namespace story_decode
using namespace story_decode;
using namespace std::string_literals;
Condition decodeCondition(const Json& value, const std::string& location) { return condition(value, location); }
} // namespace tt
