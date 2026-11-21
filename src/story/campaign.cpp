#include "tt/story/campaign.hpp"
#include "tt/story/runtime.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>

namespace tt {
void Campaign::load(const Content& content,Json& graph){
    const ResourceBundle resources(content);
    if(!resources.contains("story_campaign.json")){
        definition=std::make_shared<const Json>(Json::object());
        reset();
        return;
    }
    definition=resources.jsonDocument("story_campaign.json");
    json_checks::fields(*definition,{"schema","nodes","state","triggers","sources"});
    if(definition->at("schema")!=2)throw std::runtime_error("story_campaign.json: invalid campaign schema");
    Json candidate=graph;
    for(const auto& entry:definition->at("nodes").items())candidate["nodes"][entry.key()]=entry.value();
    graph=std::move(candidate);
    reset();
}

void Campaign::reset(){
    variables=enabled()?definition->at("state").get<decltype(variables)>():decltype(variables){};
    consumedTriggers.clear();
    mapFlags.clear();
    conversationStages.clear();
    mapNpcVisibility.clear();
}

bool Campaign::matches(const Json& query,const PartyRoster& party,const OriginalInventory& inventory) const {
    if(query.is_boolean())return query.get<bool>();
    const auto row=query.begin();
    const auto& op=row.key();
    const auto& value=row.value();
    if(op=="state"){
        const auto current=variable(value.at("name").get<std::string>());
        return value.contains("equals")?current==value.at("equals").get<unsigned>():current>=value.at("at_least").get<unsigned>();
    }
    if(op=="item")return inventory.quantity(value.at("id"))>=value.at("at_least").get<unsigned>();
    if(op=="not")return !matches(value,party,inventory);
    if(op=="all"||op=="any"){
        const bool all=op=="all";
        for(const auto& child:value)if(matches(child,party,inventory)!=all)return !all;
        return all;
    }
    return StoryRuntime::matches(query,party);
}

void Campaign::setVariable(const std::string& key,unsigned value){
    const auto found=variables.find(key);
    if(found==variables.end()||value>65535)throw std::runtime_error("Unknown/out-of-range campaign state");
    found->second=value;
}

void Campaign::incrementVariable(const std::string& key,unsigned amount){
    auto& current=variables.at(key);
    if(amount>65535-current)throw std::runtime_error("Campaign counter overflow: "+key);
    current+=amount;
}

std::string Campaign::trigger(const std::string& on,unsigned map,int x,int y,const PartyRoster& party,const OriginalInventory& inventory){
    if(!enabled())return {};
    for(const auto& row:definition->at("triggers")){
        const auto key=row.at("name").get<std::string>();
        if(row.at("on")!=on||row.at("map")!=map||(row.at("once").get<bool>()&&triggerConsumed(key))||!matches(row.at("when"),party,inventory))continue;
        if(row.contains("at")&&(row.at("at")[0]!=x||row.at("at")[1]!=y))continue;
        if(row.at("once").get<bool>())consumedTriggers.insert(key);
        return row.at("entry");
    }
    return {};
}

Json Campaign::encode() const {return {{"version",1},{"state",variables},{"consumed",consumedTriggers}};}

void Campaign::restore(const Json& state){
    json_checks::fields(state,{"version","state","consumed"});
    if(state.at("version")!=1)throw std::runtime_error("Unknown campaign checkpoint version");
    const auto& candidate=state.at("state");
    if(!candidate.is_object()||candidate.size()!=variables.size())throw std::runtime_error("Campaign state table mismatch");
    for(const auto& entry:candidate.items()){
        if(!variables.count(entry.key()))throw std::runtime_error("Unknown campaign state in save");
        json_checks::bounded(entry.value(),65535);
    }
    std::set<std::string> known,restored;
    for(const auto& trigger:definition->value("triggers",Json::array()))
        if(trigger.at("once").get<bool>())known.insert(trigger.at("name").get<std::string>());
    if(!state.at("consumed").is_array()||state.at("consumed").size()>known.size())
        throw std::runtime_error("Invalid campaign trigger checkpoint");
    for(const auto& trigger:state.at("consumed")){
        const auto key=trigger.get<std::string>();
        if(!known.count(key)||!restored.insert(key).second)
            throw std::runtime_error("Unknown/duplicate consumed campaign trigger");
    }
    variables=candidate.get<decltype(variables)>();
    consumedTriggers=std::move(restored);
}

bool Campaign::setMapFlag(const std::string& name,bool enabled,const Json& declaredFlags){
    if(std::find(declaredFlags.begin(),declaredFlags.end(),Json(name))==declaredFlags.end())
        throw std::runtime_error("Unknown world progress flag: "+name);
    return enabled?mapFlags.insert(name).second:mapFlags.erase(name)!=0;
}

std::string Campaign::conversationStage(const std::string& group,const Json& declaration) const {
    const auto found=conversationStages.find(group);
    return found==conversationStages.end()?declaration.at("order").at(0).get<std::string>():found->second;
}

void Campaign::setConversationStage(const std::string& group,const std::string& stage,const Json& declaration){
    if(!declaration.at("profiles").contains(stage))throw std::runtime_error("Unknown NPC dialogue stage: "+group+"/"+stage);
    conversationStages.insert_or_assign(group,stage);
}

void Campaign::advanceConversation(const std::string& group,const Json& declaration){
    const auto& order=declaration.at("order");
    const auto current=conversationStage(group,declaration);
    const auto found=std::find(order.begin(),order.end(),Json(current));
    if(found==order.end()||std::next(found)==order.end())throw std::runtime_error("NPC dialogue has no next stage: "+group);
    setConversationStage(group,std::next(found)->get<std::string>(),declaration);
}

bool Campaign::mapNpcVisible(unsigned map,const std::string& actor,bool defaultVisible) const {
    const auto found=mapNpcVisibility.find(map);
    return found==mapNpcVisibility.end()?defaultVisible:found->second.count(actor)!=0;
}

void Campaign::setMapNpcVisibility(unsigned map,const Json& visible,const Json& declaration){
    if(!visible.is_array())throw std::runtime_error("Invalid NPC visibility list");
    std::set<std::string> declared,shown;
    for(const auto& actor:declaration.at("actors"))declared.insert(actor.at("name").get<std::string>());
    for(const auto& value:visible){
        const auto name=value.get<std::string>();
        if(!declared.count(name)||!shown.insert(name).second)throw std::runtime_error("Invalid NPC visibility target: "+name);
    }
    mapNpcVisibility.insert_or_assign(map,std::move(shown));
}

Json Campaign::encodeWorldProgress() const {
    auto visibility=Json::object();
    for(const auto& entry:mapNpcVisibility)visibility[std::to_string(entry.first)]=entry.second;
    return {{"progress_flags",mapFlags},{"conversation_stages",conversationStages},{"npc_visibility",std::move(visibility)}};
}

void Campaign::restoreWorldProgress(const Json& state,const Json& flags,const Json& groups,const Json& maps){
    auto candidate=*this;
    candidate.mapFlags.clear();
    candidate.conversationStages.clear();
    candidate.mapNpcVisibility.clear();
    const auto& savedFlags=state.at("progress_flags");
    if(!savedFlags.is_array()||savedFlags.size()>flags.size())throw std::runtime_error("Invalid world progress flags");
    for(const auto& value:savedFlags){
        if(!candidate.setMapFlag(value.get<std::string>(),true,flags))
            throw std::runtime_error("Duplicate world progress flag");
    }
    const auto& savedStages=state.at("conversation_stages");
    if(!savedStages.is_object()||savedStages.size()>groups.size())throw std::runtime_error("Invalid NPC dialogue state");
    for(const auto& row:savedStages.items())
        candidate.setConversationStage(row.key(),row.value().get<std::string>(),groups.at(row.key()));
    const auto& savedVisibility=state.at("npc_visibility");
    if(!savedVisibility.is_object()||savedVisibility.size()>maps.size())throw std::runtime_error("Invalid NPC visibility table");
    for(const auto& row:savedVisibility.items()){
        size_t used=0;
        const auto map=std::stoul(row.key(),&used);
        if(used!=row.key().size()||map>65535||std::to_string(map)!=row.key())
            throw std::runtime_error("Unknown NPC visibility map");
        candidate.setMapNpcVisibility(unsigned(map),row.value(),maps.at(row.key()));
    }
    *this=std::move(candidate);
}
}
