#include "tt/rules/combat.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
TacticHealingAmounts tacticHealingAmounts(uint64_t baseIntelligence, int64_t equipmentIntelligence, unsigned potency,
                                          unsigned powerPercent, size_t targetCount) {
    if(!targetCount) throw std::invalid_argument("Healing requires a recipient");
    const auto base = combat_arithmetic::adjusted(baseIntelligence, equipmentIntelligence + potency);
    const auto total = combat_arithmetic::percent(base, powerPercent);
    return { total, total / targetCount };
}

unsigned CombatRules::spellAffinity(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                           const CharacterCombatData*) const {
    // Only enemies carry an element; party members have none, whoever casts.
    (void)caster;
    if(!element||target.ally||!target.type)return 0;
    if(element>5||target.type>5)throw std::runtime_error("Spell element out of range");
    return catalog->elementalDefense.at(element-1).at(target.type-1);
}

uint64_t CombatRules::elementalDamage(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                              const CharacterCombatData* defender,uint64_t amount) const {
    bool half=false;
    if(!caster.ally){
        if(!defender)throw std::runtime_error("Missing spell target character");
        half=equipmentHalfResistance(*defender,element);
        if(half)amount/=2;
    }
    const auto affinity=spellAffinity(element,caster,target,defender);
    if(affinity == 2)
        amount = combat_arithmetic::boosted(amount, catalog->spellWeakBonusPercent);
    else if(affinity)
        amount = combat_arithmetic::reduced(amount, catalog->spellResistPenaltyPercent);
    return caster.ally?amount:equipmentDamage(*defender,target.hp,amount,true,element,half);
}

SpellAmounts CombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const CharacterCombatData* character,const std::vector<CombatUnit>& targets,
    const std::vector<CharacterCombatData>& targetCharacters,bool fromItem,unsigned powerPercent,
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
    const bool all=skillTargetPolicy(skill).shape==TargetShape::Group;
    if(!all&&targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    static constexpr std::array<unsigned, 4> allySplitRates{ 100, 70, 55, 45 };
    static constexpr std::array<unsigned, 4> enemySplitRates{ 100, 65, 48, 38 };
    uint64_t total, perTarget;
    if(heal) {
        // Battle healing includes signed equipment intelligence. Trait recovery is applied later.
        const auto recovery = tacticHealingAmounts(intelligence, equipmentIntelligence, definition.healingPower,
                                                   powerPercent, targets.size());
        total = recovery.total;
        perTarget = recovery.perTarget;
    } else {
        uint64_t base = 0;
        if(itemPower && fromItem) {
            base = *itemPower;
        } else {
            const uint64_t totalInt =
                caster.ally ? combat_arithmetic::adjusted(intelligence, equipmentIntelligence) : intelligence;
            const unsigned scalePct = caster.ally ? definition.statScalePercent : 100u;
            base = checkedAdd(combat_arithmetic::percent(totalInt, scalePct), definition.offensivePower);
        }
        total = combat_arithmetic::percent(base, powerPercent);
        const unsigned splitRate = all ? (caster.ally ? allySplitRates : enemySplitRates).at(targets.size() - 1) : 100u;
        perTarget = combat_arithmetic::percent(total, splitRate);
    }
    if(!heal && !caster.ally && targetCharacters.size() != targets.size())
        throw std::runtime_error("Missing spell target characters");
    const bool applyMagicDefense = !heal && (fromItem || !definition.special);
    SpellAmounts result;
    result.unsplit = total;
    size_t allyIndex = 0;
    for(unsigned i = 0; i < targets.size(); ++i) {
        const auto& target = targets[i];
        auto value = perTarget;
        if(heal) {
            if(!all && caster.ally && target.outOfFight()) value = 0;
        } else {
            const CharacterCombatData* defender = nullptr;
            if(target.ally) {
                if(allyIndex >= targetCharacters.size()) throw std::runtime_error("Missing spell target characters");
                defender = &targetCharacters[allyIndex++];
            }
            if(applyMagicDefense) {
                uint64_t magicDefense = target.ally ? totalMagicDefense(*defender) : enemy(target.enemyId).magicDefense;
                if(caster.ally && !fromItem && definition.mdefPiercePercent)
                    magicDefense = combat_arithmetic::reduced(magicDefense, definition.mdefPiercePercent);
                if(target.defenseWeaken) magicDefense = combat_arithmetic::reduced(magicDefense, 20);
                if(target.guarding) magicDefense = combat_arithmetic::boosted(magicDefense, 20);
                value = combat_arithmetic::hyperbolicDamage(perTarget, total, magicDefense);
            }
            value = elementalDamage(definition.element, caster, target, caster.ally ? nullptr : defender, value);
        }
        result.perTarget.push_back(value);
    }
    return result;
}
}
