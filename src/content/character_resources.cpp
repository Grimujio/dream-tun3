#include "tt/original_character_resources.hpp"

namespace tt {

OriginalCharacterResources::OriginalCharacterResources(const Content& content)
    :bundle(content),document(bundle.jsonDocument("character_packages.json")){
    if(document->at("schema")!=3)throw std::runtime_error("Unsupported character registry schema");
    for(const auto& character:document->at("characters")){
        const unsigned id=character.at("id");
        const unsigned world=character.at("world_actor_id");
        const unsigned battle=character.at("battle_actor_id");
        const std::string key=character.at("presentation");
        characterKeys.emplace(id,key);
        worldKeys.emplace(world,key);
        battleKeys.emplace(battle,key);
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
