#include "tt/original_combat.hpp"
#include <algorithm>

namespace tt {
unsigned OriginalCombatRules::equipmentEffect(const CharacterCombatData& character,EquipmentPassive effect) const {
    unsigned rate=0;
    for(auto item:character.equipment)if(item){
        const auto& row=equipment(item);
        if(row.passive==effect)rate=std::max(rate,row.rate);
    }
    return rate;
}
bool OriginalCombatRules::equipmentImmune(const CharacterCombatData& character,SkillOperation operation) const {
    if(operation==SkillOperation::Assassinate)return equipmentEffect(character,EquipmentPassive::ImmuneAssassination)!=0;
    if(operation==SkillOperation::Sleep||operation==SkillOperation::Confusion){
        if(equipmentEffect(character,EquipmentPassive::ImmuneSleepConfusion))return true;
        if(equipmentEffect(character,operation==SkillOperation::Sleep?EquipmentPassive::ImmuneSleep:EquipmentPassive::ImmuneConfusion))return true;
    }
    const bool common=operation==SkillOperation::Sleep||operation==SkillOperation::Blind||operation==SkillOperation::Poison||operation==SkillOperation::Confusion||operation==SkillOperation::Silence;
    return common&&equipmentEffect(character,EquipmentPassive::ImmuneCommon);
}
bool OriginalCombatRules::equipmentHalfResistance(const CharacterCombatData& character,unsigned element) const {
    // The existing spell domain numbers are ice=1, earth=2, thunder=3, wind=4, fire=5.
    constexpr EquipmentPassive effects[]={EquipmentPassive::None,EquipmentPassive::IceHalf,EquipmentPassive::EarthHalf,
        EquipmentPassive::ThunderHalf,EquipmentPassive::WindHalf,EquipmentPassive::FireHalf};
    return element&&element<=5&&equipmentEffect(character,effects[element]);
}
uint64_t OriginalCombatRules::equipmentDamage(const CharacterCombatData& character,uint64_t currentHp,uint64_t damage,bool spell,unsigned element,bool halfResistance) const {
    if(!damage)return 0;
    std::vector<unsigned> rates{equipmentEffect(character,EquipmentPassive::All)};
    if(currentHp&&currentHp<=combat_arithmetic::percent(character.maxHp,30))
        rates.push_back(equipmentEffect(character,EquipmentPassive::Critical));
    if(spell){
        rates.push_back(equipmentEffect(character,EquipmentPassive::Spell));
        if(element&&!halfResistance){
            constexpr EquipmentPassive effects[]={EquipmentPassive::None,EquipmentPassive::Ice,EquipmentPassive::Earth,
                EquipmentPassive::Thunder,EquipmentPassive::Wind,EquipmentPassive::Fire};
            if(element<=5){rates.push_back(equipmentEffect(character,effects[element]));rates.push_back(equipmentEffect(character,EquipmentPassive::Elements));}
        }
    }else rates.push_back(equipmentEffect(character,EquipmentPassive::Physical));
    // Distinct small reductions compose before rounding; their effective total is capped at 15%.
    uint64_t numerator=1,denominator=1;
    for(auto rate:rates)if(rate){numerator*=100-std::min(rate,100u);denominator*=100;}
    const auto reduction=std::min(denominator-numerator,denominator*15/100);
    const auto whole=checkedMultiply(damage/denominator,reduction);
    const auto fraction=checkedMultiply(damage%denominator,reduction)/denominator;
    return std::max<uint64_t>(1,damage-whole-fraction);
}
}
