#pragma once
#include <cstdint>
#include <vector>

namespace tt {
struct CombatProbabilityTables {
    std::vector<unsigned> partyLevelHitRates, enemyLevelHitRates;
    std::vector<unsigned> levels, speeds, periods;
};
struct PoisonDamageRange {
    unsigned minimum = 3, maximum = 20;
};
inline uint32_t xorshift32(uint32_t value) {
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return value;
}
inline uint32_t nextRandom(uint32_t& state) {
    if(!state) state = 0x9e3779b9u;
    // Two rounds mix small, human-readable seeds before the first sample.
    state = xorshift32(state);
    state = xorshift32(state);
    return state;
}
int referenceAtbPeriod(const CombatProbabilityTables& tables, unsigned speed);
class OpeningSamples {
public:
    unsigned index(unsigned bound);

private:
    friend class CombatRandom;
    explicit OpeningSamples(uint32_t seed) : state(seed) {}
    uint32_t state;
};
class StatusSamples {
public:
    unsigned index(unsigned bound);

private:
    friend class CombatRandom;
    explicit StatusSamples(uint32_t seed) : state(seed) {}
    uint32_t state;
};
class CombatRandom {
public:
    class Attack {
    public:
        bool chancePercent(unsigned percent);
        bool critical(unsigned baseRate, unsigned bonusPoints = 0);
        bool blindStrikeCanHit();
        unsigned variation();
        unsigned glancingDamage(unsigned defenseGap);
        unsigned targetIndex(unsigned count, bool confused);

    private:
        friend class CombatRandom;
        Attack(CombatRandom& random, bool retry = false);
        CombatRandom& source;
        uint32_t state;
        unsigned index(unsigned bound);
    };
    CombatRandom();
    explicit CombatRandom(uint32_t seed);
    uint32_t snapshot() const { return state; }
    void clockStep();
    Attack attack() { return Attack(*this, false); }
    Attack attackRetry() { return Attack(*this, true); }
    unsigned formationChoice(unsigned count);
    OpeningSamples opening();
    StatusSamples statuses();
    unsigned enemyDecision(unsigned count);
    unsigned spellTarget(unsigned count);
    unsigned effectChancePercent();
    unsigned traitChanceIndex(unsigned salt = 0);
    unsigned poisonDamage(const PoisonDamageRange& range);
    unsigned enemyRecoveryIndex(unsigned count);
    uint8_t presentationPhase() const { return sequence; }

private:
    friend class Attack;
    uint32_t state;
    uint8_t timeline = 0, sequence = 0;
    uint32_t next() { return nextRandom(state); }
    unsigned index(unsigned bound);
};
} // namespace tt
