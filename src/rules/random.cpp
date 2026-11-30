#include "tt/rules/random.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
int referenceAtbPeriod(const CombatProbabilityTables& tables,unsigned speed) {
    const auto& limits=tables.speeds;const auto& periods=tables.periods;
    for(size_t i=0;i<limits.size();++i)if(speed<=limits[i])return periods.at(i);
    throw std::runtime_error("Speed outside verified ATB table");
}
namespace {
unsigned sample(uint8_t seed,uint8_t cadence,unsigned low,unsigned bound,unsigned stride=1){
    if(bound<=low||bound>256)throw std::runtime_error("Invalid combat sampling interval");
    unsigned value=seed;
    for(unsigned attempt=0;attempt<512;++attempt){
        value=(value+cadence+attempt*stride)%256;
        if(value>=low&&value<bound)return value;
    }
    throw std::runtime_error("Combat sampler did not converge");
}
uint32_t advanceIndependent(uint32_t& state){
    state^=state<<13;state^=state>>17;state^=state<<5;
    return state;
}
}
CombatRandom::CombatRandom(uint16_t state):timeline(uint8_t(state/256)),sequence(uint8_t(state%256)){}
uint16_t CombatRandom::snapshot() const {return uint16_t(unsigned(timeline)*256+sequence);}
void CombatRandom::clockStep(){
    ++timeline;
    sequence=uint8_t(sequence+3);
}
uint32_t CombatRandom::independentSeed() const{
    const uint32_t seed=0x9e3779b9u^(uint32_t(timeline)<<16)^(uint32_t(sequence)<<8)^sequence;
    return seed?seed:0x9e3779b9u;
}
StatusSamples CombatRandom::attackSamples(bool retry){
    const uint32_t serial=++attackSerial;
    uint32_t seed=independentSeed()^(serial*0x9e3779b9u)^(retry?0x27d4eb2du:0x165667b1u);
    if(!seed)seed=0x85ebca6bu;
    return StatusSamples(seed);
}
OpeningSamples CombatRandom::opening() const{return OpeningSamples(independentSeed());}
StatusSamples CombatRandom::statuses() const{return StatusSamples(independentSeed());}
unsigned OpeningSamples::index(unsigned bound){
    if(!bound)throw std::runtime_error("Empty opening sample range");
    return advanceIndependent(state)%bound;
}
unsigned StatusSamples::index(unsigned bound){
    if(!bound)throw std::runtime_error("Empty status sample range");
    const auto threshold=uint32_t(0u-bound)%bound;
    uint32_t value;
    do{value=advanceIndependent(state);}while(value<threshold);
    return value%bound;
}
unsigned CombatRandom::formationChoice(unsigned count) const{
    if(!count||count>256)throw std::runtime_error("Invalid formation sample range");
    const auto phase=sequence;
    unsigned sum=0,value=(phase&2)?timeline:sequence;
    for(unsigned attempt=0;attempt<512;++attempt){
        sum=(sum+phase+value)%256;
        value=(value+1)%256;
        if(sum<count)return sum;
    }
    throw std::runtime_error("Formation sampler did not converge");
}
unsigned CombatRandom::enemyDecision(unsigned count) const{return sample(sequence,sequence,0,count);}
unsigned CombatRandom::spellTarget(unsigned count) const{return sample(timeline,sequence,0,count);}
unsigned CombatRandom::effectChancePercent() const{
    const auto seed=independentSeed()^0x9e3779b9u;
    return StatusSamples(seed?seed:1).index(100);
}
unsigned CombatRandom::traitChanceIndex(unsigned salt) const{
    const auto seed=independentSeed()^(uint32_t(salt)*0x85ebca6bu);
    return StatusSamples(seed?seed:1).index(100);
}
unsigned CombatRandom::poisonDamage() const{return sample(timeline,sequence,3,21);}
unsigned CombatRandom::enemyRecoveryIndex(unsigned count) const{return sample(sequence,sequence,0,count);}
CombatRandom::Attack::Attack(CombatRandom& random,bool retry)
    :source(random),cadence(random.sequence),rolls(random.attackSamples(retry)){}
bool CombatRandom::Attack::blindStrikeCanHit(){
    return rolls.index(2)!=0;
}
unsigned CombatRandom::Attack::variation(){
    return rolls.index(8);
}
bool CombatRandom::Attack::chancePercent(unsigned percent){
    if(!percent)return false;
    if(percent>=100)return true;
    return rolls.index(100)<percent;
}
bool CombatRandom::Attack::critical(unsigned baseRate,unsigned bonusPoints){
    return chancePercent(std::min(baseRate+bonusPoints,100u));
}
unsigned CombatRandom::Attack::targetIndex(unsigned count,bool confused) const{
    return sample(confused?source.sequence:source.timeline,cadence,0,count);
}
unsigned CombatRandom::Attack::glancingDamage(unsigned){
    return 1+rolls.index(5);
}
}
