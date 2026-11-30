#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCombatRules::OriginalCombatRules(std::shared_ptr<const OriginalCombatCatalog> definitions):catalog(std::move(definitions)){
    if(!catalog)throw std::invalid_argument("Missing combat catalog");
}
std::vector<unsigned> OriginalCombatRules::specialSkills(const CharacterCombatData& character) const {
    if(!character.level)throw std::runtime_error("Invalid special-move character level");
    std::vector<unsigned> result;
    for(const auto& tier:characterDefinition(character.id).specialProgression){
        result.push_back(tier.skill);
        if(character.level<=tier.levelLimit)return result;
    }
    return result;
}
EquipmentStats OriginalCombatRules::equipmentStats(const CharacterCombatData& character) const {
    EquipmentStats result;
    for(unsigned slot=0;slot<character.equipment.size();++slot){
        const unsigned item=character.equipment[slot];
        if(!item)continue;
        const auto& gear=equipment(item);
        result.attack+=gear.attack;
        result.defense+=gear.defense;
        result.intelligence+=gear.intelligence;
        result.speed+=gear.speed;
        result.periodReduction+=gear.periodReduction;
    }
    return result;
}
uint64_t OriginalCombatRules::totalDefense(const CharacterCombatData& character) const {
    return combat_arithmetic::adjusted(character.defense,equipmentStats(character).defense);
}
namespace {
using namespace combat_arithmetic;
bool levelAccuracy(const CombatProbabilityTables& probabilities,const std::vector<unsigned>& rates,uint64_t level,CombatRandom::Attack& samples){
    const auto& thresholds=probabilities.levels;
    const auto band=std::lower_bound(thresholds.begin(),thresholds.end(),std::min<uint64_t>(level,thresholds.back()));
    return samples.chancePercent(rates.at(size_t(band-thresholds.begin())));
}
uint64_t modifiedAttack(uint64_t attack,CombatUnit& unit){
    if(unit.attackBoost){--unit.attackBoost;attack=boosted(attack,30);}
    if(unit.attackWeaken){--unit.attackWeaken;attack=reduced(attack,40);}
    return attack;
}
uint64_t finalAttackPower(uint64_t attack,bool critical,const CombatUnit& unit,unsigned variation){
    const auto criticalAttack=critical?boosted(attack,75):attack;
    const auto ailmentAdjusted=unit.ailment.has(CombatStatus::Poison)?reduced(criticalAttack,30):criticalAttack;
    return adjusted(ailmentAdjusted,variation);
}
}
void OriginalCombatRules::partyPower(const CharacterCombatData& character,CombatUnit& unit,CombatRandom::Attack samples,
                                     AttackScratch& result,unsigned criticalChancePoints) const {
    const auto& probabilities=catalog->accuracy;
    const auto& weapon=equipment(character.equipment[0]);
    result.hit=false;
    result.critical=false;
    if(!samples.chancePercent(weapon.hitRate))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.partyLevelHitRates,character.level,samples))return;
    result.hit=true;
    const auto equipped=adjusted(character.strength,equipmentStats(character).attack);
    result.rawAttack=equipped;
    const auto stance=unit.rear?reduced(equipped,10):equipped;
    const auto attack=modifiedAttack(stance,unit);
    result.critical=samples.critical(weapon.criticalRate,criticalChancePoints);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
    result.type=weapon.element;
}
void OriginalCombatRules::enemyPower(CombatUnit& unit,uint64_t targetLevel,CombatRandom::Attack samples,
                                     AttackScratch& result,unsigned criticalChancePoints) const {
    const auto& definition=enemy(unit.enemyId);
    const auto& probabilities=catalog->accuracy;
    result.hit=false;
    result.critical=false;
    if(!samples.chancePercent(definition.hitRate))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.enemyLevelHitRates,targetLevel,samples))return;
    result.hit=true;
    result.rawAttack=definition.attack;
    const auto attack=modifiedAttack(definition.attack,unit);
    result.critical=samples.critical(definition.criticalRate,criticalChancePoints);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
    result.type=unit.type;
}
void OriginalCombatRules::damage(CombatUnit& unit,const CharacterCombatData* character,CombatRandom::Attack samples,
                                 AttackScratch& result,uint8_t typeSeed,const DamageModifiers& modifiers) const {
    if(!result.hit)return;
    uint64_t defense=0;
    unsigned element=typeSeed;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing defender character");
        defense=totalDefense(*character);
        if(character->equipment[3])element=equipment(character->equipment[3]).element;
        if(unit.rear)defense=boosted(defense,10);
    }else{
        defense=enemy(unit.enemyId).defense;
        element=unit.type;
    }
    defense=checkedAdd(defense,percent(defense,modifiers.physicalDefensePercent));
    // Pierce applies to base defense, including trait bonuses to the stat.
    const auto pierce=std::min(100u,unsigned(modifiers.defensePiercePercent)+
                              (result.critical?modifiers.criticalPiercePercent:0u));
    const auto ignored=percent(defense,pierce);
    const auto capped=std::min(percent(defense,modifiers.cappedPiercePercent),
                               percent(result.rawAttack,modifiers.pierceAttackCapPercent));
    defense-=ignored+std::min(capped,defense-ignored);
    if(element&&result.type){
        if(element>5||result.type>5)throw std::runtime_error("Elemental type out of range");
        const unsigned affinity=catalog->elementalDefense.at(result.type-1).at(element-1);
        if(affinity==1)defense=boosted(defense,20);
        else if(affinity)defense=reduced(defense,20);
    }
    if(unit.defenseBoost){--unit.defenseBoost;defense=boosted(defense,20);}
    if(unit.defenseWeaken){--unit.defenseWeaken;defense=reduced(defense,30);}
    if(unit.guarding)defense=boosted(defense,20);
    if(unit.ailment.has(CombatStatus::Poison))defense=reduced(defense,30);

    constexpr uint64_t directDamageThreshold=10;
    const auto margin=result.power>defense?result.power-defense:0;
    uint64_t inflicted=0;
    if(margin>directDamageThreshold)inflicted=margin;
    else{
        const auto defenseGap=defense>result.power?defense-result.power:0;
        inflicted=samples.glancingDamage(uint8_t(defenseGap%256));
    }
    if(unit.ally)inflicted=equipmentDamage(*character,unit.hp,inflicted,false);
    result.baseDamage=inflicted;
    inflicted=scaled(inflicted,result.critical?modifiers.criticalDamagePercent:0);
    result.damage=inflicted;
}
unsigned OriginalCombatRules::atbPeriod(const CharacterCombatData* character,const CombatUnit& unit) const {
    uint64_t speed=0;
    unsigned reduction=0;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing ATB character");
        const auto equipped=equipmentStats(*character);
        speed=adjusted(character->speed,equipped.speed);
        reduction=equipped.periodReduction;
    }else speed=enemy(unit.enemyId).speed;
    const auto speedBand=std::min<uint64_t>(speed,catalog->accuracy.speeds.back());
    const unsigned period=unsigned(referenceAtbPeriod(catalog->accuracy,unsigned(speedBand)));
    return period>reduction?period-reduction:1;
}
}
