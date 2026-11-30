#pragma once
#include <cstdint>
#include <vector>
namespace tt {
struct CombatProbabilityTables {
    std::vector<unsigned> partyLevelHitRates,enemyLevelHitRates;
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
class CombatRandom {
public:
    class Attack {
    public:
        bool chancePercent(unsigned percent);
        bool critical(unsigned baseRate,unsigned bonusPoints=0);
        bool blindStrikeCanHit();
        unsigned variation();
        unsigned glancingDamage(unsigned defenseGap);
        unsigned targetIndex(unsigned count,bool confused) const;
    private:
        friend class CombatRandom;
        Attack(CombatRandom& random,bool retry=false);
        CombatRandom& source;
        uint8_t cadence;
        StatusSamples rolls;
    };
    CombatRandom()=default;
    explicit CombatRandom(uint16_t state);
    uint16_t snapshot() const;
    void clockStep();
    Attack attack(){return Attack(*this,false);}
    Attack attackRetry(){return Attack(*this,true);}
    unsigned formationChoice(unsigned count) const;
    OpeningSamples opening() const;
    StatusSamples statuses() const;
    unsigned enemyDecision(unsigned count) const;
    unsigned spellTarget(unsigned count) const;
    unsigned effectChancePercent() const;
    unsigned traitChanceIndex(unsigned salt=0) const;
    unsigned poisonDamage() const;
    unsigned enemyRecoveryIndex(unsigned count) const;
    uint8_t presentationPhase() const {return sequence;}
private:
    uint8_t timeline=0,sequence=0;
    uint32_t attackSerial=0;
    uint32_t independentSeed() const;
    StatusSamples attackSamples(bool retry);
};
}
