#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void WorldSession::beginDialogueSegment() {
    const auto& segment=dialogue.profile.at("segments").at(dialogue.segment);
    if(segment.contains("speaker_id"))dialogue.speaker=segment.at("speaker_id");
    dialogue.token=dialogue.count=dialogue.origin=0;dialogue.opening=1;dialogue.closing=false;dialogue.closeFrame=0;dialogue.waiting=false;dialogue.choice=false;dialogue.glyphs.fill(-1);dialogue.ink.fill(15);textInk=15;
    dialogue.speed=dialogue.fromEvent?3:0;
    dialogue.placement=0;
    if(const auto name=instances.forRole(SceneActorSource::Party,formationRole(0))){
        const auto& player=instances.actor(*name).position;
        const int sx=player.x-camera.x(),sy=player.y-camera.y();
        dialogue.placement=(sy>96?1:0)|(sx<=64?2:0);
    }else if(!dialogue.fromEvent)throw std::runtime_error("Dialogue has no leader");
}

void WorldSession::startDialogue(const Json& profile,bool fromEvent,const std::string& npcActor) {
    dialogue=WorldDialogue{};dialogue.profile=profile;dialogue.fromEvent=fromEvent;dialogue.speed=fromEvent?3:0;dialogue.npcActor=npcActor;
    if(!npcActor.empty()){
        const auto& npc=instances.actor(npcActor);
        if(npc.reference.kind!=SceneActorKind::Npc)throw std::runtime_error("Dialogue speaker is not an NPC");
        dialogue.speaker=instances.renderActorId(npcActor);
        dialogue.previousPose = npc.position.pose();
        dialogue.previousDirection = int(npc.position.heading);
        {
            // The speaker turns to face the leader while the dialogue runs.
            auto position = npc.position;
            position.facing = oppositeFacing(leader().position.facing);
            position.frame = 0;
            position.jump = false;
            position.heading = ActorFacing::Keep;
            instances.setPosition(npcActor,std::move(position));
        }
    }
    if(fromEvent)eventReady=false;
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
    flow=Flow::Dialogue;
}

void WorldSession::dialogueStep(InputActions pressed) {
    bool confirm=pressed.has(InputAction::Confirm);
    if(dialogue.choice) {
        if(pressed.has(InputAction::North))
            choice = StoryChoice::Yes;
        else if(pressed.has(InputAction::South))
            choice = StoryChoice::No;
        if(!confirm) return;
        dialogue.choice = false;
        dialogue.closing = true;
        dialogue.closeFrame = 0;
        return;
    }
    if(dialogue.waiting){if(!confirm)return;dialogue.waiting=false;}
    if(dialogue.closing){if(++dialogue.closeFrame<7)return;
        const auto& segment=dialogue.profile.at("segments").at(dialogue.segment);int event=segment.at("end_event");
        if(event==255){++dialogue.segment;beginDialogueSegment();return;}
        flow=Flow::Field;dialogue.resultEvent=event;eventReady=true;
        if(!dialogue.npcActor.empty()){
            auto position=instances.actor(dialogue.npcActor).position;
            position.setPose(uint8_t(dialogue.previousPose));
            position.heading = facingFromIndex(unsigned(dialogue.previousDirection));
            instances.setPosition(dialogue.npcActor,std::move(position));
            if(dialogue.profile.contains("continuation"))continueNpcDialogue();else if(event)pendingEvent=eventEntrance(mapId,unsigned(event));
        }
        return;
    }
    if(dialogue.opening){if(++dialogue.opening>=10)dialogue.opening=0;return;}
    // Two text ticks per simulation frame; window and choice timing stay unchanged.
    for(unsigned textTick=0;textTick<2;++textTick){
        if((frame*2+textTick)&unsigned(dialogue.speed))continue;
        const auto& segment=dialogue.profile.at("segments").at(dialogue.segment);const auto& tokens=segment.at("tokens");
        bool emitted=false;
        for(unsigned budget=0;budget<256;++budget){
            if(dialogue.token>=int(tokens.size())){
                int event = segment.at("end_event");
                if(event == 78) {
                    dialogue.choice = true;
                    choice = StoryChoice::None;
                    return;
                }
                dialogue.closing=true;dialogue.closeFrame=0;if(dialogue.count%48)dialogue.waiting=true;return;
            }
            const auto& token=tokens.at(dialogue.token++);std::string type=token.at("type");
            if(type=="ink_toggle"){textInk=textInk==15?3:15;continue;}
            if(type=="speed"){dialogue.speed=token.at("value");continue;}
            if(type=="newline"){dialogue.count=(dialogue.count&~15)+16;if(dialogue.count%48)continue;dialogue.waiting=true;return;}
            if(type!="authored_glyph")throw std::runtime_error("Unsupported original dialogue token: "+type);
            unsigned slot=unsigned(dialogue.count)%48,row=slot/16;
            if(dialogue.count>=48&&slot%16==0){for(unsigned i=row*16;i<row*16+16;++i)dialogue.glyphs[i]=-1;dialogue.origin=int((row+1)%3);}
            dialogue.glyphs[slot]=token.at("value").get<int>();dialogue.ink[slot]=textInk;++dialogue.count;
            if(dialogue.count%48==0){dialogue.waiting=true;return;}
            emitted=true;break;
        }
        if(!emitted)throw std::runtime_error("Original dialogue instruction budget exceeded");
    }
}
}
