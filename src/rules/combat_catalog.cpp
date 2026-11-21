#include "tt/rules/combat_catalog.hpp"
#include <stdexcept>

namespace tt {
const EnemyDefinition& OriginalCombatCatalog::enemy(unsigned id) const{
    if(!id||id>enemies.size())throw std::out_of_range("Unknown enemy ID");
    return enemies[id-1];
}
const SkillDefinition& OriginalCombatCatalog::skill(unsigned id) const{return skills.at(id);}
const EquipmentBattleDefinition& OriginalCombatCatalog::equipmentItem(unsigned id) const{return equipment.at(id);}
const EnemyFormation& OriginalCombatCatalog::formation(unsigned kind,unsigned choice) const {
    return formations.at(formationIndex.at({kind,choice}));
}
}
