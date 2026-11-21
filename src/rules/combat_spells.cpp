#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
std::vector<uint16_t> OriginalCombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const CharacterCombatData* character,const std::vector<CombatUnit>& targets,
    const std::vector<CharacterCombatData>& targetCharacters,bool fromItem) const {
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell target count");
    const auto& definition=data.at("skills").at(skill);const std::string operation=definition.at("operation");
    const bool heal=operation=="heal_hp";
    if(!heal&&operation!="elemental_damage")throw std::runtime_error("Spell does not use an amount kernel: "+operation);
    int64_t intelligence=0;
    if(!caster.ally)intelligence=enemy(caster.enemyId).at("intelligence");
    else if(heal||!fromItem){
        if(!character)throw std::runtime_error("Missing spell caster character");
        intelligence=int64_t(character->intelligence)+equipmentStats(*character).intelligence;
    }
    const unsigned potency=definition.at(heal?"healing_base_power":"offensive_base_power");
    const unsigned total=combat_arithmetic::cyclicValue(intelligence+potency);
    const bool all=skillTargetPolicy(skill).shape==TargetShape::Group;
    if(!all&&targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    const unsigned perTarget=all?total/unsigned(targets.size()):total;
    unsigned element=heal?0:definition.at("offensive_element").get<unsigned>();
    auto resistance=[&](unsigned group,unsigned value){
        if(!element||!group)return value;
        if(element>5||group>5)throw std::runtime_error("Spell element out of range");
        const unsigned affinity=data.at("elemental_defense").at(group-1).at(element-1);
        if(affinity==2)return combat_arithmetic::boosted(value,30);
        if(affinity)return combat_arithmetic::reduced(value,30);
        return value;
    };
    std::vector<uint16_t> result;
    for(unsigned i=0;i<targets.size();++i){
        const auto& target=targets[i];unsigned value=perTarget;
        if(heal){if(!all&&caster.ally&&target.outOfFight())value=0;}
        else if(!caster.ally){
            if(targetCharacters.size()!=targets.size())throw std::runtime_error("Missing spell target characters");
            const auto& c=targetCharacters[i];
            bool half=equipmentHalfResistance(c,element);
            for(unsigned slot=4;slot<6;++slot){
                unsigned item=c.equipment[slot];if(!item)continue;
                if(item<337||item>368)throw std::runtime_error("Spell resistance accessory outside table");
                unsigned group=data.at("accessory_element_resistance").at(item-337);
                if(group&&group==element){half=true;break;}
            }
            if(half)value/=2;
            if(element&&c.equipment[3])value=resistance(data.at("skill_equipment_rows").at(std::to_string(c.equipment[3])).at("type"),value);
            value=equipmentDamage(c,target.hp,value,true,element,half);
        }else if(element&&target.type)value=resistance(target.type,value);
        result.push_back(uint16_t(std::min(value,999u)));
    }
    return result;
}
}
