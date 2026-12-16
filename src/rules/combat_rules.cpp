#include "tt/rules/combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace tt {
CombatRules::CombatRules(std::shared_ptr<const CombatCatalog> definitions):catalog(std::move(definitions)){
    if(!catalog)throw std::invalid_argument("Missing combat catalog");
}
std::optional<uint64_t> CombatRules::meanLivingLevel(const CombatSetup& state, bool allies) const {
    std::array<uint64_t, 4> levels{};
    unsigned count = 0;
    const unsigned start = allies ? 0 : 4;
    const unsigned seats = allies ? state.clock.allyCount : state.clock.enemyCount;
    if(seats > levels.size()) throw std::runtime_error("Invalid level average seat count");
    for(unsigned slot = start; slot < start + seats; ++slot) {
        const auto& unit = state.units[slot];
        if(unit.active && !unit.unavailable())
            levels[count++] = allies ? state.party[slot].level : enemy(unit.enemyId).level;
    }
    if(!count) return std::nullopt;
    // Separate quotients and remainders so the full sum never has to fit in uint64_t.
    uint64_t quotient = 0;
    unsigned remainder = 0;
    for(unsigned i = 0; i < count; ++i) {
        quotient += levels[i] / count;
        remainder += unsigned(levels[i] % count);
    }
    return quotient + remainder / count;
}
std::vector<unsigned> CombatRules::specialSkills(const CharacterCombatData& character) const {
    if(!character.level)throw std::runtime_error("Invalid special-move character level");
    std::vector<unsigned> result;
    // Reaching the end keeps every special already unlocked, for any later level.
    for(const auto& tier:characterDefinition(character.id).specialProgression){
        result.push_back(tier.skill);
        if(character.level<=tier.levelLimit)return result;
    }
    return result;
}
EquipmentStats CombatRules::equipmentStats(const CharacterCombatData& character) const {
    EquipmentStats result;
    for(unsigned slot=0;slot<character.equipment.size();++slot){
        const unsigned item=character.equipment[slot];
        if(!item)continue;
        const auto& gear=equipment(item);
        result.maxHp = checkedAdd(result.maxHp, gear.maxHp);
        result.attack+=gear.attack;
        result.defense+=gear.defense;
        result.magicDefense += gear.magicDefense;
        result.intelligence+=gear.intelligence;
        result.speed+=gear.speed;
        result.atbRatePercent += gear.atbRatePercent;
    }
    if(character.equipment[0]) {
        const auto& weapon = equipment(character.equipment[0]);
        result.hitRate = weapon.hitRate;
        result.criticalRate = weapon.criticalRate;
    }
    return result;
}
uint64_t CombatRules::totalDefense(const CharacterCombatData& character) const {
    return combat_arithmetic::adjusted(character.defense,equipmentStats(character).defense);
}
uint64_t CombatRules::totalMagicDefense(const CharacterCombatData& character) const {
    return combat_arithmetic::adjusted(character.magicDefense, equipmentStats(character).magicDefense);
}
namespace {
using namespace combat_arithmetic;
bool levelAccuracy(const CombatProbabilityTables& probabilities,const std::vector<unsigned>& rates,uint64_t level,CombatRandom::Attack& samples){
    const auto& thresholds=probabilities.levels;
    return samples.chancePercent(rates.at(levelBandIndex(thresholds, level)));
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
void CombatRules::partyPower(const CharacterCombatData& character,CombatUnit& unit,CombatRandom::Attack samples,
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
}
void CombatRules::enemyPower(CombatUnit& unit,uint64_t targetLevel,CombatRandom::Attack samples,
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
void CombatRules::damage(CombatUnit& unit,const CharacterCombatData* character,CombatRandom::Attack samples,
                                 AttackScratch& result,uint8_t typeSeed,const DamageModifiers& modifiers) const {
    if(!result.hit)return;
    uint64_t defense=0;
    unsigned element=typeSeed;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing defender character");
        defense=totalDefense(*character);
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
    else
        inflicted = samples.glancingDamage();
    if(unit.ally)inflicted=equipmentDamage(*character,unit.hp,inflicted,false);
    result.baseDamage=inflicted;
    inflicted=scaled(inflicted,result.critical?modifiers.criticalDamagePercent:0);
    result.damage=inflicted;
}
uint32_t CombatRules::atbRate(const CharacterCombatData* character, const CombatUnit& unit) const {
    uint64_t speed=0;
    unsigned bonusPercent = 0;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing ATB character");
        const auto equipped=equipmentStats(*character);
        speed=adjusted(character->speed,equipped.speed);
        bonusPercent = equipped.atbRatePercent;
    }else speed=enemy(unit.enemyId).speed;
    const auto& curve = catalog->atb;
    const double exponent = std::pow(std::max(1.0, static_cast<double>(speed)), curve.speedExponent);
    const double perSecond = std::min(curve.baseRate * exponent, curve.maxRate);
    const double perTick = perSecond / CombatClock::ticksPerSecond * static_cast<double>(CombatClock::fullGauge) *
                           (100.0 + bonusPercent) / 100.0;
    if(!std::isfinite(perTick) || perTick >= static_cast<double>(UINT32_MAX))
        throw std::runtime_error("ATB rate outside the gauge resolution");
    return std::max<uint32_t>(1, uint32_t(std::floor(perTick + 0.5)));
}
}
