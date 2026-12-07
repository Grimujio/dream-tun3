#include "tt/story/campaign.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/world/building_system.hpp"
#include <algorithm>

namespace tt {
Campaign::Campaign(std::reference_wrapper<const Json> progress):definition(progress){
    reset();
}

void Campaign::reset(){
    variables=definition.get().at("state").get<decltype(variables)>();
    consumedTriggers.clear();
    mapFlags.clear();
    conversationStages.clear();
    mapNpcVisibility.clear();
}

bool Campaign::matches(const Json& query, const PartyRoster& party, const OriginalInventory& inventory,
                       const BuildingSystem* buildings) const {
    if(query.is_boolean())return query.get<bool>();
    if(!query.is_object()||query.size()!=1)throw std::runtime_error("Invalid story condition query");
    const auto row=query.begin();
    const auto& op=row.key();
    const auto& value=row.value();
    if(op=="state"){
        const auto current=variable(value.at("name").get<std::string>());
        return value.contains("equals")?current==value.at("equals").get<unsigned>():current>=value.at("at_least").get<unsigned>();
    }
    if(op=="item")return inventory.quantity(value.at("id"))>=value.at("at_least").get<unsigned>();
    if(op == "flag") return mapFlags.count(value.get<std::string>()) != 0;
    if(op == "building_state") {
        if(!buildings) throw std::runtime_error("Building state condition requires BuildingSystem");
        return buildings->matchesState(value.at("building").get<std::string>(), value.at("part").get<std::string>(),
                                       value.at("state").get<std::string>());
    }
    if(op == "not") return !matches(value, party, inventory, buildings);
    if(op=="all"||op=="any"){
        const bool all=op=="all";
        for(const auto& child : value)
            if(matches(child, party, inventory, buildings) != all) return !all;
        return all;
    }
    if(op=="in_party"||op=="active"){
        const auto& formation=party.snapshot().formation;
        const auto end=op=="active"?formation.begin()+4:formation.end();
        return std::find(formation.begin(),end,value.get<unsigned>())!=end;
    }
    throw std::runtime_error("Unknown story condition query: "+op);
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

std::string Campaign::trigger(const std::string& on, unsigned map, int x, int y, const PartyRoster& party,
                              const OriginalInventory& inventory, const BuildingSystem* buildings) {
    for(const auto& row:definition.get().at("triggers")){
        const auto key=row.at("name").get<std::string>();
        if(row.at("on") != on || row.at("map") != map || (row.at("once").get<bool>() && triggerConsumed(key)) ||
           !matches(row.at("when"), party, inventory, buildings))
            continue;
        if(row.contains("at")&&(row.at("at")[0]!=x||row.at("at")[1]!=y))continue;
        if(row.at("once").get<bool>())consumedTriggers.insert(key);
        return row.at("entry");
    }
    return {};
}

Json Campaign::encode() const {return {{"version",1},{"state",variables},{"consumed",consumedTriggers}};}

void Campaign::restore(const Json& state){
    json_checks::requiredFields(state, { "version", "state" });
    if(state.at("version")!=1)throw std::runtime_error("Unknown campaign checkpoint version");
    const auto& saved = state.at("state");
    if(!saved.is_object()) throw std::runtime_error("Campaign state table mismatch");
    auto candidate = definition.get().at("state").get<decltype(variables)>();
    for(const auto& entry : saved.items()) {
        const auto found = candidate.find(entry.key());
        if(found == candidate.end()) throw std::runtime_error("Unknown campaign state in save");
        found->second = unsigned(json_checks::bounded(entry.value(), 65535));
    }
    std::set<std::string> known,restored;
    for(const auto& trigger:definition.get().at("triggers"))
        if(trigger.at("once").get<bool>())known.insert(trigger.at("name").get<std::string>());
    const auto consumed = state.contains("consumed") ? state.at("consumed") : Json::array();
    if(!consumed.is_array() || consumed.size() > known.size())
        throw std::runtime_error("Invalid campaign trigger checkpoint");
    for(const auto& trigger : consumed) {
        const auto key=trigger.get<std::string>();
        if(!known.count(key)||!restored.insert(key).second)
            throw std::runtime_error("Unknown/duplicate consumed campaign trigger");
    }
    variables = std::move(candidate);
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
    const auto savedFlags = state.contains("progress_flags") ? state.at("progress_flags") : Json::array();
    if(!savedFlags.is_array()||savedFlags.size()>flags.size())throw std::runtime_error("Invalid world progress flags");
    for(const auto& value:savedFlags){
        if(!candidate.setMapFlag(value.get<std::string>(),true,flags))
            throw std::runtime_error("Duplicate world progress flag");
    }
    const auto savedStages = state.contains("conversation_stages") ? state.at("conversation_stages") : Json::object();
    if(!savedStages.is_object()||savedStages.size()>groups.size())throw std::runtime_error("Invalid NPC dialogue state");
    for(const auto& row:savedStages.items())
        candidate.setConversationStage(row.key(),row.value().get<std::string>(),groups.at(row.key()));
    const auto savedVisibility = state.contains("npc_visibility") ? state.at("npc_visibility") : Json::object();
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
