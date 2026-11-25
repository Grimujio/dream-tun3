#pragma once
#include "tt/music_id.hpp"
#include "tt/original_character_catalog.hpp"
#include "tt/rules/combat_targets.hpp"
#include "tt/rules/combat_traits.hpp"
#include "tt/rules/random.hpp"
#include <array>
#include <set>

namespace tt {
enum class SkillOperation {
    Unavailable,NoEffect,Heal,ElementalDamage,Cure,Revive,Escape,Modifier,DrainHealth,DrainMana,Assassinate,
    Sleep,Blind,Poison,Confusion,Silence
};
enum class SkillModifier {None,AttackBoost,AttackWeaken,DefenseBoost,DefenseWeaken,Haste,Slow};
enum class EquipmentPassive {
    None,All,Critical,Physical,Spell,Elements,Reflect,Ice,Earth,Thunder,Wind,Fire,
    IceHalf,EarthHalf,ThunderHalf,WindHalf,FireHalf,
    ImmuneAssassination,ImmuneCommon,ImmuneConfusion,ImmuneSleep,ImmuneSleepConfusion
};
enum class EnemyDecision {Attack,Wait,Escape,Cast};
enum class BattleItemOperation {Unavailable,HealHealth,HealMana,HealBoth,ReviveFull,Skill};
struct SkillDefinition {
    unsigned id=0,mpCost=0,healingPower=0,offensivePower=0,element=0,visual=0;
    SkillOperation operation=SkillOperation::Unavailable;
    SkillModifier modifier=SkillModifier::None;
    TargetPolicy targets;
    std::optional<unsigned> curedStatus;
    bool fullRevival=false;
};
struct EnemyDefinition {
    unsigned id=0,hp=0,maxMp=0,attack=0,defense=0,intelligence=0,speed=0,level=0,element=0;
    unsigned hitGroup=0,criticalGroup=0,aiGroup=0,goldReward=0,xpReward=0;
    std::vector<unsigned> skills;
};
struct EquipmentBattleDefinition {
    int attack=0,defense=0,intelligence=0,speed=0;
    int bonusAttack=0,bonusDefense=0,bonusIntelligence=0,bonusSpeed=0;
    unsigned periodReduction=0,element=0,weaponElement=0,spellElement=0,halfElement=0,hitGroup=0,criticalGroup=0;
    EquipmentPassive passive=EquipmentPassive::None;
    unsigned rate=0;
};
struct BattleItemDefinition {
    BattleItemOperation operation=BattleItemOperation::Unavailable;
    unsigned amount=0,skill=0;
    TargetPolicy targets;
};
struct FormationMember {unsigned enemy=0,x=0,y=0;bool loadArt=false;};
struct EnemyFormation {unsigned kind=0,choice=0;std::vector<FormationMember> members;};
struct OriginalCombatCatalog {
    explicit OriginalCombatCatalog(const Content& content);
    const EnemyDefinition& enemy(unsigned id) const;
    const SkillDefinition& skill(unsigned id) const;
    const EquipmentBattleDefinition& equipmentItem(unsigned id) const;
    const EnemyFormation& formation(unsigned kind,unsigned choice) const;
    const TraitDefinition* trait(unsigned id) const;

    std::string resourceIdentity;
    OriginalCharacterCatalog characters;
    std::vector<EnemyDefinition> enemies;
    std::vector<SkillDefinition> skills;
    std::map<unsigned,EquipmentBattleDefinition> equipment;
    std::vector<BattleItemDefinition> items;
    std::vector<EnemyFormation> formations;
    std::map<std::pair<unsigned,unsigned>,size_t> formationIndex;
    std::map<unsigned,unsigned> mapKinds;
    CombatProbabilityTables accuracy;
    std::vector<std::vector<EnemyDecision>> enemyDecisions;
    std::vector<std::vector<unsigned>> elementalDefense,recoveryRows,effectScores;
    std::vector<unsigned> enemyRecoveryLevels,recoveryLevels,recoveryDivisors,effectThresholds,statusFrames;
    std::vector<unsigned> formationChoices,escapeAllowed;
    std::vector<MusicId> battleMusic;
    unsigned maxDefenseGap=65535;
    // Data-driven battle traits: definitions plus the per-unit bindings
    // resolved at battle preparation. The enemy table stays empty until enemy
    // traits are configured; the binding shape is unit-generic.
    std::vector<TraitDefinition> traits;
    std::map<unsigned,std::vector<CharacterTraitBinding>> characterTraits;
    std::map<unsigned,std::vector<uint16_t>> enemyTraits;
    std::set<unsigned> storySpecialEnemies;
};
}
