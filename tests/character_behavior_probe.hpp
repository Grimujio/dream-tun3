#pragma once
#include "tt/characters/character_record.hpp"
#include "tt/original_combat.hpp"
#include "character_test_records.hpp"

// Component fixtures, including levels below recruitment minima. These values
// characterize the pre-refactor rules; they are not natural-playthrough evidence.
inline tt::Json characterBehavior(const tt::OriginalCombatRules& rules) {
    tt::Json result=tt::Json::array();
    for(const auto& initial:tt::test::characterRecords(rules)){
        for(unsigned level=1;level<=99;++level){
            auto character=initial;
            character.level=uint8_t(level);
            character.remainingXp=uint16_t(rules.characterDefinition(character.id).growth.at(level-1).experience);
            character.hp=character.maxHp/2;character.mp=character.maxMp/2;
            tt::Json observation={{"before",character},{"specials",rules.specialSkills(character)}};
            observation["experience"]=tt::Json::array();
            for(unsigned share:{0u,1u,character.remainingXp?unsigned(character.remainingXp-1):0u,
                                unsigned(character.remainingXp),65535u}){
                auto after=character;
                const auto growth=rules.gainExperience(character,uint16_t(share));
                static_cast<tt::CharacterCombatData&>(after)=growth.character;
                if(growth.restoreResources){after.hp=after.maxHp;after.mp=after.maxMp;}
                observation["experience"].push_back({{"share",share},{"grew",growth.levels.size()},{"after",after}});
            }
            result.push_back({{"id",character.id},{"level",level},
                              {"crc32",tt::checksum32(observation.dump())}});
        }
    }
    return result;
}
