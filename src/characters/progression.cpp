#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
namespace {
void advanceLevel(CharacterCombatData& character,const std::vector<CharacterLevelDefinition>& growth){
    character.xp+=character.remainingXp;
    ++character.level;
    const auto& row=growth.at(character.level-1);
    character.maxHp=uint16_t(character.maxHp+row.maxHp);
    character.maxMp=uint16_t(character.maxMp+row.maxMp);
    character.strength=uint16_t(character.strength+row.strength);
    character.defense=uint16_t(character.defense+row.defense);
    character.intelligence=uint16_t(character.intelligence+row.intelligence);
    character.speed=uint16_t(character.speed+row.speed);
    character.remainingXp=uint16_t(row.experience);
}
std::optional<unsigned> learnedAt(const std::vector<CharacterSkillNotice>& notifications,unsigned level){
    for(const auto& entry:notifications)
        if(entry.level==level)return entry.name;
    return std::nullopt;
}
}
OriginalCharacter OriginalCombatRules::createCharacter(unsigned id) const {
    return characterDefinition(id).initial;
}
OriginalCharacter OriginalCombatRules::createCharacter(unsigned id,unsigned level) const {
    auto c=createCharacter(id);
    if(level<c.level||level>99)throw std::runtime_error("Invalid character creation level");
    const auto& growth=characterDefinition(c.id).growth;
    while(c.level<level)advanceLevel(c,growth);
    c.hp=c.maxHp;c.mp=c.maxMp;
    return c;
}
CharacterGrowth OriginalCombatRules::gainExperience(const CharacterCombatData& character,uint16_t share) const {
    if(!character.level||character.level>99)throw std::runtime_error("Invalid growth level");
    CharacterGrowth result{character,{},false};
    auto& next=result.character;
    const auto& definition=characterDefinition(character.id);
    const auto& growth=definition.growth;
    const auto& notifications=definition.skillNotices;
    while(next.level<99&&next.remainingXp<=share){
        share=uint16_t(share-next.remainingXp);
        advanceLevel(next,growth);
        result.levels.push_back({next,learnedAt(notifications,next.level)});
    }
    // At level 99 the source skips the remaining share and recovery branch.
    if(next.level<99){
        next.remainingXp=uint16_t(next.remainingXp-share);
        next.xp+=share;
        result.restoreResources=!result.levels.empty();
    }
    return result;
}
}
