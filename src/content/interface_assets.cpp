#include "tt/content/interface_assets.hpp"
#include "tt/core/resource_bundle.hpp"
#include <stdexcept>

namespace tt {
namespace {
// The battle menu digits are published as one hexadecimal string of 8x8 tiles; decode it once.
std::vector<uint8_t> decodeTiles(const std::string& hex,size_t minimum){
    if(hex.size()%2)throw std::runtime_error("Invalid battle digit sheet");
    std::vector<uint8_t> bytes;
    bytes.reserve(hex.size()/2);
    for(size_t at=0;at<hex.size();at+=2){
        const auto digit=[](char value)->int{
            if(value>='0'&&value<='9')return value-'0';
            if(value>='a'&&value<='f')return value-'a'+10;
            if(value>='A'&&value<='F')return value-'A'+10;
            return -1;
        };
        const int high=digit(hex[at]),low=digit(hex[at+1]);
        if(high<0||low<0)throw std::runtime_error("Invalid battle digit sheet");
        bytes.push_back(uint8_t(high*16+low));
    }
    if(bytes.size()<minimum||bytes.size()%32)throw std::runtime_error("Invalid battle digit sheet");
    return bytes;
}
}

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
    battleListDigits=decodeTiles(definitions->at("battle").at("list_digits").get_ref<const std::string&>(),10*64);
    static const std::map<std::string,unsigned> icons{
        {"sword",1},{"bow",2},{"blade",3},{"spear",4},{"shield",5},
        {"helmet",7},{"armor",8},{"accessory",9},{"medicine",10},{"tool",12}
    };
    const auto itemsDoc=resources.json("items.json");
    if(itemsDoc.at("schema")!=1)throw std::runtime_error("Invalid items resource schema");
    for(const auto& row:itemsDoc.at("items")){
        const unsigned id=row.at("id").get<unsigned>();
        itemNames.emplace(id,row.at("name_glyphs"));
        itemDescriptions.emplace(id,row.at("description_glyphs"));
        const auto iconIt=icons.find(row.at("type").get_ref<const std::string&>());
        itemIcons.emplace(id,iconIt==icons.end()?0u:iconIt->second);
    }
    static const std::map<std::string,unsigned> skillCategoryIcons{
        {"field_heal",0},{"support",1},{"attack",2},{"special",2}
    };
    const auto skillsDoc=resources.json("skills.json");
    if(skillsDoc.at("schema")!=1)throw std::runtime_error("Invalid skills resource schema");
    for(const auto& row:skillsDoc.at("skills")){
        const unsigned id=row.at("id").get<unsigned>();
        skillNames.emplace(id,row.at("name_glyphs"));
        skillDescriptions.emplace(id,row.at("description_glyphs"));
        skillCosts.emplace(id,row.at("mp_cost").get<unsigned>());
        const auto iconIt=skillCategoryIcons.find(row.at("category").get_ref<const std::string&>());
        skillIcons.emplace(id,iconIt==skillCategoryIcons.end()?2u:iconIt->second);
    }
}

std::shared_ptr<const InterfaceAssets> Content::interfaceAssets() const {
    std::call_once(*interfaceOnce,[&]{interfaceCache=std::make_shared<const InterfaceAssets>(*this);});
    return interfaceCache;
}
}
