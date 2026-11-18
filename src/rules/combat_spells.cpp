#include "tt/original_combat.hpp"
#include "tt/rules/accessory_bonuses.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
std::vector<uint16_t> OriginalCombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const OriginalCharacter* character,const std::vector<CombatUnit>& targets,
    const std::vector<OriginalCharacter>& targetCharacters,bool fromItem) const {
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell target count");
    const auto& definition=data.at("skills").at(skill);const std::string operation=definition.at("operation");
    const bool heal=operation=="heal_hp";
    if(!heal&&operation!="elemental_damage")throw std::runtime_error("Spell does not use an amount kernel: "+operation);
    unsigned intelligence=0;
    if(!caster.ally)intelligence=enemy(caster.enemyId).at("intelligence");
    else if(heal||!fromItem){
        if(!character)throw std::runtime_error("Missing spell caster character");
        intelligence=character->intelligence;
        intelligence=uint16_t(intelligence+accessoryBonuses(*character).intelligence);
        for(unsigned slot=0;slot<4;++slot){
            const unsigned item=character->equipment[slot];if(!item)continue;
            unsigned value=data.at("skill_equipment_rows").at(std::to_string(item)).at("intelligence");
            intelligence=uint16_t(intelligence+(value<128?int(value):int(value)-256));
        }
    }
    unsigned amount=uint16_t(intelligence+definition.at(heal?"healing_base_power":"offensive_base_power").get<unsigned>());
    const bool all=definition.at("all_targets_mask_bit").get<bool>();
    if(all)amount/=unsigned(targets.size());
    else if(targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    unsigned element=heal?0:definition.at("offensive_element").get<unsigned>();
    auto resistance=[&](unsigned group,unsigned value){
        if(!element||!group)return value;
        if(element>5||group>5)throw std::runtime_error("Spell element out of range");
        unsigned effect=data.at("elemental_defense").at(group-1).at(element-1);
        unsigned delta=value*30/100;
        return effect?unsigned(uint16_t(value+(effect==2?int(delta):-int(delta)))):value;
    };
    std::vector<uint16_t> result;
    for(unsigned i=0;i<targets.size();++i){
        const auto& target=targets[i];unsigned value=amount;
        if(heal){if(!all&&caster.ally&&(target.flags&64))value=0;}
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
            if(half)value>>=1;
            if(element&&c.equipment[3])value=resistance(data.at("skill_equipment_rows").at(std::to_string(c.equipment[3])).at("type"),value);
            value=equipmentDamage(c,value,true,element,half);
        }else if(element&&target.type)value=resistance(target.type,value);
        result.push_back(uint16_t(std::min(value,999u)));
    }
    return result;
}
}
