#pragma once
#include <cstdint>
#include <vector>
#include <optional>
namespace tt {
struct CombatProbabilityTables {
    std::vector<std::vector<unsigned>> hit,critical,partyLevel,enemyLevel;
    std::vector<unsigned> levels,speeds,periods;
};
int referenceAtbPeriod(const CombatProbabilityTables& tables,unsigned speed);
class OpeningSamples {
public:
    unsigned index(unsigned bound);
private:
    friend class CombatRandom;
    explicit OpeningSamples(uint32_t seed):state(seed){}
    uint32_t state;
};
class StatusSamples {
public:
    unsigned index(unsigned bound);
private:
    friend class CombatRandom;
    explicit StatusSamples(uint32_t seed):state(seed){}
    uint32_t state;
};
enum class CombatProbability {Hit,Critical};
class CombatRandom {
public:
    class Attack {
    public:
        bool probability(const CombatProbabilityTables& tables,unsigned group,CombatProbability chance);
        bool critical(const CombatProbabilityTables& tables,unsigned group,unsigned bonusPoints);
        bool blindStrikeCanHit();
        unsigned accuracyIndex();
        unsigned variation() const;
        unsigned glancingDamage(unsigned defenseGap);
        unsigned targetIndex(unsigned count,bool confused) const;
    private:
        friend class CombatRandom;
        explicit Attack(CombatRandom& random,bool retry=false):source(random),cadence(random.cadence()){
            if(retry)retrySamples=random.statuses();
        }
        CombatRandom& source;
        uint8_t cadence;
        std::optional<StatusSamples> retrySamples;
    };
    CombatRandom()=default;
    explicit CombatRandom(uint16_t state);
    // A replay can capture the sampling phase independently of the saved clock.
    static CombatRandom fromRecordedState(uint16_t state,uint8_t samplePhase);
    uint16_t snapshot() const;
    void clockStep();
    Attack attack(){return Attack(*this);}
    Attack attackRetry(){return Attack(*this,true);}
    unsigned formationChoice(unsigned count) const;
    OpeningSamples opening() const;
    StatusSamples statuses() const;
    unsigned enemyDecision(unsigned count) const;
    unsigned spellTarget(unsigned count) const;
    unsigned effectChanceIndex() const;
    unsigned traitChanceIndex(unsigned salt=0) const;
    unsigned poisonDamage() const;
    unsigned enemyRecoveryIndex(unsigned count) const;
    uint8_t presentationPhase() const {return sequence;}
private:
    uint8_t timeline=0,sequence=0;
    std::optional<uint8_t> recordedPhase;
    uint8_t cadence() const {return recordedPhase.value_or(sequence);}
    uint32_t independentSeed() const;
};
}
