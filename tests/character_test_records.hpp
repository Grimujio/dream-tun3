#pragma once
#include "tt/rules/combat.hpp"

namespace tt::test {
inline std::vector<Character> characterRecords(const CombatRules& rules){
    std::vector<Character> records;
    for(const auto& [id,definition]:rules.characterCatalog().entries())records.push_back(rules.createCharacter(id));
    return records;
}
}
