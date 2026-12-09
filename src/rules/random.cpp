#include "tt/rules/random.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
int referenceAtbPeriod(const CombatProbabilityTables& tables, unsigned speed) {
    const auto& limits = tables.speeds;
    const auto& periods = tables.periods;
    for(size_t i = 0; i < limits.size(); ++i)
        if(speed <= limits[i]) return periods.at(i);
    throw std::runtime_error("Speed outside verified ATB table");
}

unsigned CombatRandom::index(unsigned bound) {
    if(!bound) throw std::runtime_error("Empty random sample range");
    return unsigned((uint64_t(next()) * bound) >> 32);
}

unsigned OpeningSamples::index(unsigned bound) {
    if(!bound) throw std::runtime_error("Empty opening sample range");
    return unsigned((uint64_t(nextRandom(state)) * bound) >> 32);
}

unsigned StatusSamples::index(unsigned bound) {
    if(!bound) throw std::runtime_error("Empty status sample range");
    return unsigned((uint64_t(nextRandom(state)) * bound) >> 32);
}

CombatRandom::CombatRandom() : CombatRandom(0x9e3779b9u) {}
CombatRandom::CombatRandom(uint32_t seed)
    : state(seed ? seed : 0x9e3779b9u), timeline(uint8_t(seed >> 8)), sequence(uint8_t(seed)) {}

void CombatRandom::clockStep() {
    ++timeline;
    sequence = uint8_t(sequence + 3);
    next();
}

unsigned CombatRandom::formationChoice(unsigned count) { return index(count); }

OpeningSamples CombatRandom::opening() { return OpeningSamples(next()); }

StatusSamples CombatRandom::statuses() { return StatusSamples(next()); }

unsigned CombatRandom::enemyDecision(unsigned count) { return index(count); }

unsigned CombatRandom::spellTarget(unsigned count) { return index(count); }

unsigned CombatRandom::effectChancePercent() { return index(100); }

unsigned CombatRandom::traitChanceIndex(unsigned salt) {
    state ^= salt * 0x9e3779b9u;
    return index(100);
}

unsigned CombatRandom::poisonDamage(const PoisonDamageRange& range) {
    if(range.minimum > range.maximum) throw std::runtime_error("Invalid poison damage range");
    return range.minimum + index(range.maximum - range.minimum + 1);
}

unsigned CombatRandom::enemyRecoveryIndex(unsigned count) { return index(count); }

CombatRandom::Attack::Attack(CombatRandom& random, bool retry) : source(random), state(random.next()) {
    if(retry) state ^= 0x27d4eb2du;
}

unsigned CombatRandom::Attack::index(unsigned bound) {
    if(!bound) throw std::runtime_error("Empty attack sample range");
    return unsigned((uint64_t(nextRandom(state)) * bound) >> 32);
}

bool CombatRandom::Attack::blindStrikeCanHit() { return index(2) != 0; }

unsigned CombatRandom::Attack::variation() { return index(8); }

bool CombatRandom::Attack::chancePercent(unsigned percent) {
    const unsigned roll = index(100);
    return percent && roll < percent;
}

bool CombatRandom::Attack::critical(unsigned baseRate, unsigned bonusPoints) {
    return chancePercent(std::min(baseRate + bonusPoints, 100u));
}

unsigned CombatRandom::Attack::targetIndex(unsigned count, bool confused) {
    return confused ? source.index(count) : index(count);
}

unsigned CombatRandom::Attack::glancingDamage(unsigned) { return 1 + index(5); }
} // namespace tt
