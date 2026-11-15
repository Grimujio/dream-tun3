#include "tt/story/runtime.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/story/sources.hpp"
#include "tt/scene/ensemble.hpp"
#include <algorithm>

namespace tt {
namespace {
using json_checks::bounded;
void label(const Json& value){const auto text=value.get<std::string>();if(text.empty()||text.size()>256||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<32;}))throw std::runtime_error("Invalid story label");}
void validateCondition(const Json& condition,const OriginalCharacterCatalog& catalog,unsigned depth=0){
    if(depth>8)throw std::runtime_error("Story condition depth exceeded");
    if(condition.is_boolean())return;
    if(!condition.is_object()||condition.size()!=1)throw std::runtime_error("Invalid story condition");
    const auto row=condition.begin();const auto& op=row.key();
    if(op=="owned"||op=="in_formation"||op=="active"){catalog.at(unsigned(bounded(row.value(),255)));return;}
    if(op=="not"){validateCondition(row.value(),catalog,depth+1);return;}
    if((op!="all"&&op!="any")||!row.value().is_array()||row.value().empty()||row.value().size()>16)throw std::runtime_error("Unknown or empty story condition");
    for(const auto& child:row.value())validateCondition(child,catalog,depth+1);
}
void validatePosition(const Json& position,bool pixels){
    if(!position.is_array()||position.size()!=3)throw std::runtime_error("Invalid story position");
    if(pixels)namedActorPosition({{"position",Json::array({position[0],position[1]})},{"pose",position[2]}});
    else {
        for(size_t axis=0;axis<2;++axis)if(!position[axis].is_number_integer()||position[axis]<-32768||position[axis]>32768)throw std::runtime_error("Scene grid coordinate outside supported range");
        bounded(position[2],16);
    }
}
}
bool StoryRuntime::matches(const Json& condition,const PartyRoster& party){
    if(condition.is_boolean())return condition.get<bool>();
    if(!condition.is_object()||condition.size()!=1)throw std::runtime_error("Invalid story condition query");
    const auto row=condition.begin();const auto& op=row.key();
    if(op=="owned")return party.owns(row.value());
    if(op=="in_formation"||op=="active"){
        const auto& formation=party.snapshot().formation;const auto end=op=="active"?formation.begin()+4:formation.end();return std::find(formation.begin(),end,row.value().get<unsigned>())!=end;
    }
    if(op=="not")return !matches(row.value(),party);
    if(op!="all"&&op!="any")throw std::runtime_error("Unknown story condition query");
    const bool all=op=="all";for(const auto& child:row.value())if(matches(child,party)!=all)return !all;return all;
}
void StoryRuntime::load(const Content& content,const OriginalCharacterCatalog& catalog,const Json& events){
    std::vector<StoryProgram> candidate;std::set<std::string> identities;
    const ResourceBundle resources(content.root);
    for(const auto& source:storySources(content)){
        const auto raw=resources.json(source.story.lexically_relative(content.root).generic_u8string());
        json_checks::fields(raw,{"schema","identity","program","order","after","dialogues"});
        if(!raw.at("schema").is_number_integer()||raw.at("schema")!=4)throw std::runtime_error("Unsupported story program schema");
        StoryProgram program{raw,checksum32(raw.dump())};const auto& document=program.document;
        if(!source.program.empty()&&document.at("program")!=source.program)throw std::runtime_error("Story program/registry mismatch");
        const auto& identity=document.at("identity");
        const std::string identityKey=identity.is_string()?"program:"+identity.get<std::string>():std::to_string(unsigned(bounded(identity,255)));
        if(identity.is_string())label(identity);
        if(!identities.insert(identityKey).second)throw std::runtime_error("Duplicate story save identity");
        label(document.at("program"));bounded(document.at("order"),65535);
        if(!document.at("after").is_array()||!document.at("dialogues").is_array())throw std::runtime_error("Invalid story program tables");
        std::set<std::string> names;
        names.clear();
        for(const auto& edit:document.at("dialogues")){
            json_checks::fields(edit,{"name","dialogue","expected_segments","before","mode","when","segments"});
            label(edit.at("name"));if(!names.insert(edit.at("name")).second)throw std::runtime_error("Duplicate story dialogue name");validateCondition(edit.at("when"),catalog);
            label(edit.at("dialogue"));
            const auto& original=events.at("dialogues").at(edit.at("dialogue").get<std::string>()).at("segments");
            if(bounded(edit.at("expected_segments"),65535)!=original.size()||original.empty())throw std::runtime_error("Story dialogue precondition changed: "+edit.at("name").get<std::string>());
            for(size_t i=0;i<original.size();++i)if(original[i].at("end_event")!=(i+1==original.size()?0:255))throw std::runtime_error("Story cannot replace a choice/callback");
            if(edit.at("mode")!="insert"&&edit.at("mode")!="replace")throw std::runtime_error("Unknown story dialogue mode");
            if(bounded(edit.at("before"),original.size())&&edit.at("mode")=="replace")throw std::runtime_error("Replacement has an insertion anchor");
            const auto& segments=edit.at("segments");if(!segments.is_array()||segments.empty()||segments.size()>64)throw std::runtime_error("Invalid authored dialogue length");
            for(const auto& segment:segments){
                if(segment.contains("speaker_id")){const auto speaker=unsigned(bounded(segment.at("speaker_id"),255));if(speaker)catalog.at(speaker);}
                if(segment.at("end_event")!=255||!segment.at("tokens").is_array())throw std::runtime_error("Invalid story dialogue continuation");
                for(const auto& token:segment.at("tokens")){const auto type=token.at("type").get<std::string>();
                    if(type=="authored_glyph")content.dialogueGlyphRows(unsigned(bounded(token.at("value"),0x11ffff)));
                    else if(type=="speed")bounded(token.at("value"),255);
                    else if(type!="newline"&&type!="ink_toggle")throw std::runtime_error("Unsupported authored dialogue token");}
            }
        }
        candidate.push_back(std::move(program));
    }
    std::sort(candidate.begin(),candidate.end(),[](const auto& a,const auto& b){const auto& left=a.document;const auto& right=b.document;return left.at("order")==right.at("order")?left.at("program")<right.at("program"):left.at("order")<right.at("order");});
    std::map<std::string,unsigned> order;
    for(const auto& program:candidate)if(!order.emplace(program.document.at("program"),program.document.at("order")).second)throw std::runtime_error("Duplicate story program");
    struct PriorEdit {const Json* edit;unsigned order;std::string program;};
    std::map<std::string,std::vector<PriorEdit>> edits;
    for(const auto& program:candidate){const auto& document=program.document;const unsigned priority=document.at("order");std::set<std::string> dependencies;
        for(const auto& dependency:document.at("after")){const auto key=dependency.get<std::string>();if(!dependencies.insert(key).second||!order.count(key)||order.at(key)>=priority)throw std::runtime_error("Missing, cyclic or unordered story dependency: "+key);}
        for(const auto& edit:document.at("dialogues")){const auto message=edit.at("dialogue").get<std::string>();
            for(const auto& prior:edits[message])if(prior.edit->at("mode")=="replace"||edit.at("mode")=="replace"||(prior.order==priority&&prior.program!=document.at("program")))throw std::runtime_error("Conflicting or unordered story dialogue composition");
            edits[message].push_back({&edit,priority,document.at("program")});}
    }
    std::map<std::pair<std::string,std::string>,Json> references;
    std::vector<std::pair<std::pair<std::string,std::string>,unsigned>> movements;
    for(const auto& entry:events.at("nodes").items()){
        const auto& instruction=entry.value();if(!instruction.contains("scene_actions"))continue;
        const auto op=instruction.at("op").get<std::string>();
        if(op!="stage_roles"&&op!="move_roles")throw std::runtime_error("Scene participants need a staging or movement action");
        const auto& declarations=instruction.at("scene_actions");
        if(!declarations.is_array()||declarations.empty())throw std::runtime_error("Invalid scene participant declarations");
        std::set<std::string> names,actors;unsigned lastOrder=0;
        for(const auto& declaration:declarations){
            json_checks::fields(declaration,{"program","name","when","operations"});
            const auto program=declaration.at("program").get<std::string>();
            if(!order.count(program)||order.at(program)<lastOrder)throw std::runtime_error("Unknown or unordered scene participant program");
            lastOrder=order.at(program);label(declaration.at("name"));
            if(!names.insert(program+"/"+declaration.at("name").get<std::string>()).second)throw std::runtime_error("Duplicate scene participant declaration");
            validateCondition(declaration.at("when"),catalog);
            const auto& actions=declaration.at("operations");
            if(!actions.is_array()||actions.empty())throw std::runtime_error("Empty scene participant actions");
            for(const auto& action:actions){
                const bool place=action.at("op")=="place_actor";
                if((place&&op!="stage_roles")||(!place&&(op!="move_roles"||action.at("op")!="move_actor")))throw std::runtime_error("Scene participant operation mismatch");
                json_checks::fields(action,place?std::set<std::string>{"op","actor","reference","position"}:std::set<std::string>{"op","actor","position"});
                label(action.at("actor"));const auto actor=action.at("actor").get<std::string>();
                if(actor.size()>128||!actors.insert(actor).second)throw std::runtime_error("Duplicate or invalid scene participant");
                validatePosition(action.at("position"),place);
                const auto key=std::make_pair(program,actor);
                if(place){
                    const auto& reference=action.at("reference");json_checks::fields(reference,{"kind","id"});
                    const auto id=unsigned(bounded(reference.at("id"),255));
                    if(reference.at("kind")=="character")catalog.at(id);
                    else if(reference.at("kind")!="npc"||!id||id>=50||(id>7&&action.at("position")[2]==16))throw std::runtime_error("Invalid scene participant reference");
                    if(references.count(key)&&references.at(key)!=reference)throw std::runtime_error("Inconsistent scene participant reference");
                    references[key]=reference;
                }else movements.emplace_back(key,action.at("position")[2].get<unsigned>());
            }
        }
    }
    for(const auto& movement:movements){
        if(!references.count(movement.first))throw std::runtime_error("Scene movement actor has no declaration");
        const auto& reference=references.at(movement.first);
        if(reference.at("kind")=="npc"&&reference.at("id")>7&&movement.second==16)throw std::runtime_error("NPC scene movement pose outside resource layout");
    }
    programs=std::move(candidate);
}
Json StoryRuntime::identities() const {
    Json result=Json::object(),composition=Json::array();
    for(const auto& program:programs){
        const auto& document=program.document;
        const auto& identity=document.at("identity");
        result[identity.is_string()?"program:"+identity.get<std::string>():std::to_string(identity.get<unsigned>())]=program.saveIdentity;
        composition.push_back({{"program",document.at("program")},{"order",document.at("order")},{"after",document.at("after")},{"identity",program.saveIdentity}});
    }
    result["composition"]=checksum32(composition.dump());
    return result;
}
Json StoryRuntime::dialogue(const PartyRoster& party,const std::string& message,const Json& profile) const {
    std::vector<const Json*> selected;
    for(const auto& program:programs)for(const auto& edit:program.document.at("dialogues"))if(edit.at("dialogue")==message&&matches(edit.at("when"),party))selected.push_back(&edit);
    if(selected.empty())return profile;
    auto result=profile;const auto& original=profile.at("segments");Json expanded=Json::array();
    if(selected.front()->at("mode")=="replace")expanded=selected.front()->at("segments");
    else for(size_t i=0;i<=original.size();++i){for(const auto* edit:selected)if(edit->at("before")==i)for(const auto& segment:edit->at("segments"))expanded.push_back(segment);if(i<original.size())expanded.push_back(original[i]);}
    for(size_t i=0;i<expanded.size();++i)expanded[i]["end_event"]=i+1<expanded.size()?255:0;
    result["segments"]=std::move(expanded);return result;
}
}
