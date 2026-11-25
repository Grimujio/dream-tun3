#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>
namespace tt {
struct CombatSetup;
class OriginalCombatCatalog;
class CombatRandom;
struct SkillDefinition;
struct SpellResolution;

constexpr unsigned characterTraitCapacity=2;
constexpr unsigned enemyTraitCapacity=3;
struct CharacterTraitBinding {
    uint16_t id=0;
    uint64_t minLevel=1;
};

// Trait triggers are typed battle events evaluated at explicit call sites in
// the battle flow; there is no generic event dispatch. Character and enemy
// ids only select configurations, never trait behavior.
enum class TraitEvent : uint8_t {
    BattleStart,     // Opening finished, before regular scheduling
    ActionStart,     // The holder's own action formally starts
    AttackResolving, // The holder's attack resolves, damage not yet applied
    AttackMissed,   // The initial normal-attack accuracy check failed
    AttackLanded,    // The holder's attack applied damage; actual loss readable
    AttackReceived,  // The holder was hit and the damage applied
    HealCast,        // The holder's spell or item healing is being applied
    ActionEnd,       // The holder's action fully completed
    EnemyDown,       // The holder defeated an enemy
    PhysicalDefense, // Base defense is being assembled for a physical hit
    DamageDealt,     // Scale outgoing damage before defender traits
    DamageTaken,     // Scale incoming damage before HP changes
};

enum class TraitEffectKind : uint8_t {
    AttackPowerPercent,   // Scale the attack power before settlement
    DefensePiercePercent, // Pierce part of the raw defender defense
    CappedDefensePierce,  // Defense pierce capped by raw attacker power
    CriticalDefensePierce, // Select a distinct pierce rate for a critical hit
    HitReroll,             // Recheck normal-attack accuracy once
    CriticalChancePoints, // Add percentage points to a critical chance
    CriticalDamagePercent, // Final physical damage bonus on a critical hit
    FinalDamagePercent,   // Adjust the final damage
    ElementEnchant,       // Add recorded spell element damage to normal attacks
    LifestealPercent,     // Recover HP by the actual HP loss dealt
    ReflectPercent,       // Return damage by the actual HP loss taken
    RecoveryPercent,      // Boost healing the holder casts
    FreeStrike,           // Extra attack that does not consume ATB
    CounterStrike,        // Derived counter attack after being hit
    ComboStrike,          // Derived follow-up attack on the struck target
    GuardSubstitute,      // Take an attack aimed at an ally
    KillHurry,            // Advance the holder's ATB after a kill
    PhysicalDefensePercent,
    DamagePercent,
    OwnerHpAtMostDamage,
    OwnerLowHpDamage,
    OwnerHighHpDamage,
    TargetLowHpDamage,
    TargetAilmentDamage,
    OwnerHpScaledDamage,
    TargetAtbScaledDamage,
    FormationDamage,
    ElementalDamage,
};

enum class DamageOrigin : uint8_t {NormalAttack,DerivedAttack,Tactic,Special,Item,ElementalFollowup};
enum class DamageFilter : uint8_t {AnyDirect,Physical,PhysicalOrTactic,Tactic,NormalAttack,Elemental};
struct DamageContext {
    unsigned attacker,defender;
    DamageOrigin origin;
    unsigned element=0;
    bool weakness=false;
};

struct TraitEffect {
    TraitEvent event=TraitEvent::ActionEnd;
    uint8_t ownerHpBelowPercent=0; // 0 keeps the trigger unconditional
    TraitEffectKind effect=TraitEffectKind::FreeStrike;
    int32_t primary=0,secondary=0; // effect parameters; meaning depends on the kind
    uint8_t probability=100;       // percent chance per qualifying event
    uint8_t maxUses=0;             // 0 = unlimited activations per battle
    uint16_t cooldownSteps=0;      // elapsed battle steps between activations
    int8_t priority=0;             // higher evaluates first, ties keep declaration order
    DamageFilter damageFilter=DamageFilter::AnyDirect;
};

struct TraitDefinition {
    uint16_t id=0;
    std::string name,description;
    std::vector<TraitEffect> effects;
};

struct TraitEffectState {
    uint32_t uses=0;           // activations in this battle
    uint64_t lastActivation=0; // elapsed step of the last activation
};
// Battle-local memory of the holder's most recent offensive spell, maintained
// by the battle flow itself and readable by element enchant traits.
struct CombatSpellMemory {
    unsigned element=0;
    std::array<uint8_t,4> targets{};
    std::array<uint64_t,4> damage{};
    uint8_t hits=0;
};
class CombatantTraits {
public:
    const std::vector<uint16_t>& bindings() const {return activeTraits;}
    void bind(uint16_t id){activeTraits.push_back(id);}
    TraitEffectState& effectState(uint16_t id,TraitEvent event,TraitEffectKind effect){
        return activationsByEffect[{id,event,effect}];
    }
    uint32_t activations(uint16_t id,TraitEvent event,TraitEffectKind effect) const {
        const auto found=activationsByEffect.find({id,event,effect});
        return found==activationsByEffect.end()?0:found->second.uses;
    }
    CombatSpellMemory spellMemory;
private:
    std::vector<uint16_t> activeTraits;
    std::map<std::tuple<uint16_t,TraitEvent,TraitEffectKind>,TraitEffectState> activationsByEffect;
};

enum class RecoverySource : uint8_t {None,Spell,Item};

// Stage-correct damage modifiers produced by traits and consumed by
// OriginalCombatRules::damage. Empty values keep the original arithmetic, and
// a battle without configured traits never produces them.
struct DamageModifiers {
    int32_t powerPercent=0;         // applied to the attack power before defense
    uint8_t defensePiercePercent=0; // applied to the raw defense before other modifiers
    uint8_t bonusElement=0;         // 0 = no elemental bonus
    uint32_t bonusElementPercent=0; // portion of the base damage added as elemental damage
    int32_t finalPercent=0;         // applied after equipment reduction and the elemental bonus
    uint8_t cappedPiercePercent=0, pierceAttackCapPercent=0;
    uint8_t criticalPiercePercent=0, criticalChancePoints=0;
    int32_t criticalDamagePercent=0;
    unsigned physicalDefensePercent=0;
};

// A derived action request produced by trait effects. The battle layer owns
// sequencing, presentation and ATB bookkeeping; strike-producing effects only
// fire on main actions so a derived action can never enqueue another one.
struct DerivedStrike {
    enum class Origin : uint8_t {Free,Counter,Combo,ActionEnd} origin=Origin::Free;
    unsigned actor=0,target=0,depth=0;
    unsigned sourceSerial=0; // presentation serial of the originating action
};

namespace combat_traits {
// Records the element and per-target damage of an offensive spell in the
// caster's battle-local memory. Pure bookkeeping without randomness.
void recordSpell(CombatSetup& state,unsigned caster,const SkillDefinition& skill,const SpellResolution& result);
// Emits free strikes for every configured unit after the opening finishes.
void battleStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned elapsed,unsigned serial,std::vector<DerivedStrike>& strikes);
// The holder's action starts: action-scoped attack modifiers.
DamageModifiers actionStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                            unsigned actor,unsigned elapsed);
// The holder's attack resolves: applies guard substitution on the defender
// side and returns the defender to strike, merging the holder's per-strike
// modifiers into the given settlement context.
unsigned resolveAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                       unsigned attacker,unsigned defender,unsigned elapsed,DamageModifiers& modifiers);
bool retryAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed);
unsigned physicalDefenseBonus(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed);
uint64_t settleDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount);
// The holder's attack applied actual HP loss; emits lifesteal and follow-up strikes.
void attackLanded(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                  unsigned attacker,unsigned defender,uint64_t lost,unsigned depth,unsigned elapsed,unsigned serial,
                  uint64_t& lifesteal,std::vector<DerivedStrike>& strikes);
// The defender was hit and the damage applied; emits counters and trait reflection.
void attackReceived(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,unsigned depth,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedStrike>& strikes);
// A heal cast by the holder is being applied; boosts spell and item healing.
void recoveryBoost(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   unsigned caster,RecoverySource source,unsigned elapsed,uint64_t& amount);
// The holder defeated an enemy; reports whether the holder's ATB may advance.
bool enemyDown(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned killer,unsigned elapsed);
// The holder's action fully completed; emits end-of-action strikes.
void actionEnd(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
               unsigned actor,unsigned depth,unsigned elapsed,unsigned serial,std::vector<DerivedStrike>& strikes);
}
}
