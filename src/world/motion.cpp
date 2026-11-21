#include "tt/world/session.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
constexpr int dx[4]={0,0,-1,1},dy[4]={-1,1,0,0};
int cell(int pixel){return pixel/32-(pixel%32<0?1:0);}
}
void WorldSession::beginScriptedWalk(const Json& instruction){
    if(nativeCastBase||preparedScene||pendingMotion||motion.busy()||scriptWalking||camera.busy()||fadeMode||battling())
        throw std::runtime_error("Cannot begin leader walking during a scene operation");
    const auto x=int(json_checks::bounded(instruction.at("x"),255));
    const auto y=int(json_checks::bounded(instruction.at("y"),255));
    if(x>=scene.width||y>=scene.height)throw std::runtime_error("Leader walk target outside scene");
    const bool authored=instruction.at("op")=="walk_leader";
    const auto speed=authored?json_checks::bounded(instruction.at("speed"),4):walkSpeed;
    if(speed!=1&&speed!=2&&speed!=4)throw std::runtime_error("Unsupported leader walk speed");
    const auto& leaderActor=leader();
    std::set<std::string> selected{leaderActor.name};
    const int offsetX=(x-cell(leaderActor.position.x))*32;
    const int offsetY=(y-cell(leaderActor.position.y))*32;
    if(authored&&instruction.contains("followers")){
        const auto formation=roster.snapshot().formation;
        for(const auto& follower:instruction.at("followers")){
            const auto id=follower.get<CharacterId>();
            if(id==formation.front()||std::find(formation.begin(),formation.end(),id)==formation.end())
                throw std::runtime_error("Walk follower is not in the formal party");
            const auto found=std::find_if(instances.snapshot().actors.begin(),instances.snapshot().actors.end(),
                [&](const SceneActor& actor){return actor.source==SceneActorSource::Party&&actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id&&actor.followsParty;});
            if(found==instances.snapshot().actors.end()||!selected.insert(found->name).second)
                throw std::runtime_error("Walk follower is not a distinct active scene actor");
            const int finalX=found->position.x+offsetX,finalY=found->position.y+offsetY;
            if(finalX<0||finalY<0||finalX>=scene.width*32||finalY>=scene.height*32)
                throw std::runtime_error("Walk follower path leaves the scene");
        }
    }
    if(!authored)for(const auto& name:partyInstances())selected.insert(name);
    scriptWalkActors=std::move(selected);
    scriptTargetX=x;scriptTargetY=y;walkSpeed=uint8_t(speed);
    authoredScriptWalk=authored;scriptWalking=true;eventReady=false;camera.setSpeed(walkSpeed);
}

void WorldSession::updateCameraPan(){if(camera.advancePan())eventReady=true;}

void WorldSession::updateMotion(){
    if(pendingMotion){
        auto request=std::move(*pendingMotion);
        auto actors=instances;auto candidate=motion;
        candidate.begin(actors,request.kind,request.targets,std::move(request.options),std::move(request.participants));
        instances=std::move(actors);motion=std::move(candidate);pendingMotion.reset();
    }
    if(scriptWalking&&!motion.busy()){
        const auto& actor=leader();
        const int x=cell(actor.position.x),y=cell(actor.position.y);
        int direction=-1;
        if(y<scriptTargetY)direction=1;
        else if(y>scriptTargetY)direction=0;
        else if(x<scriptTargetX)direction=3;
        else if(x>scriptTargetX)direction=2;
        if(direction<0){scriptWalking=authoredScriptWalk=false;scriptWalkActors.clear();eventReady=true;}
        else{
            const int screenX=actor.position.x-camera.x(),screenY=actor.position.y-camera.y();
            const bool canScroll=direction==0?camera.targetCellY()>0:
                direction==1?camera.targetCellY()<scene.height-7:
                direction==2?camera.targetCellX()>0:camera.targetCellX()<scene.width-10;
            if(canScroll&&((direction==0&&screenY<=96)||(direction==1&&screenY>=96)
                ||(direction==2&&screenX<=128)||(direction==3&&screenX>=160)))beginScroll(direction);
            std::vector<SceneMotionTarget> targets;
            for(const auto& name:scriptWalkActors){
                const auto& position=instances.actor(name).position;
                targets.push_back({name,cell(position.x)+dx[direction],cell(position.y)+dy[direction],position.pose});
            }
            SceneMotionOptions options;options.speed=walkSpeed;options.freezeGridAnimation=freezeWalkAnimation;
            auto actors=instances;auto candidate=motion;
            candidate.begin(actors,SceneMotionKind::Grid,targets,std::move(options),
                std::vector<std::string>(scriptWalkActors.begin(),scriptWalkActors.end()));
            instances=std::move(actors);motion=std::move(candidate);
        }
    }
    updateCameraPan();
    if(!motion.busy())return;
    motion.step(instances,frame);
    if(!motion.busy()&&!scriptWalking)eventReady=true;
}
}
