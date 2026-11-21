#include "tt/original_combat.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCombatRules::OriginalCombatRules(const Content& content):OriginalCombatRules(content.combatCatalog()){}
OriginalCombatRules::OriginalCombatRules(std::shared_ptr<const OriginalCombatCatalog> definitions):catalog(std::move(definitions)){
    if(!catalog)throw std::invalid_argument("Missing combat catalog");
}
std::vector<unsigned> OriginalCombatRules::specialSkills(const CharacterCombatData& character) const {
    if(character.level<1||character.level>99)throw std::runtime_error("Invalid special-move character level");
    std::vector<unsigned> result;
    for(const auto& tier:characterDefinition(character.id).specialProgression){
        result.push_back(tier.skill);
        if(character.level<=tier.levelLimit)return result;
    }
    throw std::runtime_error("Special-move level has no boundary");
}
EquipmentStats OriginalCombatRules::equipmentStats(const CharacterCombatData& character) const {
    EquipmentStats result;
    if(character.equipment[0])result.attack=equipment(character.equipment[0]).attack;
    for(unsigned slot=0;slot<character.equipment.size();++slot){
        const unsigned item=character.equipment[slot];
        if(!item)continue;
        const auto& gear=equipment(item);
        if(slot<4){
            if(slot)result.defense+=gear.defense;
            result.intelligence+=gear.intelligence;
            result.speed+=gear.speed;
        }else{
            result.attack+=gear.bonusAttack;
            result.defense+=gear.bonusDefense;
            result.intelligence+=gear.bonusIntelligence;
            result.speed+=gear.bonusSpeed;
            result.periodReduction+=gear.periodReduction;
        }
    }
    return result;
}
namespace {
using namespace combat_arithmetic;
bool levelAccuracy(const CombatProbabilityTables& probabilities,const std::vector<std::vector<unsigned>>& table,unsigned level,CombatRandom::Attack samples){
    const auto& thresholds=probabilities.levels;
    const auto band=std::find_if(thresholds.begin(),thresholds.end(),
                                [level](unsigned limit){return limit>=level;});
    if(band==thresholds.end())throw std::runtime_error("Combat level outside hit table");
    const unsigned roll=samples.accuracyIndex();
    return table.at(size_t(band-thresholds.begin())).at(roll)!=0;
}
unsigned modifiedAttack(unsigned attack,CombatUnit& unit){
    if(unit.attackBoost){--unit.attackBoost;attack=boosted(attack,30);}
    if(unit.attackWeaken){--unit.attackWeaken;attack=reduced(attack,40);}
    return attack;
}
uint16_t finalAttackPower(unsigned attack,bool critical,const CombatUnit& unit,unsigned variation){
    const unsigned criticalAttack=critical?boosted(attack,75):attack;
    const unsigned ailmentAdjusted=unit.ailment.has(CombatStatus::Poison)?reduced(criticalAttack,30):criticalAttack;
    return uint16_t(cyclicValue(int64_t(ailmentAdjusted)+variation));
}
}
void OriginalCombatRules::partyPower(const CharacterCombatData& character,CombatUnit& unit,CombatRandom::Attack samples,
                                     AttackScratch& result) const {
    const auto& probabilities=catalog->accuracy;
    const auto& weapon=equipment(character.equipment[0]);
    result.hit=false;
    result.critical=false;
    if(!samples.probability(probabilities,weapon.hitGroup,CombatProbability::Hit))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.partyLevel,character.level,samples))return;
    result.hit=true;
    const unsigned equipped=cyclicValue(int64_t(character.strength)+equipmentStats(character).attack);
    const unsigned stance=unit.rear?reduced(equipped,10):equipped;
    const unsigned attack=modifiedAttack(stance,unit);
    result.critical=samples.probability(probabilities,weapon.criticalGroup,CombatProbability::Critical);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
    result.type=weapon.weaponElement;
}
void OriginalCombatRules::enemyPower(CombatUnit& unit,unsigned targetLevel,CombatRandom::Attack samples,
                                     AttackScratch& result) const {
    const auto& definition=enemy(unit.enemyId);
    const auto& probabilities=catalog->accuracy;
    result.hit=false;
    result.critical=false;
    if(!samples.probability(probabilities,definition.hitGroup,CombatProbability::Hit))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.enemyLevel,targetLevel,samples))return;
    result.hit=true;
    const unsigned attack=modifiedAttack(definition.attack,unit);
    result.critical=samples.probability(probabilities,definition.criticalGroup,CombatProbability::Critical);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
    result.type=unit.type;
}
void OriginalCombatRules::damage(CombatUnit& unit,const CharacterCombatData* character,CombatRandom::Attack samples,
                                 AttackScratch& result,uint8_t typeSeed) const {
    if(!result.hit)return;
    unsigned defense=0;
    unsigned element=typeSeed;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing defender character");
        defense=cyclicValue(int64_t(character->defense)+equipmentStats(*character).defense);
        if(character->equipment[3])element=equipment(character->equipment[3]).element;
        if(unit.rear)defense=boosted(defense,10);
    }else{
        defense=enemy(unit.enemyId).defense;
        element=unit.type;
    }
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

    constexpr int directDamageThreshold=10;
    constexpr unsigned damageCap=999;
    const int margin=int(result.power)-int(defense);
    unsigned inflicted=0;
    if(margin>directDamageThreshold)inflicted=std::min(unsigned(margin),damageCap);
    else{
        const auto defenseGap=unsigned(std::max(0,-margin));
        if(defenseGap>catalog->maxDefenseGap)
            throw std::runtime_error("Defense gap outside original low-damage sample");
        inflicted=samples.glancingDamage(defenseGap);
    }
    if(unit.ally)inflicted=equipmentDamage(*character,unit.hp,inflicted,false);
    result.damage=uint16_t(inflicted);
}
unsigned OriginalCombatRules::atbPeriod(const CharacterCombatData* character,const CombatUnit& unit) const {
    unsigned speed=0,reduction=0;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing ATB character");
        const auto equipped=equipmentStats(*character);
        const unsigned encodedSpeed=cyclicValue(int64_t(character->speed)+equipped.speed);
        speed=encodedSpeed<=signedLimit?encodedSpeed:0;
        reduction=equipped.periodReduction;
    }else speed=enemy(unit.enemyId).speed;
    const unsigned period=unsigned(referenceAtbPeriod(catalog->accuracy,speed));
    return period>reduction?period-reduction:1;
}
}
