#include "tt/original_combat.hpp"
#include "tt/core/content.hpp"
#include <iostream>

int main(int argc,char** argv){
    if(argc!=2){std::cerr<<"Usage: tunshi_inspect <compiled-resource-directory>\n";return 2;}
    try{
        const tt::Content content(tt::fs::u8path(argv[1]));
        const tt::OriginalCombatRules rules(content.combatCatalog());
        tt::Json entries=tt::Json::array();
        for(const auto& pair:rules.characterCatalog().entries()){
            const auto& definition=pair.second;
            const auto character=rules.createCharacter(definition.id);
            entries.push_back({{"id",character.id},{"level",character.level},
                {"world_actor",definition.worldActorId},{"battle_actor",definition.battleActorId},
                {"presentation",definition.presentation}});
        }
        std::cout<<tt::Json({{"characters",entries}}).dump(2)<<'\n';
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
