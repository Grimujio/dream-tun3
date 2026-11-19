#include "tt/story/campaign.hpp"
#include "tt/story/runtime.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"

namespace tt {
void Campaign::load(const Content& content,Json& graph){
    const ResourceBundle resources(content);
    if(!resources.contains("story_campaign.json")){
        definition=std::make_shared<const Json>(Json::object());
        reset();
        return;
    }
    definition=resources.jsonDocument("story_campaign.json");
    Json candidate=graph;
    for(const auto& entry:definition->at("nodes").items())candidate["nodes"][entry.key()]=entry.value();
    graph=std::move(candidate);
    reset();
}

void Campaign::reset(){
    values=enabled()?definition->at("state"):Json::object();
    consumed.clear();
}

bool Campaign::matches(const Json& query,const PartyRoster& party,const OriginalInventory& inventory) const {
    if(query.is_boolean())return query.get<bool>();
    const auto row=query.begin();
    const auto& op=row.key();
    const auto& value=row.value();
    if(op=="state"){
        const auto current=values.at(value.at("name").get<std::string>()).get<unsigned>();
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

void Campaign::set(const std::string& key,unsigned value){
    if(!values.contains(key)||value>65535)throw std::runtime_error("Unknown/out-of-range campaign state");
    values[key]=value;
}

void Campaign::increment(const std::string& key,unsigned amount){
    if(!values.contains(key)||amount>65535)throw std::runtime_error("Unknown/out-of-range campaign increment");
    const auto current=values.at(key).get<unsigned>();
    if(amount>65535-current)throw std::runtime_error("Campaign counter overflow: "+key);
    values[key]=current+amount;
}

std::string Campaign::trigger(const std::string& on,unsigned map,int x,int y,const PartyRoster& party,const OriginalInventory& inventory){
    if(!enabled())return {};
    for(const auto& row:definition->at("triggers")){
        const auto key=row.at("name").get<std::string>();
        if(row.at("on")!=on||row.at("map")!=map||(row.at("once").get<bool>()&&consumed.count(key))||!matches(row.at("when"),party,inventory))continue;
        if(row.contains("at")&&(row.at("at")[0]!=x||row.at("at")[1]!=y))continue;
        if(row.at("once").get<bool>())consumed.insert(key);
        return row.at("entry");
    }
    return {};
}

Json Campaign::encode() const {return {{"version",1},{"state",values},{"consumed",consumed}};}

void Campaign::restore(const Json& state){
    json_checks::fields(state,{"version","state","consumed"});
    if(state.at("version")!=1)throw std::runtime_error("Unknown campaign checkpoint version");
    const auto& candidate=state.at("state");
    if(!candidate.is_object()||candidate.size()!=values.size())throw std::runtime_error("Campaign state table mismatch");
    for(const auto& entry:candidate.items()){
        if(!values.contains(entry.key()))throw std::runtime_error("Unknown campaign state in save");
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
    values=candidate;
    consumed=std::move(restored);
}
}
