#pragma once
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace tt::rules {

enum class EnemyRole : uint8_t {
    Mob = 0,         // 普通小兵 / 野兽
    Elite = 1,       // 精锐 / 精英怪 / 携宝怪
    Boss = 2,        // 名将 / 关底 Boss
    StorySpecial = 3 // 剧情必败单位（跳过曲线，直通固定值）
};

enum class MagicDefenseTier : uint8_t {
    C = 0, // 25%（重甲 / 野兽 / 莽夫）
    B = 1, // 50%（均衡名将，如张辽）
    A = 2, // 80%（统帅 / 半法，如曹操、姜维）
    S = 3  // 110%（纯法王，如司马懿、左慈）
};

struct EnemyArchetypeWeights {
    uint16_t hp = 1000; // 千分比，默认 1000 (1.00x)
    uint16_t attack = 1000;
    uint16_t defense = 1000;
    uint16_t intelligence = 1000;
};

struct EnemyStatOverrides {
    std::optional<uint64_t> maxHp;
    std::optional<uint64_t> attack;
    std::optional<uint64_t> defense;
    std::optional<uint64_t> magicDefense;
    std::optional<uint64_t> intelligence;
};

struct EnemyDerivedStats {
    uint64_t maxHp = 1;
    uint64_t attack = 1;
    uint64_t defense = 1;
    uint64_t magicDefense = 1;
    uint64_t intelligence = 1;
};

struct EnemyCombatStats {
    uint64_t level = 1;
    uint64_t maxHp = 1;
    uint64_t attack = 1;
    uint64_t defense = 1;
    uint64_t magicDefense = 1;
    uint64_t intelligence = 1;
    uint64_t speed = 1;
};

struct HillCurveParams {
    uint64_t c;
    uint64_t a10;
    uint64_t b10;
    uint64_t K;
};

// 标准均衡 Boss (B档张辽尺) 基准参数
inline constexpr HillCurveParams kEnemyHpCurve{ 10, 350, 8300, 125 };
inline constexpr HillCurveParams kEnemyAtkCurve{ 8, 40, 125, 65 };
inline constexpr HillCurveParams kEnemyDefCurve{ 4, 14, 90, 75 };
inline constexpr HillCurveParams kEnemyMDefRef{ 10, 12, 102, 75 };
inline constexpr HillCurveParams kEnemyIntCurve{ 10, 25, 95, 75 };

// 定位倍率（千分比）：{ hp, attack, defense, intelligence }
struct RoleMultipliers {
    uint64_t hp, attack, defense, intelligence;
};
inline constexpr RoleMultipliers kRoleMults[3] = {
    { 75, 680, 650, 750 },     // Mob:   HP 0.075x, Atk 0.68x, Def 0.65x, Int 0.75x
    { 150, 800, 780, 850 },    // Elite: HP 0.150x, Atk 0.80x, Def 0.78x, Int 0.85x
    { 1000, 1000, 1000, 1000 } // Boss:  1.000x
};

// 仙防档位倍率（百分比）：C / B / A / S
inline constexpr uint64_t kMDefTierPercent[4] = { 25, 50, 80, 110 };

// 剧情必败单位固定白值
inline constexpr EnemyDerivedStats kStorySpecialStats{ 2000000000ULL, 200000ULL, 200000ULL, 200000ULL, 200000ULL };

inline uint64_t evalHillCurve(uint64_t level, const HillCurveParams& p) {
    using namespace tt::combat_arithmetic;
    const uint64_t L = std::max<uint64_t>(1, level);
    const uint64_t L2 = checkedMultiply(L, L);
    const uint64_t K2 = checkedMultiply(p.K, p.K);
    const uint64_t denom = checkedMultiply(10, checkedAdd(L2, K2));
    const uint64_t linearPart = checkedMultiply(p.a10, L) / 10;
    const uint64_t hillPart = mulDiv(checkedMultiply(p.b10, L), L2, denom);
    return checkedAdd(checkedAdd(p.c, linearPart), hillPart);
}

inline EnemyDerivedStats evaluateEnemyStats(uint64_t level, EnemyRole role, MagicDefenseTier mdefTier,
                                            const EnemyArchetypeWeights& weights, unsigned playthrough,
                                            const EnemyStatOverrides& overrides = {}) {
    using namespace tt::combat_arithmetic;
    if(role == EnemyRole::StorySpecial) { return kStorySpecialStats; }

    const auto& rm = kRoleMults[static_cast<size_t>(role)];
    const auto scaleStat = [](uint64_t base, uint64_t roleMult, uint16_t weight) -> uint64_t {
        return mulDiv(checkedMultiply(base, roleMult), weight, 1000000ULL);
    };

    EnemyDerivedStats out;
    out.maxHp = std::max<uint64_t>(role == EnemyRole::Mob ? 15ULL : 1ULL,
                                   scaleStat(evalHillCurve(level, kEnemyHpCurve), rm.hp, weights.hp));
    out.attack = std::max<uint64_t>(1ULL, scaleStat(evalHillCurve(level, kEnemyAtkCurve), rm.attack, weights.attack));
    out.defense =
        std::max<uint64_t>(1ULL, scaleStat(evalHillCurve(level, kEnemyDefCurve), rm.defense, weights.defense));
    out.intelligence = std::max<uint64_t>(
        1ULL, scaleStat(evalHillCurve(level, kEnemyIntCurve), rm.intelligence, weights.intelligence));

    // 仙防：基准曲线 × 档位倍率；1 周目减半（向上取整，最低 1）
    const uint64_t mdefRef = evalHillCurve(level, kEnemyMDefRef);
    uint64_t mdef = mulDiv(mdefRef, kMDefTierPercent[static_cast<size_t>(mdefTier)], 100ULL);
    if(playthrough <= 1) { mdef = (mdef + 1) / 2; }
    out.magicDefense = std::max<uint64_t>(1ULL, mdef);

    // 可选局部覆盖（仅极少数需要精确卡帧的怪使用，默认全空）
    if(overrides.maxHp) out.maxHp = *overrides.maxHp;
    if(overrides.attack) out.attack = *overrides.attack;
    if(overrides.defense) out.defense = *overrides.defense;
    if(overrides.magicDefense) out.magicDefense = *overrides.magicDefense;
    if(overrides.intelligence) out.intelligence = *overrides.intelligence;
    return out;
}

} // namespace tt::rules
