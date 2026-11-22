#include "tt/original_character_catalog.hpp"
#include <stdexcept>

namespace tt {
OriginalCharacterCatalog::OriginalCharacterCatalog(std::vector<OriginalCharacterDefinition> source,CharacterExperienceCurve experience)
    :experienceCurve(std::move(experience)){
    for(auto& definition:source){
        const auto id=definition.id;
        worldActors.emplace(definition.worldActorId,id);
        battleActors.emplace(definition.battleActorId,id);
        definitions.emplace(id,std::move(definition));
    }
}

const OriginalCharacterDefinition& OriginalCharacterCatalog::at(unsigned id) const {
    const auto found=definitions.find(id);
    if(found==definitions.end())throw std::runtime_error("Unknown character identity: "+std::to_string(id));
    return found->second;
}
const OriginalCharacterDefinition& OriginalCharacterCatalog::byWorldActor(unsigned id) const {
    const auto found=worldActors.find(id);
    if(found==worldActors.end())throw std::runtime_error("Unknown world character actor: "+std::to_string(id));
    return at(found->second);
}
const OriginalCharacterDefinition& OriginalCharacterCatalog::byBattleActor(unsigned id) const {
    const auto found=battleActors.find(id);
    if(found==battleActors.end())throw std::runtime_error("Unknown battle character actor: "+std::to_string(id));
    return at(found->second);
}
unsigned OriginalCharacterCatalog::battleActorForWorld(unsigned id) const {
    return id?byWorldActor(id).battleActorId:0;
}
}
