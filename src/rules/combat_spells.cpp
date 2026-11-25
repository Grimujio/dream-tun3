#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <stdexcept>

namespace tt {
unsigned OriginalCombatRules::spellAffinity(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                           const CharacterCombatData* defender) const {
    if(!element)return 0;
    unsigned group=target.type;
    if(!caster.ally)group=defender&&defender->equipment[3]?equipment(defender->equipment[3]).spellElement:0;
    if(!group)return 0;
    if(element>5||group>5)throw std::runtime_error("Spell element out of range");
    return catalog->elementalDefense.at(group-1).at(element-1);
}

uint64_t OriginalCombatRules::elementalDamage(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                              const CharacterCombatData* defender,uint64_t amount,CombatRuleSet mode) const {
    bool half=false;
    if(!caster.ally){
        if(!defender)throw std::runtime_error("Missing spell target character");
        half=equipmentHalfResistance(*defender,element);
        for(unsigned slot=4;slot<6&&!half;++slot){
            const unsigned item=defender->equipment[slot];
            if(item){
                const unsigned group=equipment(item).halfElement;
                half=group&&group==element;
            }
        }
        if(half)amount/=2;
    }
    const auto affinity=spellAffinity(element,caster,target,defender);
    if(affinity==2)amount=combat_arithmetic::boosted(amount,30,mode);
    else if(affinity)amount=combat_arithmetic::reduced(amount,30);
    return caster.ally?amount:equipmentDamage(*defender,target.hp,amount,true,element,half);
}

SpellAmounts OriginalCombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const CharacterCombatData* character,const std::vector<CombatUnit>& targets,
    const std::vector<CharacterCombatData>& targetCharacters,bool fromItem,CombatRuleSet mode,unsigned powerPercent,
    std::optional<uint64_t> itemPower) const {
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
    const auto base=itemPower&&fromItem&&!heal?*itemPower:
        combat_arithmetic::adjusted(intelligence,equipmentIntelligence+potency,mode);
    const auto total=combat_arithmetic::percent(base,powerPercent);
    const bool all=skillTargetPolicy(skill).shape==TargetShape::Group;
    if(!all&&targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    const auto perTarget=all?total/targets.size():total;
    if(!heal&&!caster.ally&&targetCharacters.size()!=targets.size())
        throw std::runtime_error("Missing spell target characters");
    SpellAmounts result;
    result.unsplit=total;
    for(unsigned i=0;i<targets.size();++i){
        const auto& target=targets[i];auto value=perTarget;
        if(heal){if(!all&&caster.ally&&target.outOfFight())value=0;}
        else value=elementalDamage(definition.element,caster,target,caster.ally?nullptr:&targetCharacters[i],value,mode);
        result.perTarget.push_back(value);
    }
    return result;
}
}
