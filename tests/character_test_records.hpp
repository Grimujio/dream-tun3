#pragma once
#include "tt/original_combat.hpp"

namespace tt::test {
inline std::vector<OriginalCharacter> characterRecords(const OriginalCombatRules& rules){
    std::vector<OriginalCharacter> records;
    for(const auto& [id,definition]:rules.characterCatalog().entries())records.push_back(rules.createCharacter(id));
    return records;
}
}
