#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
std::vector<uint64_t> OriginalCombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const CharacterCombatData* character,const std::vector<CombatUnit>& targets,
    const std::vector<CharacterCombatData>& targetCharacters,bool fromItem,CombatRuleSet mode) const {
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell target count");
    const auto& definition=this->skill(skill);
    const bool heal=definition.operation==SkillOperation::Heal;
    if(!heal&&definition.operation!=SkillOperation::ElementalDamage)throw std::runtime_error("Spell does not use an amount kernel");
    uint64_t intelligence=0;
    int64_t equipmentIntelligence=0;
    if(!caster.ally)intelligence=enemy(caster.enemyId).intelligence;
    else if(heal||!fromItem){
        if(!character)throw std::runtime_error("Missing spell caster character");
        intelligence=character->intelligence;
        equipmentIntelligence=equipmentStats(*character).intelligence;
    }
    const unsigned potency=heal?definition.healingPower:definition.offensivePower;
    const auto total=combat_arithmetic::adjusted(intelligence,equipmentIntelligence+potency,mode);
    const bool all=skillTargetPolicy(skill).shape==TargetShape::Group;
    if(!all&&targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    const auto perTarget=all?total/targets.size():total;
    const unsigned element=heal?0:definition.element;
    auto resistance=[&](unsigned group,uint64_t value){
        if(!element||!group)return value;
        if(element>5||group>5)throw std::runtime_error("Spell element out of range");
        const unsigned affinity=catalog->elementalDefense.at(group-1).at(element-1);
        if(affinity==2)return combat_arithmetic::boosted(value,30,mode);
        if(affinity)return combat_arithmetic::reduced(value,30);
        return value;
    };
    std::vector<uint64_t> result;
    for(unsigned i=0;i<targets.size();++i){
        const auto& target=targets[i];auto value=perTarget;
        if(heal){if(!all&&caster.ally&&target.outOfFight())value=0;}
        else if(!caster.ally){
            if(targetCharacters.size()!=targets.size())throw std::runtime_error("Missing spell target characters");
            const auto& c=targetCharacters[i];
            bool half=equipmentHalfResistance(c,element);
            for(unsigned slot=4;slot<6;++slot){
                unsigned item=c.equipment[slot];if(!item)continue;
                const unsigned group=equipment(item).halfElement;
                if(group&&group==element){half=true;break;}
            }
            if(half)value/=2;
            if(element&&c.equipment[3])value=resistance(equipment(c.equipment[3]).spellElement,value);
            value=equipmentDamage(c,target.hp,value,true,element,half);
        }else if(element&&target.type)value=resistance(target.type,value);
        result.push_back(mode==CombatRuleSet::LegacyCompatible?std::min<uint64_t>(value,999):value);
    }
    return result;
}
}
