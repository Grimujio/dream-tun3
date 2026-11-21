#include "tt/world/session.hpp"
#include "tt/core/validated_json.hpp"
#include <stdexcept>
#include <algorithm>
namespace tt {
namespace {
using json_checks::bounded;

void validateCondition(const Json& query,const OriginalCharacterCatalog& characters,unsigned depth=0){
    if(depth>8)throw std::runtime_error("Story condition depth exceeded");
    if(query.is_boolean())return;
    if(!query.is_object()||query.size()!=1)throw std::runtime_error("Invalid story condition");
    const auto row=query.begin();
    const auto& value=row.value();
    const auto& op=row.key();
    if(op=="in_party"||op=="active"){characters.at(unsigned(bounded(value,255)));return;}
    if(op=="item"){
        json_checks::fields(value,{"id","at_least"});
        bounded(value.at("id"),65535);bounded(value.at("at_least"),65535);
        return;
    }
    if(op=="state"){
        const auto compare=value.contains("equals")?"equals":"at_least";
        json_checks::fields(value,{"name",compare});
        value.at("name").get<std::string>();bounded(value.at(compare),65535);
        return;
    }
    if(op=="not"){validateCondition(value,characters,depth+1);return;}
    if((op!="all"&&op!="any")||!value.is_array()||value.empty()||value.size()>16)
        throw std::runtime_error("Unknown or empty story condition");
    for(const auto& child:value)validateCondition(child,characters,depth+1);
}
}

void WorldSession::validateStoryContent() const{
    const auto& catalog=rules.characterCatalog();
    for(const auto& profile:events.at("dialogues")){
        json_checks::fields(profile,profile.contains("variants")?std::set<std::string>{"segments","variants"}:std::set<std::string>{"segments"});
        if(!profile.contains("variants"))continue;
        const auto& base=profile.at("segments");
        const auto& variants=profile.at("variants");
        if(!base.is_array()||base.empty()||!variants.is_array()||variants.empty()||variants.size()>64)
            throw std::runtime_error("Invalid conditional dialogue");
        for(size_t i=0;i<base.size();++i)
            if(base[i].at("end_event")!=(i+1<base.size()?255:0))
                throw std::runtime_error("Conditional dialogue cannot change a choice or callback");
        for(const auto& variant:variants){
            json_checks::fields(variant,{"when","mode","before","segments"});
            validateCondition(variant.at("when"),catalog);
            const auto mode=variant.at("mode").get<std::string>();
            const auto before=bounded(variant.at("before"),base.size());
            if(mode!="insert"&&(mode!="replace"||before||variants.size()!=1))
                throw std::runtime_error("Invalid conditional dialogue order");
            const auto& segments=variant.at("segments");
            if(!segments.is_array()||segments.empty()||segments.size()>64)
                throw std::runtime_error("Invalid conditional dialogue turns");
            for(const auto& segment:segments){
                const auto speaker=segment.contains("speaker_id")?unsigned(bounded(segment.at("speaker_id"),255)):0;
                if(speaker)catalog.at(speaker);
                if(segment.at("end_event")!=255||!segment.at("tokens").is_array())
                    throw std::runtime_error("Invalid conditional dialogue continuation");
                for(const auto& token:segment.at("tokens")){
                    const auto type=token.at("type").get<std::string>();
                    if(type=="authored_glyph")content.dialogueGlyphRows(unsigned(bounded(token.at("value"),0x11ffff)));
                    else if(type=="speed")bounded(token.at("value"),255);
                    else if(type!="newline"&&type!="ink_toggle")throw std::runtime_error("Unsupported conditional dialogue token");
                }
            }
        }
    }
    std::map<std::string,Json> placements;
    std::set<std::string> movements, jumping;
    for(const auto& instruction:events.at("nodes")){
        if(instruction.contains("scene_actions"))throw std::runtime_error("Invalid chapter participant operand");
        if(!instruction.contains("participants"))continue;
        const auto op=instruction.at("op").get<std::string>();
        const auto& participants=instruction.at("participants");
        if((op!="stage_roles"&&op!="move_roles")||!participants.is_array()||participants.empty()||participants.size()>64)
            throw std::runtime_error("Invalid conditional participants");
        const bool place=op=="stage_roles";
        const int limit=(!place&&instruction.at("space")=="grid")?32768:1048576;
        std::set<std::string> names;
        for(const auto& participant:participants){
            json_checks::fields(participant,{"when","operation"});
            validateCondition(participant.at("when"),catalog);
            const auto& action=participant.at("operation");
            json_checks::fields(action,place?std::set<std::string>{"op","actor","position","reference"}:std::set<std::string>{"op","actor","position"});
            if(action.at("op")!=(place?"place_actor":"move_actor"))throw std::runtime_error("Conditional participant operation mismatch");
            const auto actor=action.at("actor").get<std::string>();
            if(actor.empty()||actor.size()>128||!names.insert(actor).second)
                throw std::runtime_error("Duplicate or invalid conditional participant");
            const auto& position=action.at("position");
            if(!position.is_array()||position.size()!=3)throw std::runtime_error("Invalid conditional participant position");
            for(size_t axis=0;axis<2;++axis)
                if(!position[axis].is_number_integer()||position[axis]<-limit||position[axis]>limit)
                    throw std::runtime_error("Conditional participant coordinate out of range");
            const auto pose=bounded(position[2],16);
            if(pose==16)jumping.insert(actor);
            if(place){
                const auto& reference=action.at("reference");
                json_checks::fields(reference,{"kind","id"});
                const auto id=unsigned(bounded(reference.at("id"),255));
                if(reference.at("kind")=="character")catalog.at(id);
                else if(reference.at("kind")!="npc"||!id||id>=50)throw std::runtime_error("Invalid conditional participant reference");
                if(!placements.emplace(actor,reference).second&&placements.at(actor)!=reference)
                    throw std::runtime_error("Inconsistent conditional participant reference");
            }else movements.insert(actor);
        }
    }
    for(const auto& actor:movements)
        if(!placements.count(actor))throw std::runtime_error("Conditional movement has no cast for "+actor);
    for(const auto& actor:jumping){
        const auto& reference=placements.at(actor);
        if(reference.at("kind")=="npc"&&reference.at("id")>7)
            throw std::runtime_error("Conditional NPC jump pose outside resource layout");
    }
}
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
