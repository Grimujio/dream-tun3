#pragma once
#include <set>
#include "tt/content/story_catalog.hpp"

namespace tt::story_decode {
[[noreturn]] void invalid(const std::string& location, const std::string& message);
const std::string& text(const Json& value, const std::string& location);
unsigned number(const Json& value, const std::string& location, unsigned maximum = 0xffffffffu);
uint8_t facingIndex(const std::string& value, const std::string& location);
int signedNumber(const Json& value, const std::string& location, int minimum, int maximum);
bool boolean(const Json& value, const std::string& location);
void fields(const Json& value, const std::set<std::string>& required, const std::set<std::string>& optional = {},
            const std::string& location = {});
Condition condition(const Json& value, const std::string& location);
StoryReward reward(const Json& value, const std::string& location);
StoryActorReference reference(const Json& value, const std::string& location);
StoryPlacement placement(const Json& value, const std::string& location);
StoryActorTarget actorTarget(const Json& value, const std::string& location);
StoryMotionTarget motionTarget(const Json& value, const std::string& location);
StoryParticipant participant(const Json& value, const std::string& location);
StoryDialogueToken token(const Json& value, const std::string& location);
StoryDialogueSegment segment(const Json& value, const std::string& location);
StoryContinuationTarget continuationTarget(const Json& value, const std::string& location);
StoryDialogue decodeDialogue(const Json& value, const std::string& location);
StoryOp opcode(const std::string& name, const std::string& location);
StoryOperation operation(const Json& value, const std::string& location);
StoryInstruction instruction(const Json& value, const std::string& location);
const StoryOperation& operationOf(const StoryInstruction& value);
bool isNode(const std::map<std::string, StoryInstruction>& nodes, const std::string& name);
void checkNode(const std::map<std::string, StoryInstruction>& nodes, const std::string& name,
               const std::string& location);
} // namespace tt::story_decode
