#pragma once
#include "tt/audio/music_id.hpp"
#include "tt/characters/catalog.hpp"
#include "tt/rules/combat_targets.hpp"
#include "tt/rules/combat_traits.hpp"
#include "tt/rules/enemy_growth.hpp"
#include "tt/rules/random.hpp"
#include <array>
#include <algorithm>
#include <stdexcept>
#include <unordered_map>
#include <set>
#include <variant>

namespace tt {
enum class SkillOperation {
    Unavailable,
    Inspect,
    Heal,
    ElementalDamage,
    Cure,
    Revive,
    Escape,
    Modifier,
    DrainHealth,
    DrainMana,
    Assassinate,
    Sleep,
    Blind,
    Poison,
    Confusion,
    Silence
};
enum class SkillModifier { None, AttackBoost, AttackWeaken, DefenseBoost, DefenseWeaken, Haste, Slow };
enum class EquipmentPassive {
    None,
    All,
    Critical,
    Physical,
    Spell,
    Elements,
    Reflect,
    Ice,
    Earth,
    Thunder,
    Wind,
    Fire,
    IceHalf,
    EarthHalf,
    ThunderHalf,
    WindHalf,
    FireHalf,
    ImmuneAssassination,
    ImmuneCommon,
    ImmuneConfusion,
    ImmuneSleep,
    ImmuneSleepConfusion
};
enum class EnemyDecision { Attack, Wait, Escape, Cast };
enum class BattleItemOperation { Unavailable, HealHealth, HealMana, HealBoth, ReviveFull, Skill };
struct SkillDefinition {
    unsigned id = 0, mpCost = 0, healingPower = 0, offensivePower = 0, element = 0, visual = 0;
    unsigned statScalePercent = 100, mdefPiercePercent = 0;
    SkillOperation operation = SkillOperation::Unavailable;
    SkillModifier modifier = SkillModifier::None;
    TargetPolicy targets;
    std::optional<unsigned> curedStatus;
    bool fullRevival = false;
    bool special = false;
};
struct EnemyAiWeights {
    unsigned attack = 100, wait = 0, escape = 0, cast = 0;
};
struct EffectChanceFormula {
    unsigned basePercent = 50, bandStepPercent = 5, penaltyStepPercent = 5, minPercent = 5, maxPercent = 100;
    unsigned levelsPerBand = 10, maxLevelBand = 9, assassinationPenalty = 7;
};
struct EnemyEffectLimits {
    std::optional<uint64_t> drainHealth, drainMana, assassination, itemAssassination;
};
struct EnemyEffectImmunities {
    bool drainHealth = false, drainMana = false, assassination = false, itemAssassination = false;
};
struct EnemyReward {
    unsigned item = 0, quantity = 0;
};
struct EnemyDrop : EnemyReward {
    unsigned chance = 0;
};
struct EnemySpeedRoles {
    double minMultiplier = 0.8;
    double maxMultiplier = 2.5;
    double mobMultiplier = 0.85;
    double eliteMultiplier = 1.1;
    double bossMultiplier = 1.4;
    std::array<double, 4> playthroughMultipliers{ 1.0, 1.2, 1.45, 1.75 };
};
struct EnemyDefinition {
    unsigned id = 0;
    uint64_t hp = 0, attack = 0, defense = 0, magicDefense = 0, intelligence = 0, speed = 0;
    unsigned maxMp = 0, speedTier = 0, level = 0, element = 0;
    std::array<unsigned, 4> targetLevels{ 1, 2, 3, 4 };
    unsigned effectBand = 0;
    EnemyEffectImmunities effectImmunities;
    unsigned hitRate = 0, criticalRate = 0, xpReward = 0;
    uint64_t goldReward = 0;
    unsigned targetLevel = 0;
    unsigned hardHpPercent = 100;
    // NG+ keeps the authored level for source compatibility but anchors the
    // enemy's post-action ATB reset to its playthrough target level.
    unsigned actionResetLevel() const { return targetLevel ? targetLevel : level; }
    EnemyAiWeights ai;
    std::vector<unsigned> skills;
    rules::EnemyRole role = rules::EnemyRole::Mob;
    rules::MagicDefenseTier mdefTier = rules::MagicDefenseTier::C;
    rules::EnemyArchetypeWeights archetype;
    rules::EnemyStatOverrides statOverrides;
    std::vector<uint16_t> traits;
    std::vector<EnemyDrop> drops;
    std::optional<EnemyReward> firstWin;
};
struct EquipmentBattleDefinition {
    uint32_t attack = 0, defense = 0, magicDefense = 0;
    int32_t intelligence = 0, speed = 0;
    uint64_t maxHp = 0;
    unsigned atbRatePercent = 0, hitRate = 0, criticalRate = 0;
    EquipmentPassive passive = EquipmentPassive::None;
    unsigned rate = 0;
};
// The one static ATB curve every combatant shares: a power law of speed.
struct AtbDefinition {
    double baseRate = 0.048; // gauge fraction per second at speed 1
    double speedExponent = 0.24;
    double maxRate = 0.4; // cap on the base curve, 2.5 s for a full gauge
    unsigned hastePercent = 150, slowPercent = 50;
};
struct BattleItemDefinition {
    BattleItemOperation operation = BattleItemOperation::Unavailable;
    uint32_t hp = 0, mp = 0;
    unsigned skill = 0;
    bool fullHp = false, fullMp = false;
    TargetPolicy targets;
};
struct FormationMember {
    unsigned enemy = 0;
    int x = 0, y = 0;
};
struct EnemyFormation {
    unsigned kind = 0, choice = 0;
    std::vector<FormationMember> members;
};
struct EncounterDefinition {
    MusicId music;
    unsigned choiceCount;
    bool canEscape;
    bool allowDefeat;
    bool enabled;
};
// Screen-space anchors of the four party columns, authored in the combat rules table.
struct PartyFormationPlacement {
    unsigned frontX = 0, rearOffset = 0, columnStep = 0, firstY = 0, rowStep = 0;
};
struct MapEncounter {};
struct FormationBattle {
    uint16_t kind = 0;
};
using BattleSelection = std::variant<MapEncounter, FormationBattle>;
// Boundaries are inclusive and the final authored row applies above its listed level.
inline size_t levelBandIndex(const std::vector<unsigned>& boundaries, uint64_t level) {
    if(boundaries.empty()) throw std::runtime_error("Missing combat level bands");
    return size_t(std::lower_bound(boundaries.begin(), boundaries.end(), std::min<uint64_t>(level, boundaries.back())) -
                  boundaries.begin());
}

struct CombatCatalog {
    explicit CombatCatalog(const Content& content);
    bool hasEnemy(unsigned id) const { return enemyIndex.count(id) != 0; }
    const EnemyDefinition& enemy(unsigned id) const;
    EnemyDefinition& enemy(unsigned id);
    const SkillDefinition& skill(unsigned id) const;
    bool hasSkill(unsigned id) const { return skills.count(id) != 0; }
    const EquipmentBattleDefinition& equipmentItem(unsigned id) const;
    const EnemyFormation& formation(unsigned kind, unsigned choice) const;
    const EncounterDefinition& encounter(unsigned id) const;
    const TraitDefinition* trait(unsigned id) const;
    rules::EnemyCombatStats resolveEnemyStats(uint16_t enemyId, uint64_t effectiveLevel, unsigned playthrough,
                                              std::optional<rules::EnemyRole> roleOverride = std::nullopt) const;

    std::string resourceIdentity;
    CharacterCatalog characters;
    EnemySpeedRoles speedRoles;
    std::vector<EnemyDefinition> enemies;
    std::map<unsigned, SkillDefinition> skills;
    std::map<unsigned, EquipmentBattleDefinition> equipment;
    std::map<unsigned, BattleItemDefinition> items;
    std::vector<EnemyFormation> formations;
    PartyFormationPlacement partyFormation;
    std::map<std::pair<unsigned, unsigned>, size_t> formationIndex;
    std::map<unsigned, unsigned> mapKinds;
    CombatProbabilityTables accuracy;
    AtbDefinition atb;
    EffectChanceFormula effectChance;
    EnemyEffectLimits enemyEffectLimits;
    PoisonDamageRange poisonDamage;
    std::vector<std::vector<unsigned>> elementalDefense, recoveryRows;
    unsigned spellWeakBonusPercent = 35, spellResistPenaltyPercent = 30;
    std::vector<unsigned> enemyRecoveryLevels, recoveryLevels, recoveryDivisors, statusFrames;
    // Battle preparation resolves bindings from these definitions; tests may replace them per fixture.
    std::vector<TraitDefinition> traits;
    std::map<unsigned, std::vector<CharacterTraitBinding>> characterTraits;
    std::map<unsigned, std::vector<uint16_t>> enemyTraits;
    std::set<unsigned> storySpecialEnemies;

private:
    std::map<unsigned, size_t> enemyIndex;
    std::map<unsigned, EncounterDefinition> encounters;
    // Derived lookup for the hot trait-binding path; rebuilt when fixtures
    // replace the public table in place or change its size.
    mutable std::unordered_map<unsigned, size_t> traitIndex;
    mutable size_t traitIndexSize = static_cast<size_t>(-1);
    void rebuildTraitIndex() const;
};
}
