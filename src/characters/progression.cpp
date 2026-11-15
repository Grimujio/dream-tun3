#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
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
    while(c.level<level)gainExperience(c,c.remainingXp);
    c.hp=c.maxHp;c.mp=c.maxMp;
    return c;
}
unsigned OriginalCombatRules::gainExperience(OriginalCharacter& c,uint16_t share) const {
    if(!c.level||c.level>99)throw std::runtime_error("Invalid growth level");
    const unsigned before=c.level;
    const auto& table=characterDefinition(c.id).at("growth_by_level");
    bool grew=false;
    while(c.level<99){
        if(c.remainingXp>share){
            if(grew){c.hp=c.maxHp;c.mp=c.maxMp;}
            c.remainingXp=uint16_t(c.remainingXp-share);c.xp+=share;
            break;
        }
        c.xp+=c.remainingXp;share=uint16_t(share-c.remainingXp);++c.level;grew=true;
        const auto& row=table.at(c.level-1);
        if(row.at("level")!=c.level)throw std::runtime_error("Growth level ordering mismatch");
        const auto& gains=row.at("attribute_gains");
        c.maxHp=uint16_t(c.maxHp+gains.at("max_hp").get<unsigned>());
        c.maxMp=uint16_t(c.maxMp+gains.at("max_mp").get<unsigned>());
        c.strength=uint16_t(c.strength+gains.at("strength").get<unsigned>());
        c.defense=uint16_t(c.defense+gains.at("defense").get<unsigned>());
        c.intelligence=uint16_t(c.intelligence+gains.at("intelligence").get<unsigned>());
        c.speed=uint16_t(c.speed+gains.at("speed").get<unsigned>());
        c.remainingXp=row.at("xp_requirement_table_word");
    }
    // At level 99 the source skips the remaining share and recovery branch.
    return c.level-before;
}
}
