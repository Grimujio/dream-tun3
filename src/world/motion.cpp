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
    if(nativeCastBase||preparedScene||pendingMotion||motion.busy()||scriptedWalk||camera.busy()||fadeMode||battling())
        throw std::runtime_error("Cannot begin leader walking during a scene operation");
    const auto x=int(json_checks::bounded(instruction.at("x"),255));
    const auto y=int(json_checks::bounded(instruction.at("y"),255));
    if(x>=scene.width||y>=scene.height)throw std::runtime_error("Leader walk target outside scene");
    const auto speed=instruction.contains("speed")?json_checks::bounded(instruction.at("speed"),4):walkSpeed;
    const bool awaitArrival=instruction.at("await_arrival").get<bool>();
    if(speed!=1&&speed!=2&&speed!=4)throw std::runtime_error("Unsupported leader walk speed");
    const auto party=walkingParty();
    const auto& leaderActor=instances.actor(party.front());
    LeaderWalk walk;walk.targetX=x;walk.targetY=y;walk.awaitArrival=awaitArrival;
    const auto& followers=instruction.at("followers");
    const auto kind=followers.at("kind").get<std::string>();
    if(kind=="party")walk.partyFollowers=true;
    else if(kind=="selected"){
        const int offsetX=(x-cell(leaderActor.position.x))*32;
        const int offsetY=(y-cell(leaderActor.position.y))*32;
        const auto formation=roster.snapshot().formation;
        for(const auto& follower:followers.at("ids")){
            const auto id=follower.get<CharacterId>();
            if(id==formation.front()||std::find(formation.begin(),formation.end(),id)==formation.end())
                throw std::runtime_error("Walk follower is not in the formal party");
            const auto found=std::find_if(party.begin(),party.end(),[&](const std::string& name){
                const auto& actor=instances.actor(name);
                return actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id;});
            if(found==party.end()||found==party.begin()
               ||std::find(walk.selectedFollowers.begin(),walk.selectedFollowers.end(),id)!=walk.selectedFollowers.end())
                throw std::runtime_error("Walk follower is not a distinct active scene actor");
            const auto& member=instances.actor(*found);
            const int finalX=member.position.x+offsetX,finalY=member.position.y+offsetY;
            if(finalX<0||finalY<0||finalX>=scene.width*32||finalY>=scene.height*32)
                throw std::runtime_error("Walk follower path leaves the scene");
            walk.selectedFollowers.push_back(id);
        }
    }else throw std::runtime_error("Unknown leader walk follower policy");
    scriptedWalk=std::move(walk);
    walkSpeed=uint8_t(speed);
    eventReady=false;camera.setSpeed(walkSpeed);
}

void WorldSession::updateCameraPan(){if(camera.advancePan())eventReady=true;}

void WorldSession::updateMotion(){
    if(pendingMotion){
        auto request=std::move(*pendingMotion);
        auto actors=instances;auto candidate=motion;
        candidate.begin(actors,request.kind,request.targets,std::move(request.options),std::move(request.participants));
        instances=std::move(actors);motion=std::move(candidate);pendingMotion.reset();
    }
    if(scriptedWalk&&!motion.busy()){
        const auto party=walkingParty();
        const auto& actor=instances.actor(party.front());
        const int x=cell(actor.position.x),y=cell(actor.position.y);
        int direction=-1;
        if(y<scriptedWalk->targetY)direction=1;
        else if(y>scriptedWalk->targetY)direction=0;
        else if(x<scriptedWalk->targetX)direction=3;
        else if(x>scriptedWalk->targetX)direction=2;
        if(direction<0){scriptedWalk.reset();eventReady=true;}
        else{
            const int screenX=actor.position.x-camera.x(),screenY=actor.position.y-camera.y();
            const bool canScroll=direction==0?camera.targetCellY()>0:
                direction==1?camera.targetCellY()<scene.height-7:
                direction==2?camera.targetCellX()>0:camera.targetCellX()<scene.width-10;
            if(canScroll&&((direction==0&&screenY<=96)||(direction==1&&screenY>=96)
                ||(direction==2&&screenX<=128)||(direction==3&&screenX>=160)))beginScroll(direction);
            std::vector<SceneMotionTarget> targets;
            for(const auto& name:party){
                const auto& position=instances.actor(name).position;
                if(!scriptedWalk->partyFollowers&&name!=party.front()){
                    const auto& member=instances.actor(name);
                    if(member.reference.kind!=SceneActorKind::Character
                       ||std::find(scriptedWalk->selectedFollowers.begin(),scriptedWalk->selectedFollowers.end(),
                                   member.reference.id)==scriptedWalk->selectedFollowers.end())continue;
                }
                targets.push_back(
                    { name, cell(position.x) + dx[direction], cell(position.y) + dy[direction], position.pose() });
            }
            std::vector<std::string> walkers;
            for(const auto& target:targets)walkers.push_back(target.actor);
            SceneMotionOptions options;options.speed=walkSpeed;options.freezeGridAnimation=freezeWalkAnimation;
            auto actors=instances;auto candidate=motion;
            candidate.begin(actors,SceneMotionKind::Grid,targets,std::move(options),std::move(walkers));
            instances=std::move(actors);motion=std::move(candidate);
        }
    }
    updateCameraPan();
    if(!motion.busy())return;
    motion.step(instances,frame);
    if(!motion.busy()&&!scriptedWalk)eventReady=true;
}
}
