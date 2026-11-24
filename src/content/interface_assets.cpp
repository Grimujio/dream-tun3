#include "tt/content/interface_assets.hpp"
#include "tt/core/resource_bundle.hpp"
#include <stdexcept>

namespace tt {
InterfaceAssets::InterfaceAssets(const Content& content)
    :definitions(ResourceBundle(content).jsonDocument("original_interface.json")),
     characterResources(content.characterResources()){
    const ResourceBundle resources(content);
    for(const auto& group:{"menu","shop"})for(const auto& entry:definitions->at(group).items())
        if(entry.value().is_object()&&entry.value().contains("file")){
            const std::string path=entry.value().at("file");
            if(banks.count(path))continue;
            const auto raw=resources.bytes(path);
            if(raw.size()!=entry.value().at("bytes").get<size_t>())throw std::runtime_error("Invalid interface asset "+path);
            banks.emplace(path,std::vector<uint8_t>(raw.begin(),raw.end()));
        }
    for(const auto& character:characterResources->characters()){
        const unsigned actor=character.at("world_actor_id");
        const auto* presentation=characterResources->forWorldActor(actor);
        if(!presentation)throw std::runtime_error("Unknown character interface actor");
        const std::string file=presentation->at("ui").at("file");
        if(!characterImages.count(file))characterImages.emplace(file,SpriteBank(*characterResources,file));
    }
}

std::shared_ptr<const InterfaceAssets> Content::interfaceAssets() const {
    std::call_once(*interfaceOnce,[&]{interfaceCache=std::make_shared<const InterfaceAssets>(*this);});
    return interfaceCache;
}
}
