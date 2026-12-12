#pragma once
#include "tt/audio/music_id.hpp"
#include "tt/characters/catalog.hpp"
#include "tt/rules/combat_targets.hpp"
#include "tt/rules/combat_traits.hpp"
#include "tt/rules/random.hpp"
#include <array>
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
enum class EnemyCategory { Normal, Boss, StorySpecial };
enum class BattleItemOperation { Unavailable, HealHealth, HealMana, HealBoth, ReviveFull, Skill };
struct SkillDefinition {
    unsigned id = 0, mpCost = 0, healingPower = 0, offensivePower = 0, element = 0, visual = 0;
    SkillOperation operation = SkillOperation::Unavailable;
    SkillModifier modifier = SkillModifier::None;
    TargetPolicy targets;
    std::optional<unsigned> curedStatus;
    bool fullRevival = false;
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
struct EnemyDefinition {
    unsigned id = 0, hp = 0, maxMp = 0, attack = 0, defense = 0, intelligence = 0, speed = 0, level = 0, element = 0;
    unsigned effectBand = 0;
    EnemyEffectImmunities effectImmunities;
    unsigned hitRate = 0, criticalRate = 0, goldReward = 0, xpReward = 0;
    unsigned targetLevel = 0;
    unsigned hardHpPercent = 100;
    // NG+ keeps the authored level for source compatibility but anchors the
    // enemy's post-action ATB reset to its playthrough target level.
    unsigned actionResetLevel() const { return targetLevel ? targetLevel : level; }
    EnemyAiWeights ai;
    std::vector<unsigned> skills;
    EnemyCategory category = EnemyCategory::Normal;
    std::vector<uint16_t> traits;
    std::vector<EnemyDrop> drops;
    std::optional<EnemyReward> firstWin;
};
struct EquipmentBattleDefinition {
    int attack = 0, defense = 0, intelligence = 0, speed = 0;
    unsigned maxHp = 0;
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
    unsigned hp = 0, mp = 0, skill = 0;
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
// Screen-space anchors of the four party columns, authored in the combat rules table.
struct PartyFormationPlacement {
    unsigned frontX = 0, rearOffset = 0, columnStep = 0, firstY = 0, rowStep = 0;
};
struct MapEncounter {};
struct FormationBattle {
    uint16_t kind = 0;
};
using BattleSelection = std::variant<MapEncounter, FormationBattle>;
struct CombatCatalog {
    explicit CombatCatalog(const Content& content);
    const EnemyDefinition& enemy(unsigned id) const;
    const SkillDefinition& skill(unsigned id) const;
    const EquipmentBattleDefinition& equipmentItem(unsigned id) const;
    const EnemyFormation& formation(unsigned kind, unsigned choice) const;
    const TraitDefinition* trait(unsigned id) const;

    std::string resourceIdentity;
    CharacterCatalog characters;
    std::vector<EnemyDefinition> enemies;
    std::vector<SkillDefinition> skills;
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
    std::vector<unsigned> enemyRecoveryLevels, recoveryLevels, recoveryDivisors, statusFrames;
    std::vector<unsigned> formationChoices, escapeAllowed;
    std::vector<uint8_t> defeatAllowed;
    std::vector<MusicId> battleMusic;
    // Battle preparation resolves bindings from these definitions; tests may replace them per fixture.
    std::vector<TraitDefinition> traits;
    std::map<unsigned, std::vector<CharacterTraitBinding>> characterTraits;
    std::map<unsigned, std::vector<uint16_t>> enemyTraits;
    std::set<unsigned> storySpecialEnemies;

private:
    // Derived lookup for the hot trait-binding path; rebuilt when fixtures
    // replace the public table in place or change its size.
    mutable std::unordered_map<unsigned, size_t> traitIndex;
    mutable size_t traitIndexSize = static_cast<size_t>(-1);
    void rebuildTraitIndex() const;
};
}
