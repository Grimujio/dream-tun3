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
CombatRandom CombatRandom::fromRecordedState(uint16_t state,uint8_t samplePhase){
    CombatRandom result(state);
    result.recordedPhase=samplePhase;
    return result;
}
uint16_t CombatRandom::snapshot() const {return uint16_t(unsigned(timeline)*256+sequence);}
void CombatRandom::clockStep(){
    ++timeline;
    sequence=uint8_t(sequence+3);
    recordedPhase.reset();
}
uint32_t CombatRandom::independentSeed() const{
    return 0x9e3779b9u^(uint32_t(timeline)<<16)^(uint32_t(sequence)<<8)^cadence();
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
    const auto phase=cadence();
    unsigned sum=0,value=(phase&2)?timeline:sequence;
    for(unsigned attempt=0;attempt<512;++attempt){
        sum=(sum+phase+value)%256;
        value=(value+1)%256;
        if(sum<count)return sum;
    }
    throw std::runtime_error("Formation sampler did not converge");
}
unsigned CombatRandom::enemyDecision(unsigned count) const{return sample(sequence,cadence(),0,count);}
unsigned CombatRandom::spellTarget(unsigned count) const{return sample(timeline,cadence(),0,count);}
unsigned CombatRandom::effectChanceIndex() const{return sample(timeline,cadence(),0,20);}
unsigned CombatRandom::traitChanceIndex(unsigned salt) const{
    const auto seed=independentSeed()^(uint32_t(salt)*0x85ebca6bu);
    return StatusSamples(seed?seed:1).index(100);
}
unsigned CombatRandom::poisonDamage() const{return sample(timeline,cadence(),3,21);}
unsigned CombatRandom::enemyRecoveryIndex(unsigned count) const{return sample(sequence,cadence(),0,count);}
bool CombatRandom::Attack::blindStrikeCanHit(){
    return retrySamples?retrySamples->index(2)!=0:(cadence%2)!=0;
}
unsigned CombatRandom::Attack::variation() const{return source.sequence%8;}
unsigned CombatRandom::Attack::accuracyIndex(){
    const unsigned index=retrySamples?retrySamples->index(20):sample(source.sequence,cadence,0,20,3);
    source.sequence=uint8_t(source.sequence+index);
    return index;
}
bool CombatRandom::Attack::probability(const CombatProbabilityTables& tables,unsigned group,CombatProbability chance){
    group%=256;
    if(!group)return false;
    if(group>20)throw std::runtime_error("Probability group out of range");
    const auto& table=chance==CombatProbability::Critical?tables.critical:tables.hit;
    return table.at(group-1).at(accuracyIndex())!=0;
}
bool CombatRandom::Attack::critical(const CombatProbabilityTables& tables,unsigned group,unsigned bonusPoints){
    if(!bonusPoints)return probability(tables,group,CombatProbability::Critical);
    group%=256;
    if(group>tables.critical.size())throw std::runtime_error("Critical probability group out of range");
    unsigned chance=bonusPoints;
    if(group){
        const auto& row=tables.critical.at(group-1);
        const auto hits=std::count_if(row.begin(),row.end(),[](unsigned value){return value!=0;});
        chance+=unsigned(hits)*100/unsigned(row.size());
    }
    return source.traitChanceIndex()<std::min(chance,100u);
}
unsigned CombatRandom::Attack::targetIndex(unsigned count,bool confused) const{
    return sample(confused?source.sequence:source.timeline,cadence,0,count);
}
unsigned CombatRandom::Attack::glancingDamage(unsigned defenseGap){
    const unsigned damage=sample(uint8_t(defenseGap+source.timeline),cadence,1,6);
    source.timeline=uint8_t(source.timeline+damage);
    return damage;
}
}
