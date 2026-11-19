#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void WorldSession::queueRoleStep(const Json& instruction){
    const auto role=instruction.at("actor").get<std::string>();
    const auto actor=actorForScriptRole(role);
    if(!actor)throw std::runtime_error("Scene role is unavailable: "+role+" at "+node+" ("+lastOperation+")");
    const auto& at=instances.actor(*actor).position;
    const auto direction=instruction.at("direction").get<std::string>();
    const std::array<std::string,4> names={"north","south","west","east"};
    const auto found=std::find(names.begin(),names.end(),direction);
    if(found==names.end())throw std::runtime_error("Unknown step direction: "+direction);
    const auto index=size_t(found-names.begin());
    constexpr int dx[4]={0,0,-1,1},dy[4]={-1,1,0,0};
    const auto cell=[](int pixel){return pixel/32-(pixel%32<0?1:0);};
    const int x=cell(at.x)+dx[index],y=cell(at.y)+dy[index];
    if(x<0||y<0||x>=scene.width||y>=scene.height)throw std::runtime_error("Scripted step leaves the scene");
    queueRoleMovement({{"space","grid"},{"follow_formation",true},
        {"paths",Json::array({{{"actor",role},{"position",{x,y,index*4}}}})}});
}
void WorldSession::queueRoleMovement(const Json& instruction){
    if(pendingMotion||motion.busy()||scriptWalking)
        throw std::runtime_error("Cannot replace an active scene movement");
    const auto space=instruction.at("space").get<std::string>();
    if(space!="grid"&&space!="pixel")throw std::runtime_error("Unknown scene movement space");
    if(instruction.at("follow_formation")!=true)
        throw std::runtime_error("Scene movement needs an explicit party following policy");
    MovementRequest request;
    std::optional<SceneActorSource> participantSource;
    request.kind=space=="grid"?SceneMotionKind::Grid:SceneMotionKind::Pixel;
    request.options.speed=walkSpeed;
    request.options.freezeGridAnimation=freezeWalkAnimation;
    std::set<std::string> targeted;
    for(const auto& path:instruction.at("paths")){
        const auto role=path.at("actor").get<std::string>();
        if(!targeted.insert(role).second)throw std::runtime_error("Duplicate movement role: "+role);
        const auto actor=actorForScriptRole(role);
        if(!actor)throw std::runtime_error("Unknown scene movement role: "+role);
        const auto source=instances.actor(*actor).source;
        if(participantSource&&*participantSource!=source)throw std::runtime_error("Scene movement mixes actor sources");
        participantSource=source;
        const auto& position=path.at("position");
        if(!position.is_array()||position.size()!=3)throw std::runtime_error("Invalid role movement target");
        request.targets.push_back({*actor,position[0].get<int>(),position[1].get<int>(),position[2].get<uint8_t>()});
    }
    if(request.kind==SceneMotionKind::Grid){
        for(const auto& actor:instances.snapshot().actors)
            if(participantSource&&actor.source==*participantSource&&actor.followsParty)
                request.participants.push_back(actor.name);
        for(const auto& target:request.targets)
            if(std::find(request.participants.begin(),request.participants.end(),target.actor)==request.participants.end())
                request.participants.push_back(target.actor);
    }
    for(const auto& role:disabledAnimationRoles)
        if(const auto actor=actorForScriptRole(role))request.options.disabledAnimation.insert(*actor);
    pendingMotion=std::move(request);
    eventReady=false;
}
}
