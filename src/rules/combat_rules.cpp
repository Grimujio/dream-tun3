#include "tt/original_combat.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCombatRules::OriginalCombatRules(const Content& c){
    const ResourceBundle resources(c);
    data=resources.json("original_combat.json");resourceIdentity=resources.identity();
    if(data.at("schema")!=2)throw std::runtime_error("Invalid combat resource schema");
    catalog=OriginalCharacterCatalog::fromContent(c);
}
std::vector<unsigned> OriginalCombatRules::specialSkills(const CharacterCombatData& character) const {
    if(character.level<1||character.level>99)throw std::runtime_error("Invalid special-move character level");
    const auto& progression=catalog.at(character.id).specialProgression;
    std::vector<unsigned> result;for(const auto& row:progression){
        result.push_back(row.at("skill"));if(character.level<=row.at("level_upper_bound").get<unsigned>())return result;
    }throw std::runtime_error("Special-move level has no boundary");
}
const Json& OriginalCombatRules::enemy(unsigned id) const {if(id<1||id>138)throw std::runtime_error("Enemy identity out of range");const auto& e=data.at("enemies").at(id-1);if(e.at("id")!=id)throw std::runtime_error("Enemy table order mismatch");return e;}
const Json& OriginalCombatRules::equipment(unsigned id) const {return data.at("equipment").at(std::to_string(id));}
EquipmentStats OriginalCombatRules::equipmentStats(const CharacterCombatData& c) const {
    EquipmentStats result;
    if(c.equipment[0])result.attack+=data.at("weapon_attack_rows").at(std::to_string(c.equipment[0])).at("attack").get<int>();
    for(unsigned slot:{1u,2u,3u})if(c.equipment[slot])
        result.defense+=equipment(c.equipment[slot]).at("defense").get<int>();
    for(unsigned slot=0;slot<4;++slot)if(c.equipment[slot]){
        result.intelligence+=data.at("skill_equipment_rows").at(std::to_string(c.equipment[slot])).at("intelligence").get<int>();
        result.speed+=equipment(c.equipment[slot]).at("speed").get<int>();
    }
    for(unsigned slot:{4u,5u})if(c.equipment[slot]){
        const auto& row=equipment(c.equipment[slot]);
        if(!row.contains("bonus"))continue;
        const auto& bonus=row.at("bonus");
        result.attack+=bonus.value("attack",0);
        result.defense+=bonus.value("defense",0);
        result.intelligence+=bonus.value("intelligence",0);
        result.speed+=bonus.value("speed",0);
        result.periodReduction+=bonus.value("period_reduction",0u);
    }
    return result;
}
unsigned OriginalCombatRules::draw(uint8_t seed,uint8_t raster,unsigned low,unsigned bound,unsigned stride) const {if(bound<=low||bound>256)throw std::runtime_error("Invalid original sampling interval");unsigned value=seed;for(unsigned i=0;i<512;++i){value=(value+raster+i*stride)&255;if(value>=low&&value<bound)return value;}throw std::runtime_error("Original sampler did not converge");}
namespace {
using namespace combat_arithmetic;
bool levelAccuracy(const Json& probabilities,const char* table,unsigned level,ReferenceRandom& random,uint8_t raster){
    const auto& thresholds=probabilities.at("level_thresholds");
    const auto band=std::find_if(thresholds.begin(),thresholds.end(),
                                [level](const auto& limit){return limit.template get<unsigned>()>=level;});
    if(band==thresholds.end())throw std::runtime_error("Combat level outside hit table");
    const unsigned roll=random.sample20(raster);
    return probabilities.at(table).at(size_t(band-thresholds.begin())).at(roll).get<unsigned>()!=0;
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
void OriginalCombatRules::partyPower(const CharacterCombatData& character,CombatUnit& unit,ReferenceRandom& random,
                                     AttackScratch& result,uint8_t raster) const {
    const auto& probabilities=data.at("probabilities");
    const auto& weapon=data.at("weapon_attack_rows").at(std::to_string(character.equipment[0]));
    result.hit=false;
    result.critical=false;
    if(!random.probability(probabilities,weapon.at("hit_group"),false,raster))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!(raster&1))return;
    if(!levelAccuracy(probabilities,"party_level_roll_rows_10x20",character.level,random,raster))return;
    result.hit=true;
    const unsigned equipped=cyclicValue(int64_t(character.strength)+equipmentStats(character).attack);
    const unsigned stance=unit.rear?reduced(equipped,10):equipped;
    const unsigned attack=modifiedAttack(stance,unit);
    result.critical=random.probability(probabilities,weapon.at("critical_group"),true,raster);
    result.power=finalAttackPower(attack,result.critical,unit,random.accumulator%8);
    result.type=weapon.at("type");
}
void OriginalCombatRules::enemyPower(CombatUnit& unit,unsigned targetLevel,ReferenceRandom& random,
                                     AttackScratch& result,uint8_t raster) const {
    const auto& definition=enemy(unit.enemyId);
    const auto& probabilities=data.at("probabilities");
    result.hit=false;
    result.critical=false;
    if(!random.probability(probabilities,definition.at("hit_probability_group"),false,raster))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!(raster&1))return;
    if(!levelAccuracy(probabilities,"enemy_level_roll_rows_10x20",targetLevel,random,raster))return;
    result.hit=true;
    const unsigned attack=modifiedAttack(definition.at("attack"),unit);
    result.critical=random.probability(probabilities,definition.at("critical_probability_group"),true,raster);
    result.power=finalAttackPower(attack,result.critical,unit,random.accumulator%8);
    result.type=unit.type;
}
void OriginalCombatRules::damage(CombatUnit& unit,const CharacterCombatData* character,ReferenceRandom& random,
                                 AttackScratch& result,uint8_t raster,uint8_t typeSeed) const {
    if(!result.hit)return;
    unsigned defense=0;
    unsigned element=typeSeed;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing defender character");
        defense=cyclicValue(int64_t(character->defense)+equipmentStats(*character).defense);
        if(character->equipment[3])element=equipment(character->equipment[3]).at("type").get<unsigned>();
        if(unit.rear)defense=boosted(defense,10);
    }else{
        defense=enemy(unit.enemyId).at("defense");
        element=unit.type;
    }
    if(element&&result.type){
        if(element>5||result.type>5)throw std::runtime_error("Elemental type out of range");
        const unsigned affinity=data.at("elemental_defense").at(result.type-1).at(element-1);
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
        if(defenseGap>data.at("max_low_damage_defense_gap").get<unsigned>())
            throw std::runtime_error("Defense gap outside original low-damage sample");
        inflicted=draw(uint8_t(defenseGap+random.frame),raster,1,6);
        random.frame=uint8_t(random.frame+inflicted);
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
    }else speed=enemy(unit.enemyId).at("speed");
    const unsigned period=unsigned(referenceAtbPeriod(data.at("probabilities"),speed));
    return period>reduction?period-reduction:1;
}
}
