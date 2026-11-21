#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
namespace {
void advanceLevel(CharacterCombatData& character,const Json& growth){
    character.xp+=character.remainingXp;
    ++character.level;
    const auto& row=growth.at(character.level-1);
    if(row.at("level")!=character.level)throw std::runtime_error("Growth level ordering mismatch");
    const auto& gains=row.at("attribute_gains");
    character.maxHp=uint16_t(character.maxHp+gains.at("max_hp").get<unsigned>());
    character.maxMp=uint16_t(character.maxMp+gains.at("max_mp").get<unsigned>());
    character.strength=uint16_t(character.strength+gains.at("strength").get<unsigned>());
    character.defense=uint16_t(character.defense+gains.at("defense").get<unsigned>());
    character.intelligence=uint16_t(character.intelligence+gains.at("intelligence").get<unsigned>());
    character.speed=uint16_t(character.speed+gains.at("speed").get<unsigned>());
    character.remainingXp=row.at("xp_requirement_table_word");
}
std::optional<unsigned> learnedAt(const Json& notifications,unsigned level){
    for(const auto& entry:notifications)
        if(entry.at("level")==level)return entry.at("special_name_index").get<unsigned>();
    return std::nullopt;
}
}
OriginalCharacter OriginalCombatRules::createCharacter(unsigned id) const {
    const auto& initial=characterDefinition(id).at("initial");
    OriginalCharacter c;
    c.id=uint8_t(id);c.level=initial.at("level");
    c.intelligence=initial.at("intelligence");c.speed=initial.at("speed");
    c.hp=initial.at("hp");c.maxHp=initial.at("max_hp");
    c.mp=initial.at("mp");c.maxMp=initial.at("max_mp");
    c.strength=initial.at("strength");c.defense=initial.at("defense");
    c.xp=initial.at("xp");c.remainingXp=initial.at("remaining_xp_word");
    c.equipment=initial.at("equipment_ids").get<std::array<uint16_t,6>>();
    c.tactics=initial.at("tactic_slots").get<std::array<uint8_t,30>>();
    return c;
}
OriginalCharacter OriginalCombatRules::createCharacter(unsigned id,unsigned level) const {
    auto c=createCharacter(id);
    if(level<c.level||level>99)throw std::runtime_error("Invalid character creation level");
    const auto& growth=characterDefinition(c.id).at("growth_by_level");
    while(c.level<level)advanceLevel(c,growth);
    c.hp=c.maxHp;c.mp=c.maxMp;
    return c;
}
CharacterGrowth OriginalCombatRules::gainExperience(const CharacterCombatData& character,uint16_t share) const {
    if(!character.level||character.level>99)throw std::runtime_error("Invalid growth level");
    CharacterGrowth result{character,{},false};
    auto& next=result.character;
    const auto& definition=characterDefinition(character.id);
    const auto& growth=definition.at("growth_by_level");
    const auto& notifications=definition.at("special_notifications");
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
