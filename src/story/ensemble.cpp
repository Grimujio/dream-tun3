#include "tt/world/session.hpp"
#include "tt/scene/ensemble.hpp"

namespace tt {
void WorldSession::stageNativeCast(const Json& operations){
    if(motion.busy()||pendingMotion||scriptedWalk)throw std::runtime_error("Cannot replace a cast during movement");
    auto candidate=instances;
    if(nativeCastBase)restoreSceneCast(candidate,*nativeCastBase,nativeCastNames);
    auto owned=storyActorNames;
    for(const auto& name:nativeCastNames)owned.erase(name);
    auto displaced=placeSceneActors(candidate,operations);std::set<std::string> names;
    for(const auto& operation:operations)names.insert(operation.at("actor").get<std::string>());
    owned.insert(names.begin(),names.end());
    instances=std::move(candidate);nativeCastBase=std::move(displaced);nativeCastNames=std::move(names);
    storyActorNames=std::move(owned);
}
void WorldSession::restoreNativeCast(){
    if(!nativeCastBase)return;
    if(motion.busy()||pendingMotion)throw std::runtime_error("Cannot restore a cast during movement");
    auto candidate=instances;restoreSceneCast(candidate,*nativeCastBase,nativeCastNames);
    instances=std::move(candidate);nativeCastBase.reset();
    for(const auto& name:nativeCastNames)storyActorNames.erase(name);
    nativeCastNames.clear();
}
void WorldSession::beginReaction(ReactionKind kind,const std::vector<std::array<int,2>>& positions){
    std::vector<std::array<int,2>> origins;
    for(const auto& position:positions)origins.push_back({position[0]-camera.x(),position[1]-camera.y()});
    reaction.begin(kind,std::move(origins));eventReady=false;
}

void WorldSession::releaseNamedActors(const Json& instruction){
    if(motion.busy()||pendingMotion||scriptedWalk)throw std::runtime_error("Cannot release actors during movement");
    auto candidate=instances;
    auto owned=storyActorNames;
    for(const auto& target:instruction.at("targets")){
        const auto& actor=namedSceneActor(candidate,target);
        if(actor.lifetime!=SceneActorLifetime::Transient||!nativeCastNames.count(actor.name))throw std::runtime_error("Actor does not belong to the current cast");
        const auto name=actor.name;candidate.remove(SceneActorSource::Story,name);
        owned.erase(name);
    }
    instances=std::move(candidate);
    storyActorNames=std::move(owned);
}
void WorldSession::applyNamedActorState(const Json& instruction){
    if(motion.busy()||pendingMotion||scriptedWalk)throw std::runtime_error("Cannot edit actor state during movement");
    std::vector<std::pair<std::string,ScenePosition>> changes;
    for(const auto& target:instruction.at("targets")){
        const auto& actor=namedSceneActor(instances,target);changes.emplace_back(actor.name,namedActorPosition(target,actor.position));
    }
    instances.applyPositions(changes);
}
void WorldSession::beginNamedReaction(const Json& instruction){
    std::vector<std::array<int,2>> positions;
    for(const auto& target:instruction.at("targets")){const auto& actor=namedSceneActor(instances,target);positions.push_back({actor.position.x,actor.position.y});}
    beginReaction(reactionKind(instruction.at("effect")),positions);
}
void WorldSession::beginNamedMovement(const Json& instruction){
    if(motion.busy()||pendingMotion||scriptedWalk)throw std::runtime_error("Cannot replace an active movement batch");
    auto candidateActors=instances;auto candidateMotion=motion;std::vector<SceneMotionTarget> targets;std::vector<std::string> participants;
    for(const auto& row:instruction.at("targets")){
        const auto& actor=namedSceneActor(candidateActors,row);const auto& at=row.at("position");
        targets.push_back({actor.name,at[0].get<int>(),at[1].get<int>(),at[2].get<uint8_t>()});participants.push_back(actor.name);
    }
    candidateMotion.begin(candidateActors,instruction.at("space")=="pixel"?SceneMotionKind::Pixel:SceneMotionKind::Grid,targets,namedSceneMotionOptions(instruction),std::move(participants));
    instances=std::move(candidateActors);motion=std::move(candidateMotion);eventReady=false;
}
}
