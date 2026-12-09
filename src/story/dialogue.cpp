#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void WorldSession::beginDialogueSegment() {
    const auto& segment = dialogue.profile->segments.at(dialogue.segment);
    if(segment.speakerId >= 0) dialogue.speaker = segment.speakerId;
    dialogue.token = dialogue.count = dialogue.origin = 0;
    dialogue.opening = 1;
    dialogue.closing = false;
    dialogue.closeFrame = 0;
    dialogue.waiting = false;
    dialogue.choice = false;
    dialogue.glyphs.fill(-1);
    dialogue.ink.fill(15);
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
        const int event = segment.endEvent;
        if(event == 255) {
            ++dialogue.segment;
            beginDialogueSegment();
            return;
        }
        flow = Flow::Field;
        dialogue.resultEvent = event;
        storyRuntime.ready = true;
        if(!dialogue.npcActor.empty()) {
            auto position = instances.actor(dialogue.npcActor).position;
            position.setPose(uint8_t(dialogue.previousPose));
            position.heading = facingFromIndex(unsigned(dialogue.previousDirection));
            instances.setPosition(dialogue.npcActor, std::move(position));
            if(dialogue.profile->continuation)
                continueNpcDialogue();
            else if(event)
                storyRuntime.pendingEvent = eventEntrance(mapId, unsigned(event));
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
                if(segment.endEvent == 78) {
                    dialogue.choice = true;
                    storyRuntime.choice = StoryChoice::None;
                    return;
                }
                dialogue.closing = true;
                dialogue.closeFrame = 0;
                if(dialogue.count % 48) dialogue.waiting = true;
                return;
            }
            const auto& token = tokens.at(dialogue.token++);
            switch(token.kind) {
            case StoryDialogueToken::Kind::InkToggle: textInk = textInk == 15 ? 3 : 15; continue;
            case StoryDialogueToken::Kind::Speed: dialogue.speed = token.value; continue;
            case StoryDialogueToken::Kind::Newline:
                dialogue.count = (dialogue.count & ~15) + 16;
                if(dialogue.count % 48) continue;
                dialogue.waiting = true;
                return;
            case StoryDialogueToken::Kind::Glyph: {
                const unsigned slot = unsigned(dialogue.count) % 48, row = slot / 16;
                if(dialogue.count >= 48 && slot % 16 == 0) {
                    for(unsigned i = row * 16; i < row * 16 + 16; ++i) dialogue.glyphs[i] = -1;
                    dialogue.origin = int((row + 1) % 3);
                }
                dialogue.glyphs[slot] = token.value;
                dialogue.ink[slot] = textInk;
                ++dialogue.count;
                if(dialogue.count % 48 == 0) {
                    dialogue.waiting = true;
                    return;
                }
                emitted = true;
                break;
            }
            }
            if(emitted) break;
        }
        if(!emitted) throw std::runtime_error("Original dialogue instruction budget exceeded");
    }
}
} // namespace tt
