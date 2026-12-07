#include "tt/world/map_progress.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/story/campaign.hpp"
#include <stdexcept>
#include <iomanip>
#include <sstream>

namespace tt {
namespace {
MapTrigger trigger(const Json& row){
    const auto on=row.at("on").get<std::string>();
    MapTriggerKind kind;
    if(on=="step")kind=MapTriggerKind::Step;
    else if(on=="bump")kind=MapTriggerKind::Bump;
    else if(on=="interact")kind=MapTriggerKind::Interact;
    else throw std::runtime_error("Unknown compiled map trigger operation");
    auto node=row.at("target").get<std::string>();
    if(node.empty())throw std::runtime_error("Empty compiled map trigger target");
    return {kind,{std::move(node),uint16_t(json_checks::bounded(row.at("number"),65535))}};
}
}

MapTriggers sceneTriggers(const Json& catalog,unsigned map,unsigned visual,size_t cells){
    if(catalog.at("schema")!=1)throw std::runtime_error("Unsupported map trigger schema");
    std::ostringstream key;
    key<<std::hex<<std::uppercase<<std::setfill('0')<<std::setw(4)<<map<<'_'<<std::setw(4)<<visual;
    const auto& rows=catalog.at("scenes").at(key.str());
    if(!rows.is_object())throw std::runtime_error("Invalid compiled map trigger table");
    MapTriggers targets;
    for(const auto& row:rows.items()){
        const auto cell=std::stoul(row.key());
        if(cell>=cells||std::to_string(cell)!=row.key())throw std::runtime_error("Invalid compiled map trigger cell");
        targets.emplace(unsigned(cell),trigger(row.value()));
    }
    return targets;
}

void applyMapProgress(const Json& rules,const Json& triggerChanges,uint16_t mapId,const Campaign& progress,
                      std::vector<uint8_t>& attributes,MapTriggers& triggers){
    if(rules.at("schema")!=2)throw std::runtime_error("Unsupported map progress schema");
    const auto& maps=rules.at("maps");
    const auto key=std::to_string(mapId);
    if(!maps.contains(key))throw std::runtime_error("Missing map progress declaration: "+key);
    if(attributes.empty())throw std::runtime_error("Map attributes are empty");
    const auto& rows=maps.at(key);
    const auto& changes=triggerChanges.at(key);
    if(!changes.is_array()||changes.size()!=rows.size())throw std::runtime_error("Map progress trigger table mismatch");
    for(size_t index=0;index<rows.size();++index){
        const auto& rule=rows.at(index);
        const auto& condition=rule.at("when");
        bool enabled=false;
        if(condition.is_boolean())enabled=condition.get<bool>();
        else{
            json_checks::fields(condition,{"flag"});
            const auto name=condition.at("flag").get<std::string>();
            enabled=progress.mapFlag(name);
        }
        if(enabled){
            const auto cell=unsigned(json_checks::bounded(rule.at("cell"),attributes.size()-1));
            const auto& change=changes.at(index);
            if(change.is_null()) {
                const auto existing = triggers.find(cell);
                if(existing != triggers.end() && existing->second.target.number != 0) triggers.erase(existing);
            } else
                triggers.insert_or_assign(cell, trigger(change));
            attributes[cell]=uint8_t(json_checks::bounded(rule.at("attribute"),255));
        }
    }
}
}
