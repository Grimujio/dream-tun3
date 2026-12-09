#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
constexpr int dx[4]={0,0,-1,1},dy[4]={-1,1,0,0};
}

bool WorldSession::npcOccupiesCell(int x,int y) const {
    for(const auto& actor:instances.snapshot().actors)
        if(actor.reference.kind==SceneActorKind::Npc&&actor.visibility!=SceneActorVisibility::Hidden
           &&occupiesTerrainCell(actor.position,x,y))return true;
    return false;
}

void WorldSession::playerInput(InputActions held,TravelMode travel){
    int direction=-1;
    if(held.has(InputAction::West))direction=2;else if(held.has(InputAction::East))direction=3;
    else if(held.has(InputAction::North))direction=0;else if(held.has(InputAction::South))direction=1;
    if(direction<0)return;
    const auto actor=leader();
    auto position=actor.position;
    position.heading = ActorFacing(unsigned(direction));
    position.facing = position.heading;
    position.frame = 0;
    position.jump = false;
    instances.setPosition(actor.name,position);
    const int x=terrainCoordinate(position.x)+dx[direction],y=terrainCoordinate(position.y)+dy[direction];
    const auto tile=terrainCell(x,y);
    if(!tile)return;
    if(!tile->walkable(travel)){
        if(const auto target = mapTrigger(x, y, MapTriggerKind::Bump)) {
            if(const auto kind = buildings.overlayForTrigger(mapId, visualId, x, y))
                beginSceneOverlay(overlayKind(Json(*kind)));
            pendingEvent = *target;
        }
        return;
    }
    if(npcOccupiesCell(x,y))return;
    const int screenX=position.x-camera.x(),screenY=position.y-camera.y();
    if(direction==2&&screenX<=128&&camera.targetCellX()>0)beginScroll(2);
    if(direction==3&&screenX>=160&&camera.targetCellX()<scene.width-10)beginScroll(3);
    if(direction==0&&screenY<=96&&camera.targetCellY()>0)beginScroll(0);
    if(direction==1&&screenY>=96&&camera.targetCellY()<scene.height-7)beginScroll(1);
    SceneMotionOptions options;options.speed=walkSpeed;options.freezeGridAnimation=freezeWalkAnimation;
    std::vector<std::string> participants=partyInstances();
    if(std::find(participants.begin(),participants.end(),actor.name)==participants.end())participants.push_back(actor.name);
    std::vector<SceneMotionTarget> targets{ { actor.name, x, y, position.pose() } };
    for(const auto& name:participants)if(name!=actor.name){
        const auto& follower=instances.actor(name).position;
        targets.push_back({ name, terrainCoordinate(follower.x) + dx[direction],
                            terrainCoordinate(follower.y) + dy[direction], position.pose() });
    }
    motion.begin(instances,SceneMotionKind::Grid,targets,std::move(options),std::move(participants));
    if(const auto target = mapTrigger(x, y, MapTriggerKind::Step)) {
        if(const auto kind = buildings.overlayForTrigger(mapId, visualId, x, y))
            beginSceneOverlay(overlayKind(Json(*kind)));
        pendingEvent = *target;
    }
    if(camera.moving())updateCamera();
}

void WorldSession::interact(){
    const auto& player=leader().position;
    const int direction = unsigned(player.heading) & 3;
    const int x=terrainCoordinate(player.x)+dx[direction],y=terrainCoordinate(player.y)+dy[direction];
    if(const auto target=mapTrigger(x,y,MapTriggerKind::Interact)){
        if(const auto kind = buildings.overlayForTrigger(mapId, visualId, x, y))
            beginSceneOverlay(overlayKind(Json(*kind)));
        interactionCell=uint16_t(size_t(y)*scene.width+x);
        pendingEvent=*target;
        return;
    }
    for(const auto& npc:instances.snapshot().actors){
        if(npc.reference.kind!=SceneActorKind::Npc||npc.position.conversation.empty()
           ||npc.visibility==SceneActorVisibility::Hidden||!occupiesTerrainCell(npc.position,x,y))continue;
        const auto& dialogues=npcDialogues.at("groups");
        if(!dialogues.contains(npc.position.conversation))
            throw std::runtime_error("NPC conversation is not declared: "+npc.position.conversation);
        const auto& group=dialogues.at(npc.position.conversation);
        const auto stage=campaign.conversationStage(npc.position.conversation,group);
        startDialogue(group.at("profiles").at(stage),false,npc.name);
        return;
    }
}
}
