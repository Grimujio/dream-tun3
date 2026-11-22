#include "tt/world/session.hpp"
#include <stdexcept>
#include <algorithm>
namespace tt {
void WorldSession::beginMessage(const std::string& id,bool choice){
    const auto& definition=events.at("dialogues").at(id);
    const auto& base=definition.at("segments");
    auto segments=base;
    if(definition.contains("variants")){
        std::vector<const Json*> selected;
        for(const auto& variant:definition.at("variants"))
            if(campaign.matches(variant.at("when"),roster,inventory))selected.push_back(&variant);
        if(!selected.empty()){
            if(selected.front()->at("mode")=="replace")segments=selected.front()->at("segments");
            else{
                segments=Json::array();
                for(size_t i=0;i<=base.size();++i){
                    for(const auto* variant:selected)
                        if(variant->at("before")==i)
                            for(const auto& turn:variant->at("segments"))segments.push_back(turn);
                    if(i<base.size())segments.push_back(base[i]);
                }
            }
            for(size_t i=0;i<segments.size();++i)segments[i]["end_event"]=i+1<segments.size()?255:0;
        }
    }
    Json profile={{"segments",std::move(segments)}};
    if(choice){
        auto& segments=profile.at("segments");
        if(!segments.is_array()||segments.empty())throw std::runtime_error("Choice message has no segments");
        for(size_t i=0;i+1<segments.size();++i)if(segments.at(i).at("end_event")!=255)throw std::runtime_error("Choice message ends before its final segment");
        segments.back()["end_event"]=78;
    }
    lastMessage=id;startDialogue(profile,true);
}
void WorldSession::applySceneParticipants(const Json& instruction){
    if(!instruction.contains("participants"))return;
    std::vector<const Json*> actions;
    for(const auto& participant:instruction.at("participants")){
        if(campaign.matches(participant.at("when"),roster,inventory))
            actions.push_back(&participant.at("operation"));
    }
    if(actions.empty())return;
    auto previousInstances=instances;auto base=nativeCastBase;auto names=nativeCastNames;auto storyNames=storyActorNames;auto pending=pendingMotion;
    try{
        Json placements=Json::array();
        for(const auto* selected:actions)if(selected->at("op")=="place_actor")placements.push_back(*selected);
        if(!placements.empty())stageNativeCast(placements);
        for(const auto* selected:actions){
            const auto& action=*selected;if(action.at("op")!="move_actor")continue;
            const auto actor=action.at("actor").get<std::string>();if(!instances.contains(actor))continue;
            if(!pendingMotion)throw std::runtime_error("Story movement has no scene movement batch");
            const auto& position=action.at("position");
            pendingMotion->targets.push_back({actor,position[0].get<int>(),position[1].get<int>(),position[2].get<uint8_t>()});
            if(std::find(pendingMotion->participants.begin(),pendingMotion->participants.end(),actor)==pendingMotion->participants.end())pendingMotion->participants.push_back(actor);
        }
    }catch(...){instances=std::move(previousInstances);nativeCastBase=std::move(base);nativeCastNames=std::move(names);storyActorNames=std::move(storyNames);pendingMotion=std::move(pending);throw;}
}
}
