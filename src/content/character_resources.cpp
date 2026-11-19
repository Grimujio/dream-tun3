#include "tt/original_character_resources.hpp"
#include <set>
#include <stdexcept>

namespace tt {
namespace {
unsigned identity(const Json& value,unsigned maximum,const char* field){
    if(!value.is_number_integer() || value.get<int64_t>()<=0 || value.get<uint64_t>()>maximum)
        throw std::runtime_error(std::string("Invalid character resource identity: ")+field);
    return value.get<unsigned>();
}
}

OriginalCharacterResources::OriginalCharacterResources(const Content& content)
    :bundle(content),document(bundle.jsonDocument("character_packages.json")){
    if(document->at("schema")!=2 || document->contains("source_rom_sha256")
       || !document->at("characters").is_array() || !document->at("presentations").is_object())
        throw std::runtime_error("Character resource catalog schema mismatch");
    std::set<std::string> libraries;
    for(const auto& entry:document->at("presentations").items()){
        if(entry.key().empty())throw std::runtime_error("Empty character presentation key");
        for(const char* area:{"world","ui","battle"}){
            const auto& resource=entry.value().at(area);
            const std::string format=resource.at("format");
            if(format!="rgba8")
                throw std::runtime_error("Unsupported character pixel format");
            bundle.path(resource.at("file").get<std::string>());
            if(std::string(area)=="battle"){
                const std::string library=resource.at("library");
                if(library.empty() || !libraries.insert(library).second)
                    throw std::runtime_error("Duplicate or empty character frame library");
            }
        }
    }
    for(const auto& character:document->at("characters")){
        if(character.contains("story_file")||character.contains("font_file"))throw std::runtime_error("Story programs must use the independent story registry");
        if(character.contains("storage_row")||character.contains("rules_metadata"))throw std::runtime_error("Legacy character binding metadata");
        if(character.value("definition_format",std::string())!="character-rules-v2"||!character.contains("definition_file"))throw std::runtime_error("Missing unified character definition");
        const unsigned id=identity(character.at("id"),255,"id");
        const unsigned world=identity(character.at("world_actor_id"),127,"world_actor_id");
        const unsigned battle=identity(character.at("battle_actor_id"),127,"battle_actor_id");
        const std::string key=character.at("presentation");
        if(!document->at("presentations").contains(key) || !characterKeys.emplace(id,key).second
           || !worldKeys.emplace(world,key).second || !battleKeys.emplace(battle,key).second)
            throw std::runtime_error("Duplicate character resource mapping or missing presentation");
        if(character.contains("definition_file"))bundle.path(character.at("definition_file").get<std::string>());
    }
}

const Json* OriginalCharacterResources::lookup(const std::map<unsigned,std::string>& keys,unsigned id) const {
    const auto found=keys.find(id);
    return found==keys.end()?nullptr:&document->at("presentations").at(found->second);
}
const Json* OriginalCharacterResources::forCharacter(unsigned id) const {return lookup(characterKeys,id);}
const Json* OriginalCharacterResources::forWorldActor(unsigned id) const {return lookup(worldKeys,id);}
const Json* OriginalCharacterResources::forBattleActor(unsigned id) const {return lookup(battleKeys,id);}
}
