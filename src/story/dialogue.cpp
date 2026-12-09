#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
namespace {
constexpr size_t dialogueLineCells = 16;
constexpr size_t dialoguePageLines = 3;
constexpr size_t dialoguePageCells = dialogueLineCells * dialoguePageLines;
} // namespace

void WorldSession::beginDialogueSegment() {
    const auto& segment = dialogue.profile->segments.at(dialogue.segment);
    if(segment.speakerId >= 0) dialogue.speaker = segment.speakerId;
    dialogue.token = 0;
    dialogue.opening = 1;
    dialogue.closing = false;
    dialogue.closeFrame = 0;
    dialogue.waiting = false;
    dialogue.choice = false;
    dialogue.glyphs.clear();
    dialogue.ink.clear();
    textInk = 15;
    dialogue.speed = dialogue.fromEvent ? 3 : 0;
    dialogue.placement = 0;
    if(const auto name = instances.forRole(SceneActorSource::Party, formationRole(0))) {
        const auto& player = instances.actor(*name).position;
        const int sx = player.x - camera.x(), sy = player.y - camera.y();
        dialogue.placement = (sy > 96 ? 1 : 0) | (sx <= 64 ? 2 : 0);
    } else if(!dialogue.fromEvent) {
        throw std::runtime_error("Dialogue has no leader");
    }
}

void WorldSession::startDialogue(const StoryDialogue& profile, bool fromEvent, const std::string& npcActor) {
    dialogue = WorldDialogue{};
    dialogue.profile = std::make_shared<const StoryDialogue>(profile);
    dialogue.fromEvent = fromEvent;
    dialogue.speed = fromEvent ? 3 : 0;
    dialogue.npcActor = npcActor;
    if(!npcActor.empty()) {
        const auto& npc = instances.actor(npcActor);
        if(npc.reference.kind != SceneActorKind::Npc) throw std::runtime_error("Dialogue speaker is not an NPC");
        dialogue.speaker = instances.renderActorId(npcActor);
        dialogue.previousPose = npc.position.pose();
        dialogue.previousDirection = int(npc.position.heading);
        auto position = npc.position;
        position.facing = oppositeFacing(leader().position.facing);
        position.frame = 0;
        position.jump = false;
        position.heading = ActorFacing::Keep;
        instances.setPosition(npcActor, std::move(position));
    }
    if(fromEvent) storyRuntime.ready = false;
    if(!motion.busy()) {
        if(const auto name = instances.forRole(SceneActorSource::Party, formationRole(0))) {
            auto pos = instances.actor(*name).position;
            if(pos.frame != 0) {
                pos.frame = 0;
                instances.setPosition(*name, std::move(pos));
            }
        }
    }
    beginDialogueSegment();
    flow = Flow::Dialogue;
}

void WorldSession::dialogueStep(InputActions pressed) {
    const bool confirm = pressed.has(InputAction::Confirm);
    if(dialogue.choice) {
        if(pressed.has(InputAction::North))
            storyRuntime.choice = StoryChoice::Yes;
        else if(pressed.has(InputAction::South))
            storyRuntime.choice = StoryChoice::No;
        if(!confirm) return;
        dialogue.choice = false;
        dialogue.closing = true;
        dialogue.closeFrame = 0;
        return;
    }
    if(dialogue.waiting) {
        if(!confirm) return;
        dialogue.waiting = false;
    }
    if(dialogue.closing) {
        if(++dialogue.closeFrame < 7) return;
        const auto& segment = dialogue.profile->segments.at(dialogue.segment);
        bool triggerEvent = false;
        switch(segment.endAction) {
        case DialogueEndAction::NextSegment:
            ++dialogue.segment;
            beginDialogueSegment();
            return;
        case DialogueEndAction::TriggerEvent: triggerEvent = true; break;
        case DialogueEndAction::Close:
        case DialogueEndAction::Choice: break;
        }
        flow = Flow::Field;
        dialogue.resultEvent = int(segment.endEvent);
        storyRuntime.ready = true;
        if(!dialogue.npcActor.empty()) {
            auto position = instances.actor(dialogue.npcActor).position;
            position.setPose(uint8_t(dialogue.previousPose));
            position.heading = facingFromIndex(unsigned(dialogue.previousDirection));
            instances.setPosition(dialogue.npcActor, std::move(position));
            if(dialogue.profile->continuation)
                continueNpcDialogue();
            else if(triggerEvent)
                storyRuntime.pendingEvent = eventEntrance(mapId, segment.endEvent);
        }
        return;
    }
    if(dialogue.opening) {
        if(++dialogue.opening >= 10) dialogue.opening = 0;
        return;
    }
    for(unsigned textTick = 0; textTick < 2; ++textTick) {
        if((frame * 2 + textTick) & unsigned(dialogue.speed)) continue;
        const auto& segment = dialogue.profile->segments.at(dialogue.segment);
        const auto& tokens = segment.tokens;
        bool emitted = false;
        for(unsigned budget = 0; budget < 256; ++budget) {
            if(dialogue.token >= int(tokens.size())) {
                switch(segment.endAction) {
                case DialogueEndAction::Choice:
                    dialogue.choice = true;
                    storyRuntime.choice = StoryChoice::None;
                    return;
                case DialogueEndAction::Close:
                case DialogueEndAction::NextSegment:
                case DialogueEndAction::TriggerEvent: break;
                }
                dialogue.closing = true;
                dialogue.closeFrame = 0;
                if(dialogue.glyphs.size() % dialoguePageCells) dialogue.waiting = true;
                return;
            }
            const auto& token = tokens.at(dialogue.token++);
            switch(token.kind) {
            case StoryDialogueToken::Kind::InkToggle: textInk = textInk == 15 ? 3 : 15; continue;
            case StoryDialogueToken::Kind::Speed: dialogue.speed = token.value; continue;
            case StoryDialogueToken::Kind::Newline:
                dialogue.glyphs.resize(
                    (dialogue.glyphs.size() + dialogueLineCells - 1) / dialogueLineCells * dialogueLineCells, 0);
                dialogue.ink.resize(dialogue.glyphs.size(), 15);
                if(dialogue.glyphs.size() % dialoguePageCells) continue;
                dialogue.waiting = true;
                return;
            case StoryDialogueToken::Kind::Glyph: {
                dialogue.glyphs.push_back(uint32_t(token.value));
                dialogue.ink.push_back(textInk);
                if(dialogue.glyphs.size() % dialoguePageCells == 0) {
                    dialogue.waiting = true;
                    return;
                }
                emitted = true;
                break;
            }
            }
            if(emitted) break;
        }
        if(!emitted) throw std::runtime_error("Dialogue instruction budget exceeded");
    }
}
} // namespace tt
