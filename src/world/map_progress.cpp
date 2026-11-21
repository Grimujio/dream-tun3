#include "tt/world/map_progress.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/story/campaign.hpp"
#include <stdexcept>

namespace tt {
void applyMapProgress(const Json& rules,uint16_t mapId,const Campaign& progress,std::vector<uint8_t>& attributes){
    if(rules.at("schema")!=2)throw std::runtime_error("Unsupported map progress schema");
    const auto& maps=rules.at("maps");
    const auto key=std::to_string(mapId);
    if(!maps.contains(key))throw std::runtime_error("Missing map progress declaration: "+key);
    if(attributes.empty())throw std::runtime_error("Map attributes are empty");
    auto result=attributes;
    for(const auto& rule:maps.at(key)){
        const auto& condition=rule.at("when");
        bool enabled=false;
        if(condition.is_boolean())enabled=condition.get<bool>();
        else{
            json_checks::fields(condition,{"flag"});
            const auto name=condition.at("flag").get<std::string>();
            enabled=progress.mapFlag(name);
        }
        if(enabled){
            const auto cell=json_checks::bounded(rule.at("cell"),result.size()-1);
            result[cell]=uint8_t(json_checks::bounded(rule.at("attribute"),255));
        }
    }
    attributes=std::move(result);
}
}
