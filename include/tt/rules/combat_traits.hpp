#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <optional>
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
    LethalDamage,    // The final HP loss would knock out the defender
    PrimaryAttackSettled, // Resolve follow-on HP changes after the main attack
    DirectDamageReceived,
    OffensiveTacticLanded,
    TacticCost,
    AllyActiveAttack,
    EffectiveAllyTreatment,
    AttackItemPower,
    OffensiveActionHit,
    ActionMemory,
    OpeningAtb,
    AilmentDuration,
    EnemyAttackTarget,
    NormalAttackHit,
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
    SurviveLethalDamage,
    SplashAttack,
    LoneOpponentDamage,
    RemainingHpDamage,
    ExecuteLowHpTarget,
    DefenseAttackBonus,
    DefenseReflection,
    RepeatOffensiveTactic,
    AllyHealthRecovery,
    TacticHealthRecovery,
    ItemRecovery,
    Wound,
    TacticMpReduction,
    TeamActiveDamage,
    HealAttackBoost,
    ItemAttackPower,
    WeakenNextTactic,
    ExchangeAttackElement,
    InitialAtb,
    DrainAtb,
    RefundKillAtb,
    CleanseOnActionEnd,
    ShortenAilment,
    RegenerateOnActionEnd,
    PoisonOnHit,
    DrainSpecialGauge,
    PreferLowHpTarget,
    SealCombatTraits,
};

enum class DamageOrigin : uint8_t {NormalAttack,DerivedAttack,Splash,AdditionalPhysical,Tactic,Special,Item,ElementalFollowup};
enum class DamageFilter : uint8_t {AnyDirect,Physical,PhysicalOrTactic,Tactic,NormalAttack,Elemental};
struct DamageContext {
    unsigned attacker,defender;
    DamageOrigin origin;
    unsigned element=0;
    bool weakness=false;
    std::optional<unsigned> activeAction={};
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
    bool replaceDefeatedTarget=false;
    std::optional<uint8_t> lowHpGuardProbability;
};

struct TraitDefinition {
    uint16_t id=0;
    std::string name,description;
    std::vector<TraitEffect> effects;
    std::optional<std::vector<TraitEffect>> bossEffects={};
    const std::vector<TraitEffect>& effectsFor(bool boss) const {
        return boss&&bossEffects?*bossEffects:effects;
    }
};

struct TraitEffectState {
    uint32_t uses=0;           // activations in this battle
    uint64_t lastActivation=0; // elapsed step of the last activation
    std::optional<unsigned> lastSourceAction;
};
// Battle-local memory of the holder's most recent offensive spell, maintained
// by the battle flow itself and readable by element enchant traits.
struct CombatSpellMemory {
    unsigned element=0;
    std::array<uint8_t,4> targets{};
    std::array<uint64_t,4> damage{};
    uint8_t hits=0;
};
struct ElementalAttackMemory {
    unsigned element;
    uint64_t baseDamage;
};
class CombatantTraits {
public:
    const std::vector<uint16_t>& bindings() const {return activeTraits;}
    void bind(uint16_t id){activeTraits.push_back(id);}
    bool usesBossEffects() const {return bossEffects;}
    void useBossEffects(){bossEffects=true;}
    TraitEffectState& effectState(uint16_t id,TraitEvent event,TraitEffectKind effect){
        return activationsByEffect[{id,event,effect}];
    }
    uint32_t activations(uint16_t id,TraitEvent event,TraitEffectKind effect) const {
        const auto found=activationsByEffect.find({id,event,effect});
        return found==activationsByEffect.end()?0:found->second.uses;
    }
    CombatSpellMemory spellMemory;
    uint8_t nextHealthRecoveryReduction=0;
    struct AttackBoost {
        unsigned percent=0, remainingAttacks=0;
        std::optional<unsigned> appliedTo;
    } attackBoost;
    struct TacticMark {unsigned target, reduction;};
    std::optional<TacticMark> markedOpponent;
    std::optional<ElementalAttackMemory> storedTactic;
    uint64_t storedNormalDamage=0;
    bool sealed() const {return seal.has_value();}
    bool canBeSealed() const {return !seal&&!waitingForRecoveryAction;}
    void applySeal(bool sourceIsAlly,unsigned sourceAction,unsigned alliedActions);
    void advanceSeal(bool ownAction,bool actorIsAlly,unsigned action);
private:
    struct Seal {
        bool sourceIsAlly;
        unsigned sourceAction,alliedActionsRemaining;
    };
    std::vector<uint16_t> activeTraits;
    bool bossEffects=false;
    std::map<std::tuple<uint16_t,TraitEvent,TraitEffectKind>,TraitEffectState> activationsByEffect;
    std::optional<Seal> seal;
    bool waitingForRecoveryAction=false;
};

enum class RecoverySource : uint8_t {None,Spell,Special,Item};
enum class RecoveryResource : uint8_t {Health,Mana};
struct RecoveryContext {
    unsigned caster,target;
    RecoverySource source;
    RecoveryResource resource;
};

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

enum class StrikeOrigin : uint8_t {ActiveAttack,Opening,Counter,FollowUp,AfterAction};
enum class StrikeTargetPolicy : uint8_t {ChooseTarget,RequireOriginal,ReplaceOriginal};

// The battle layer owns sequencing, presentation and ATB bookkeeping.
struct DerivedAction {
    StrikeOrigin origin;
    unsigned actor;
    std::optional<unsigned> target;
    StrikeTargetPolicy targetPolicy;
    unsigned powerPercent=100;
    unsigned sourceSerial=0;
    std::optional<unsigned> tactic;
};

struct SplashStrike {
    unsigned target;
    unsigned powerPercent;
};
struct NormalAttackEffects {
    uint64_t lifesteal=0;
    bool attemptPoison=false;
    std::vector<DerivedAction> actions;
    std::vector<SplashStrike> splashes;
};
struct AtbReward {unsigned points=0;bool hurry=false;};

namespace combat_traits {
// Records the element and per-target damage of an offensive spell in the
// caster's battle-local memory. Pure bookkeeping without randomness.
void recordSpell(CombatSetup& state,unsigned caster,const SkillDefinition& skill,const SpellResolution& result);
// Emits free strikes for every configured unit after the opening finishes.
void battleStart(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                 unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes);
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
void sealOnNormalHit(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                     unsigned attacker,unsigned defender,unsigned elapsed,unsigned action);
void advanceTraitSeals(CombatSetup& state,unsigned actor,unsigned action);
unsigned physicalDefenseBonus(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed);
uint64_t settleDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount);
uint64_t protectFromLethalDamage(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                 unsigned defender,unsigned elapsed,uint64_t amount);
uint64_t bonusAfterNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                unsigned attacker,unsigned defender,uint64_t totalStrength,uint64_t totalDefense,unsigned elapsed);
bool executeAfterNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned defender,uint64_t totalStrength,unsigned elapsed);
uint64_t defenseReflection(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                           unsigned defender,uint64_t totalDefense,unsigned elapsed,unsigned sourceAction);
void repeatOffensiveTactic(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                           unsigned caster,unsigned tactic,std::optional<unsigned> target,unsigned elapsed,
                           unsigned sourceAction,std::vector<DerivedAction>& actions);
// The holder's attack applied actual HP loss; emits lifesteal and follow-up strikes.
NormalAttackEffects attackLanded(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                 unsigned attacker,unsigned defender,uint64_t lost,StrikeOrigin origin,
                                 unsigned elapsed,unsigned serial);
// The defender was hit and the damage applied; emits counters and trait reflection.
void attackReceived(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,StrikeOrigin origin,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedAction>& strikes);
// A heal cast by the holder is being applied; boosts spell and item healing.
void recoveryBoost(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   const RecoveryContext& recovery,unsigned elapsed,uint64_t& amount);
void healthRecoveryCompleted(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                             const RecoveryContext& recovery,unsigned elapsed,uint64_t restored);
unsigned tacticMpCost(const CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned caster,unsigned cost);
uint64_t itemAttackPower(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned elapsed,uint64_t base,uint64_t intelligence);
void markOffensiveTarget(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned target,unsigned elapsed);
void expireTacticMarks(CombatSetup& state,unsigned actor);
uint64_t finishElementalTactic(CombatSetup& state,const OriginalCombatCatalog& catalog,unsigned caster,
                              unsigned element,uint64_t baseDamage);
std::optional<ElementalAttackMemory> finishNormalAttack(CombatSetup& state,const OriginalCombatCatalog& catalog,
                                                       unsigned attacker,uint64_t baseDamage);
// The holder defeated an enemy; reports whether the holder's ATB may advance.
AtbReward enemyDown(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                    unsigned killer,unsigned elapsed);
// The holder's action fully completed; emits end-of-action strikes.
uint64_t actionEnd(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                   unsigned actor,unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes);
void adjustOpeningAtb(CombatSetup& state,const OriginalCombatCatalog& catalog);
unsigned shortenedAilmentDuration(const CombatSetup& state,const OriginalCombatCatalog& catalog,
                                  unsigned defender,unsigned turns);
std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const OriginalCombatCatalog& catalog,CombatRandom& random,
                                            unsigned attacker,unsigned elapsed,const std::vector<unsigned>& eligible);
}
}
