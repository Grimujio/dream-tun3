#include "tt/original_combat.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCombatRules::OriginalCombatRules(const Content& c){
    const ResourceBundle resources(c.root);
    data=resources.json("original_combat.json");resourceIdentity=resources.identity();
    if(data.at("schema")!=1)throw std::runtime_error("Invalid combat resource schema");
    catalog=OriginalCharacterCatalog::fromContent(c,data);
}
std::vector<unsigned> OriginalCombatRules::specialSkills(const OriginalCharacter& character) const {
    if(character.level<1||character.level>99)throw std::runtime_error("Invalid special-move character level");
    const auto& progression=catalog.at(character.id).specialProgression;
    std::vector<unsigned> result;for(const auto& row:progression){
        result.push_back(row.at("skill"));if(character.level<=row.at("level_upper_bound").get<unsigned>())return result;
    }throw std::runtime_error("Special-move level has no boundary");
}
const Json& OriginalCombatRules::enemy(unsigned id) const {if(id<1||id>138)throw std::runtime_error("Enemy identity out of range");const auto& e=data.at("enemies").at(id-1);if(e.at("id")!=id)throw std::runtime_error("Enemy table order mismatch");return e;}
const Json& OriginalCombatRules::equipment(unsigned id) const {return data.at("equipment").at(std::to_string(id));}
unsigned OriginalCombatRules::draw(uint8_t seed,uint8_t raster,unsigned low,unsigned bound,unsigned stride) const {if(bound<=low||bound>256)throw std::runtime_error("Invalid original sampling interval");unsigned value=seed;for(unsigned i=0;i<512;++i){value=(value+raster+i*stride)&255;if(value>=low&&value<bound)return value;}throw std::runtime_error("Original sampler did not converge");}
void OriginalCombatRules::partyPower(const OriginalCharacter& c,CombatUnit& a,ReferenceRandom& random,AttackScratch& result,uint8_t raster) const {
    const auto& probabilities=data.at("probabilities");const auto& row=data.at("weapon_attack_rows").at(std::to_string(c.equipment[0]));bool hit=random.probability(probabilities,row.at("hit_group"),false,raster);result.flags&=0xfe;if(!hit)return;if((a.flags&2)&&!(raster&1))return;
    unsigned index=0;const auto& levels=probabilities.at("level_thresholds");while(index<levels.size()&&c.level>levels.at(index).get<unsigned>())++index;if(index>=10)throw std::runtime_error("Party level outside hit table");unsigned roll=random.sample20(raster);if(!probabilities.at("party_level_roll_rows_10x20").at(index).at(roll).get<unsigned>())return;
    result.flags|=1;uint16_t power=uint16_t(row.at("attack").get<unsigned>()+c.strength);
    auto wears=[&](unsigned id){return c.equipment[4]==id||c.equipment[5]==id;};if(wears(339))power=uint16_t(power+10);if(a.id&128)power=uint16_t(power-power*10/100);
    if(a.attackBoost){--a.attackBoost;power=uint16_t(power+power*30/100);}if(a.attackWeaken){--a.attackWeaken;power=uint16_t(power-power*40/100);}
    bool critical=random.probability(probabilities,row.at("critical_group"),true,raster);result.flags&=0xfd;if(critical){result.flags|=2;power=uint16_t(power+power*75/100);}if(a.flags&4)power=uint16_t(power-power*30/100);power=uint16_t(power+(random.accumulator&7));result.power=power;result.type=row.at("type");
}
void OriginalCombatRules::enemyPower(CombatUnit& a,unsigned targetLevel,ReferenceRandom& random,AttackScratch& result,uint8_t raster) const {
    const auto& e=enemy(a.id);const auto& probabilities=data.at("probabilities");bool hit=random.probability(probabilities,e.at("hit_probability_group"),false,raster);result.flags&=0xfe;if(!hit)return;if((a.flags&2)&&!(raster&1))return;
    unsigned index=0;const auto& levels=probabilities.at("level_thresholds");while(index<levels.size()&&targetLevel>levels.at(index).get<unsigned>())++index;if(index>=10)throw std::runtime_error("Target level outside hit table");unsigned roll=random.sample20(raster);if(!probabilities.at("enemy_level_roll_rows_10x20").at(index).at(roll).get<unsigned>())return;
    result.flags|=1;uint16_t power=e.at("attack");if(a.attackBoost){--a.attackBoost;power=uint16_t(power+power*30/100);}if(a.attackWeaken){--a.attackWeaken;power=uint16_t(power-power*40/100);}bool critical=random.probability(probabilities,e.at("critical_probability_group"),true,raster);result.flags&=0xfd;if(critical){result.flags|=2;power=uint16_t(power+power*75/100);}if(a.flags&4)power=uint16_t(power-power*30/100);power=uint16_t(power+(random.accumulator&7));result.power=power;result.type=a.type;
}
void OriginalCombatRules::damage(CombatUnit& d,const OriginalCharacter* c,ReferenceRandom& random,AttackScratch& result,uint8_t raster,uint8_t typeSeed) const {
    if(!(result.flags&1))return;
    uint16_t defense=0;unsigned type=typeSeed;
    if(!d.ally){defense=enemy(d.id).at("defense");type=d.type;}else{if(!c)throw std::runtime_error("Missing defender character");defense=c->defense;for(unsigned slot:{3u,1u,2u}){unsigned item=c->equipment[slot];if(!item)continue;const auto& row=equipment(item);if(slot==3)type=row.at("type");defense=uint16_t(defense+row.at("defense").get<unsigned>());}auto wears=[&](unsigned id){return c->equipment[4]==id||c->equipment[5]==id;};if(wears(341))defense=uint16_t(defense+10);if(wears(342))defense=uint16_t(defense+20);if(d.id&128)defense=uint16_t(defense+defense*10/100);}
    if(type&&result.type){if(type>5||result.type>5)throw std::runtime_error("Elemental type out of range");unsigned effect=data.at("elemental_defense").at(result.type-1).at(type-1);if(effect==1)defense=uint16_t(defense+defense*20/100);else if(effect)defense=uint16_t(defense-defense*20/100);}
    if(d.defenseBoost){--d.defenseBoost;defense=uint16_t(defense+defense*20/100);}if(d.defenseWeaken){--d.defenseWeaken;defense=uint16_t(defense-defense*30/100);}if(d.flags&32)defense=uint16_t(defense+defense*20/100);if(d.flags&4)defense=uint16_t(defense-defense*30/100);
    if(result.power>=defense&&result.power-defense>10){result.damage=uint16_t(std::min(999,int(result.power-defense)));return;}
    unsigned difference=result.power<defense?defense-result.power:0;if(difference>data.at("max_low_damage_defense_gap").get<unsigned>())throw std::runtime_error("Defense gap outside original low-damage sample");unsigned roll=draw(uint8_t(difference+random.frame),raster,1,6);random.frame=uint8_t(random.frame+roll);result.damage=uint16_t(roll);
}
unsigned OriginalCombatRules::atbPeriod(const OriginalCharacter* c,const CombatUnit& u) const {
    uint16_t speed=0;if(u.ally){if(!c)throw std::runtime_error("Missing ATB character");speed=c->speed;for(size_t i=0;i<4;++i)if(c->equipment[i])speed=uint16_t(speed+equipment(c->equipment[i]).at("speed").get<int>());if(speed&0x8000)speed=0;if(c->equipment[4]==340||c->equipment[5]==340)speed=uint16_t(speed+20);}else speed=enemy(u.id).at("speed");unsigned period=unsigned(referenceAtbPeriod(data.at("probabilities"),speed));if(c&&(c->equipment[4]==348||c->equipment[5]==348))period=(period-1)&255;return period;
}
}
