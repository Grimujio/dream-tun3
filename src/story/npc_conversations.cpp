#include "tt/story/npc_conversations.hpp"
#include "tt/world/session.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <set>

namespace tt {
void validateNpcConversations(const Content& content,const Json& graph,const Json& extra){
    const ResourceBundle resources(content.root);
    const auto dialogues=resources.json("npc_dialogues.json");
    const auto scenes=resources.json("npc_scenes.json");
    json_checks::fields(dialogues,{"schema","groups"});
    json_checks::fields(scenes,{"schema","maps"});
    if(dialogues.at("schema")!=2||scenes.at("schema")!=2||!dialogues.at("groups").is_object()||!scenes.at("maps").is_object())
        throw std::runtime_error("Unsupported NPC resource schema");
    const auto& groups=dialogues.at("groups");
    const auto edge=[&](const Json& target){
        if(!target.is_string()||(!graph.at("nodes").contains(target.get<std::string>())&&!extra.contains(target.get<std::string>())))
            throw std::runtime_error("Unlinked NPC conversation continuation");
    };
    const auto selector=[&](const Json& value){
        if(value.is_string()){edge(value);return;}
        json_checks::fields(value,{"regions"});
        const auto& regions=value.at("regions");
        if(!regions.is_object()||regions.empty())throw std::runtime_error("Empty NPC regional continuation");
        for(const auto& entry:regions.items()){
            size_t used=0;const auto region=std::stoul(entry.key(),&used);
            if(used!=entry.key().size()||std::to_string(region)!=entry.key()||!graph.at("entries").contains(entry.key()))
                throw std::runtime_error("NPC continuation region outside event graph");
            edge(entry.value());
        }
    };
    for(const auto& group:groups.items()){
        json_checks::fields(group.value(),{"order","profiles"});
        const auto& order=group.value().at("order");
        const auto& profiles=group.value().at("profiles");
        if(!order.is_array()||order.empty()||!profiles.is_object()||profiles.size()!=order.size())
            throw std::runtime_error("Invalid named NPC dialogue stages");
        std::set<std::string> names;
        for(const auto& stage:order){
            const auto key=stage.get<std::string>();
            if(!names.insert(key).second||!profiles.contains(key))throw std::runtime_error("Duplicate or missing NPC dialogue stage");
            const auto& profile=profiles.at(key);
            const auto& segments=profile.at("segments");
            if(!segments.is_array()||segments.empty()||segments.size()>64)throw std::runtime_error("Invalid NPC segment count");
            const bool choice=profile.contains("continuation")&&profile.at("continuation").contains("yes");
            for(size_t index=0;index<segments.size();++index)
                if(segments.at(index).at("end_event")!=(index+1<segments.size()?255u:choice?78u:0u))
                    throw std::runtime_error("Inconsistent NPC dialogue callback");
            if(profile.contains("continuation")){
                const auto& continuation=profile.at("continuation");
                json_checks::fields(continuation,choice?std::set<std::string>{"yes","no"}:std::set<std::string>{"next"});
                for(const auto& value:continuation)selector(value);
            }
        }
    }
    std::set<std::string> actors;
    for(const auto& map:scenes.at("maps").items())for(const auto& actor:map.value().at("actors")){
        const auto name=actor.at("name").get<std::string>();
        if(!actors.insert(name).second)throw std::runtime_error("Duplicate NPC scene identity: "+name);
        const auto conversation=actor.at("conversation").get<std::string>();
        if(!conversation.empty()&&!groups.contains(conversation))throw std::runtime_error("Unknown NPC conversation: "+conversation);
        const auto graphic=json_checks::bounded(actor.at("graphic"),49);
        const auto& position=actor.at("position");
        if(!graphic||!position.is_array()||position.size()!=3||json_checks::bounded(position.at(2),16)==16&&graphic>7)
            throw std::runtime_error("NPC scene reference lacks a drawable pose");
    }
}

void WorldSession::continueNpcDialogue(){
    const auto& continuation=dialogue.profile.at("continuation");
    const auto& target=continuation.at(continuation.contains("yes")?(selector==0?"yes":"no"):"next");
    node=target.is_string()?target.get<std::string>():target.at("regions").at(std::to_string(mapId/256)).get<std::string>();
    pendingEvent=0;commands=0;eventRunning=eventReady=true;savedCameraSpeed=uint8_t(camera.speed());
}
}
