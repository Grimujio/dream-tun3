#include "tt/core/content.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/rules/enemy_growth.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition, const std::string& message) {
    if(!condition) throw std::runtime_error(message);
}

void testBaselineAnchors() {
    using namespace tt::rules;
    const EnemyArchetypeWeights neutral{};
    struct Anchor {
        uint64_t level;
        uint64_t hp, attack, defense, intelligence;
    };
    constexpr Anchor anchors[] = {
        { 1, 45, 12, 5, 12 },
        { 15, 711, 77, 30, 52 },
        { 72, 17417, 791, 414, 518 },
        { 118, 50291, 1611, 925, 1103 },
        { 270, 194005, 4278, 2637, 3066 },
    };
    for(const auto& a : anchors) {
        const auto s = evaluateEnemyStats(a.level, EnemyRole::Boss, MagicDefenseTier::B, neutral, 5);
        check(s.maxHp == a.hp && s.attack == a.attack && s.defense == a.defense && s.intelligence == a.intelligence,
              "Baseline Boss curve anchor mismatch at Lv." + std::to_string(a.level));
    }
}

void testMagicDefenseTiers() {
    using namespace tt::rules;
    const EnemyArchetypeWeights neutral{};
    check(evaluateEnemyStats(60, EnemyRole::Boss, MagicDefenseTier::B, neutral, 1).magicDefense == 80,
          "Lv.60 B-tier PT1 magicDefense expected 80");
    check(evaluateEnemyStats(72, EnemyRole::Boss, MagicDefenseTier::B, neutral, 1).magicDefense == 112,
          "Lv.72 B-tier PT1 magicDefense expected 112");
    check(evaluateEnemyStats(99, EnemyRole::Boss, MagicDefenseTier::S, neutral, 1).magicDefense == 423,
          "Lv.99 S-tier PT1 magicDefense expected 423");
    check(evaluateEnemyStats(118, EnemyRole::Boss, MagicDefenseTier::B, neutral, 2).magicDefense == 504,
          "Lv.118 B-tier PT2 magicDefense expected 504");
    check(evaluateEnemyStats(270, EnemyRole::Boss, MagicDefenseTier::B, neutral, 5).magicDefense == 1445,
          "Lv.270 B-tier PT5 magicDefense expected 1445");
    check(evaluateEnemyStats(270, EnemyRole::Boss, MagicDefenseTier::S, neutral, 5).magicDefense == 3179,
          "Lv.270 S-tier PT5 magicDefense expected 3179");
}

void testMobFloorAndInversionGuard() {
    using namespace tt::rules;
    const EnemyArchetypeWeights neutral{};
    const auto lv1Mob = evaluateEnemyStats(1, EnemyRole::Mob, MagicDefenseTier::C, neutral, 1);
    check(lv1Mob.maxHp == 15, "Lv.1 Mob HP must hit the 15-HP floor");

    const auto lv260Elite = evaluateEnemyStats(260, EnemyRole::Elite, MagicDefenseTier::B, neutral, 5);
    const auto lv270Boss = evaluateEnemyStats(270, EnemyRole::Boss, MagicDefenseTier::B, neutral, 5);
    check(lv260Elite.attack == 3284 && lv260Elite.attack <= 3400 &&
              lv260Elite.attack < tt::combat_arithmetic::percent(lv270Boss.attack, 80),
          "Lv.260 Elite attack must be 3284 and strictly below 80% of Lv.270 Boss attack");
}

void testStorySpecialWhitelist() {
    using namespace tt::rules;
    const EnemyArchetypeWeights custom{ 750, 1350, 800, 1200 };
    for(const uint64_t lv : { 1ULL, 50ULL, 120ULL, 270ULL, 500ULL }) {
        for(const unsigned pt : { 1u, 2u, 5u }) {
            const auto s = evaluateEnemyStats(lv, EnemyRole::StorySpecial, MagicDefenseTier::S, custom, pt);
            check(s.maxHp == 2000000000ULL && s.attack == 200000ULL && s.defense == 200000ULL &&
                      s.magicDefense == 200000ULL && s.intelligence == 200000ULL,
                  "StorySpecial must return fixed stats regardless of level/playthrough");
        }
    }
}

void testMonotonicityAndNoOverflow() {
    using namespace tt::rules;
    const EnemyArchetypeWeights neutral{};
    for(const auto role : { EnemyRole::Mob, EnemyRole::Elite, EnemyRole::Boss }) {
        for(const unsigned pt : { 1u, 5u }) {
            EnemyDerivedStats prev = evaluateEnemyStats(1, role, MagicDefenseTier::A, neutral, pt);
            for(uint64_t lv = 2; lv <= 500; ++lv) {
                const EnemyDerivedStats cur = evaluateEnemyStats(lv, role, MagicDefenseTier::A, neutral, pt);
                check(cur.maxHp >= prev.maxHp && cur.attack >= prev.attack && cur.defense >= prev.defense &&
                          cur.magicDefense >= prev.magicDefense && cur.intelligence >= prev.intelligence,
                      "Enemy curve stats must be non-decreasing across levels 1..500");
                prev = cur;
            }
        }
    }
}

void testHyperbolicDamageRedline() {
    using namespace tt::rules;
    using namespace tt::combat_arithmetic;
    const EnemyArchetypeWeights neutral{};
    const auto zhangLiao = evaluateEnemyStats(270, EnemyRole::Boss, MagicDefenseTier::B, neutral, 5);
    check(zhangLiao.attack == 4278 && zhangLiao.defense == 2637, "Lv.270 Zhang Liao benchmark stats mismatch");

    // Lv.270 Zhang Liao (atk 4278) vs Kongming (def 1250)
    const uint64_t zlNormal = hyperbolicDamage(zhangLiao.attack, zhangLiao.attack, 1250);
    const uint64_t zlCrit = percent(zlNormal, 150);
    const uint64_t zlCritAfter10PctEquip = percent(zlCrit, 90);
    check(zlNormal == 2974 && zlCrit == 4461 && zlCritAfter10PctEquip == 4014,
          "Lv.270 Zhang Liao vs Kongming hyperbolic damage redline mismatch");

    // Lv.270 Guan Yu (atk 2743) vs Zhang Liao (def 2637)
    const uint64_t gyNormal = hyperbolicDamage(2743, 2743, zhangLiao.defense);
    const uint64_t gyCrit = percent(gyNormal, 150);
    check(gyNormal == 1123 && gyCrit == 1684, "Lv.270 Guan Yu vs Zhang Liao hyperbolic damage redline mismatch");
}

void testCatalogResolveInterface(const tt::Content& content) {
    using namespace tt::rules;
    const auto catalog = content.combatCatalog(1);
    const auto baseMob = catalog->resolveEnemyStats(1, 70, 2);
    const auto mutatedElite = catalog->resolveEnemyStats(1, 70, 2, EnemyRole::Elite);
    check(mutatedElite.maxHp > baseMob.maxHp && mutatedElite.attack > baseMob.attack &&
              mutatedElite.speed > baseMob.speed,
          "Role override to Elite must scale stats and speed upward");
    const auto scaledLevel = catalog->resolveEnemyStats(1, 150, 2);
    check(scaledLevel.maxHp > baseMob.maxHp && scaledLevel.speed > baseMob.speed,
          "Dynamic effectiveLevel must scale both combat stats and speed");
}
} // namespace

int main(int argc, char** argv) {
    try {
        testBaselineAnchors();
        testMagicDefenseTiers();
        testMobFloorAndInversionGuard();
        testStorySpecialWhitelist();
        testMonotonicityAndNoOverflow();
        testHyperbolicDamageRedline();
        if(argc >= 2) {
            const tt::Content content(argv[1]);
            testCatalogResolveInterface(content);
        }
        std::cout << "enemy_growth_tests passed\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
