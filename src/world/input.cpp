#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
constexpr int dx[4]={0,0,-1,1},dy[4]={-1,1,0,0};
int cell(int pixel){return pixel/32-(pixel%32<0?1:0);}
bool occupies(const ScenePosition& position,int x,int y){
    return (x==cell(position.x)||(position.x%32&&x==cell(position.x)+1))
        &&(y==cell(position.y)||(position.y%32&&y==cell(position.y)+1));
}
}
void WorldSession::playerInput(uint8_t held){
    int direction=-1;
    if(held&4)direction=2;else if(held&8)direction=3;
    else if(held&1)direction=0;else if(held&2)direction=1;
    if(direction<0)return;
    const auto actor=leader();
    auto position=actor.position;
    position.direction=uint8_t(direction);position.pose=uint8_t(direction*4);
    instances.setPosition(actor.name,position);
    const int x=cell(position.x)+dx[direction],y=cell(position.y)+dy[direction];
    if(x<0||y<0||x>=scene.width||y>=scene.height)return;
    const auto attribute=attributes.at(size_t(y)*scene.width+x);
    if(attribute>79&&!(attribute==80&&(held&16))){
        if(attribute>80&&attribute<=127)pendingEvent=attribute;
        return;
    }
    for(const auto& npc:instances.snapshot().actors)
        if(npc.reference.kind==SceneActorKind::Npc&&npc.visibility!=SceneActorVisibility::Hidden
           &&occupies(npc.position,x,y))return;
    const int screenX=position.x-camera.x(),screenY=position.y-camera.y();
    if(direction==2&&screenX<=128&&camera.targetCellX()>0)beginScroll(2);
    if(direction==3&&screenX>=160&&camera.targetCellX()<scene.width-10)beginScroll(3);
    if(direction==0&&screenY<=96&&camera.targetCellY()>0)beginScroll(0);
    if(direction==1&&screenY>=96&&camera.targetCellY()<scene.height-7)beginScroll(1);
    SceneMotionOptions options;options.speed=walkSpeed;options.freezeGridAnimation=freezeWalkAnimation;
    std::vector<std::string> participants=partyInstances();
    if(std::find(participants.begin(),participants.end(),actor.name)==participants.end())participants.push_back(actor.name);
    std::vector<std::pair<std::string,ScenePosition>> facing;
    for(const auto& name:participants)if(name!=actor.name){
        auto follower=instances.actor(name).position;
        follower.direction=uint8_t(direction);
        facing.emplace_back(name,std::move(follower));
    }
    if(!facing.empty())instances.applyPositions(facing);
    motion.begin(instances,SceneMotionKind::Grid,{{actor.name,x,y,position.pose}},std::move(options),std::move(participants));
    if(attribute>0&&attribute<=79)pendingEvent=attribute;
    if(camera.moving())updateCamera();
}

void WorldSession::interact(){
    const auto& player=leader().position;
    const int direction=player.direction&3;
    const int x=cell(player.x)+dx[direction],y=cell(player.y)+dy[direction];
    if(x>=0&&y>=0&&x<scene.width&&y<scene.height){
        const auto attribute=attributes.at(size_t(y)*scene.width+x);
        if(attribute>=128&&attribute<=175){
            interactionCell=uint16_t(size_t(y)*scene.width+x);pendingEvent=attribute;return;
        }
    }
    for(const auto& npc:instances.snapshot().actors){
        if(npc.reference.kind!=SceneActorKind::Npc||npc.position.conversation.empty()
           ||npc.visibility==SceneActorVisibility::Hidden||!occupies(npc.position,x,y))continue;
        const auto& dialogues=npcDialogues.at("groups");
        if(!dialogues.contains(npc.position.conversation))
            throw std::runtime_error("NPC conversation is not declared: "+npc.position.conversation);
        const auto& group=dialogues.at(npc.position.conversation);
        const auto stage=conversationStages.count(npc.position.conversation)
            ?conversationStages.at(npc.position.conversation):group.at("order").at(0).get<std::string>();
        startDialogue(group.at("profiles").at(stage),false,npc.name);
        return;
    }
}
}
