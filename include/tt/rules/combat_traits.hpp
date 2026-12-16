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
struct CombatCatalog;
class CombatRandom;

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
    CappedDefensePierce,   // Defense pierce capped by raw attacker power
    CriticalDefensePierce, // Select a distinct pierce rate for a critical hit
    HitReroll,             // Recheck normal-attack accuracy once
    CriticalChancePoints,  // Add percentage points to a critical chance
    CriticalDamagePercent, // Final physical damage bonus on a critical hit
    LifestealPercent,      // Recover HP by the actual HP loss dealt
    ReflectPercent,        // Return damage by the actual HP loss taken
    FreeStrike,            // Extra attack that does not consume ATB
    CounterStrike,         // Derived counter attack after being hit
    ComboStrike,           // Derived follow-up attack on the struck target
    GuardSubstitute,       // Take an attack aimed at an ally
    PhysicalDefensePercent,
    DamagePercent,
    OwnerHpAtMostDamage,
    OwnerLowHpDamage,
    OwnerHighHpDamage,
    TargetLowHpDamage,
    TargetAilmentDamage,
    TargetAtbScaledDamage,
    FormationDamage,
    ElementalDamage,
    SurviveLethalDamage,
    SplashAttack,
    LoneOpponentDamage,
    ApplyIntimidate,
    IntimidateDamage,
    IntimidateDetonate,
    ExecuteThreshold,
    SharpArrowCritBonus,
    GainSharpArrow,
    ChargedSniperShot,
    ChargedSniperDrainAtb,
    DefenseToAttackPercent, // Add % of total physical defense into attack power
    SpeedToAttackPercent,   // Add % of total speed into attack power (secondary=1: only vs sealed target)
    SealedTargetDamage,     // Bonus physical damage vs targets whose traits are sealed
    MissingHpDamage,        // Bonus damage proportional to missing HP%, capped at secondary%
    AtbDrainResistance,     // Reduce incoming ATB drain by primary%
    SealDurationCap,        // Cap incoming trait seal duration to primary allied actions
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
    ActionChainRecovery,
    QimouFollowUp,
};

enum class DamageOrigin : uint8_t {NormalAttack,DerivedAttack,Splash,AdditionalPhysical,Tactic,Special,Item,ElementalFollowup};
enum class DamageFilter : uint8_t {AnyDirect,Physical,PhysicalOrTactic,Tactic,NormalAttack,Elemental};
enum class ChainRecoveryResourceMode : uint8_t {HpFirstThenMp,HpOnly,MpOnly};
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
    int64_t primary = 0, secondary = 0; // effect parameters; meaning depends on the kind
    uint8_t probability=100;       // percent chance per qualifying event
    uint32_t maxUses = 0;          // 0 = unlimited activations per battle
    uint32_t cooldownSteps = 0;    // elapsed battle steps between activations
    int32_t priority = 0;          // higher evaluates first, ties keep declaration order
    DamageFilter damageFilter=DamageFilter::AnyDirect;
    bool replaceDefeatedTarget=false;
    std::optional<uint8_t> lowHpGuardProbability;
    bool guardSingleTactic = false;
    uint8_t guardAtbReward = 0;
    uint8_t guardAttackBoost = 0;
    uint8_t freeCostHpPercent = 0;
    uint32_t bossStrengthMultiplier = 0;
    ChainRecoveryResourceMode resourceMode=ChainRecoveryResourceMode::HpFirstThenMp;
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
struct ElementalAttackMemory {
    unsigned element;
    uint64_t baseDamage;
};
class CombatantTraits {
public:
    struct TacticMark {unsigned target=0, reduction=0, damageTakenPercent=0, remainingHits=3;};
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
    uint8_t woundReduction() const {return nextHealthRecoveryReduction;}
    void applyWound(uint8_t reduction){nextHealthRecoveryReduction=reduction;}
    void clearWound(){nextHealthRecoveryReduction=0;}
    void applyAttackBoost(unsigned percent,unsigned attacks){attackBoost={percent,attacks,std::nullopt};}
    unsigned attackBoostRemaining() const {return attackBoost.remainingAttacks;}
    unsigned consumeAttackBoost(unsigned activeAction);
    std::optional<TacticMark> tacticMark() const {return markedOpponent;}
    void markOpponent(unsigned target,unsigned reduction,unsigned damageTakenPercent=0,unsigned hits=3){markedOpponent=TacticMark{target,reduction,damageTakenPercent,hits};}
    void consumeTacticMarkHit(unsigned target){
        if(markedOpponent&&markedOpponent->target==target&&markedOpponent->remainingHits&&--markedOpponent->remainingHits==0)
            markedOpponent.reset();
    }
    void clearTacticMarkFor(unsigned actor){if(markedOpponent&&markedOpponent->target==actor)markedOpponent.reset();}
    uint64_t storedNormalAttackDamage() const {return storedNormalDamage;}
    uint64_t takeStoredNormalDamage(){const auto value=storedNormalDamage;storedNormalDamage=0;return value;}
    void storeNormalDamage(uint64_t baseDamage){storedNormalDamage=baseDamage;}
    std::optional<ElementalAttackMemory> storedTacticMemory() const {return storedTactic;}
    std::optional<ElementalAttackMemory> takeStoredTactic(){auto value=storedTactic;storedTactic.reset();return value;}
    void storeTactic(ElementalAttackMemory memory){storedTactic=memory;}
    static constexpr uint8_t maxIntimidateStacks = 3;
    uint8_t intimidate() const { return intimidateStacks; }
    void applyIntimidate(uint8_t stacks, uint8_t cap = maxIntimidateStacks) {
        const uint8_t limit = cap < maxIntimidateStacks ? cap : maxIntimidateStacks;
        const unsigned next = unsigned(intimidateStacks) + unsigned(stacks);
        intimidateStacks = uint8_t(next < limit ? next : limit);
    }
    void clearIntimidate() { intimidateStacks = 0; }
    static constexpr uint8_t maxSharpArrowStacks = 3;
    uint8_t sharpArrows() const { return sharpArrowStacks; }
    void addSharpArrows(uint8_t stacks, uint8_t cap = maxSharpArrowStacks) {
        const uint8_t limit = cap < maxSharpArrowStacks ? cap : maxSharpArrowStacks;
        const unsigned next = unsigned(sharpArrowStacks) + unsigned(stacks);
        sharpArrowStacks = uint8_t(next < limit ? next : limit);
    }
    void clearSharpArrows() { sharpArrowStacks = 0; }
    unsigned zhongyongAttackBoostPercent() const { return zhongyongAttackBoost; }
    void setZhongyongAttackBoost(unsigned percent) { zhongyongAttackBoost = percent; }
    unsigned consumeZhongyongAttackBoost() {
        const auto value = zhongyongAttackBoost;
        zhongyongAttackBoost = 0;
        return value;
    }
    bool sealed() const {return seal.has_value();}
    bool canBeSealed() const {return !seal&&!waitingForRecoveryAction;}
    void applySeal(bool sourceIsAlly,unsigned sourceAction,unsigned alliedActions);
    void advanceSeal(bool ownAction,bool actorIsAlly,unsigned action);
private:
    struct AttackBoost {
        unsigned percent=0, remainingAttacks=0;
        std::optional<unsigned> appliedTo;
    };
    struct Seal {
        bool sourceIsAlly;
        unsigned sourceAction,alliedActionsRemaining;
    };
    std::vector<uint16_t> activeTraits;
    bool bossEffects=false;
    std::map<std::tuple<uint16_t,TraitEvent,TraitEffectKind>,TraitEffectState> activationsByEffect;
    uint8_t nextHealthRecoveryReduction=0;
    AttackBoost attackBoost;
    std::optional<TacticMark> markedOpponent;
    std::optional<ElementalAttackMemory> storedTactic;
    uint64_t storedNormalDamage=0;
    uint8_t intimidateStacks = 0;
    uint8_t sharpArrowStacks = 0;
    unsigned zhongyongAttackBoost = 0;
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
// CombatRules::damage. Empty values keep the original arithmetic, and
// a battle without configured traits never produces them.
struct DamageModifiers {
    uint8_t defensePiercePercent=0; // applied to the raw defense before other modifiers
    uint8_t cappedPiercePercent=0, pierceAttackCapPercent=0;
    uint8_t criticalPiercePercent=0, criticalChancePoints=0;
    int32_t criticalDamagePercent=0;
    unsigned physicalDefensePercent=0;
    bool chargedSniperShot = false;
    uint64_t flatAttackBonus = 0;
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
    bool isSpecial=false;
    bool isQimouFollowUp = false;
    uint64_t flatPowerBonus = 0;
};
struct ActionChainRecoveryResult {
    uint64_t healHp=0;
    uint64_t healMp=0;
};

struct SplashStrike {
    unsigned target;
    unsigned powerPercent;
};
struct NormalAttackEffects {
    uint64_t lifesteal=0;
    bool attemptPoison=false;
    uint16_t poisonTraitId=0;
    std::vector<uint16_t> triggeredTraits;
    std::vector<DerivedAction> actions;
    std::vector<SplashStrike> splashes;
};

struct DamageSettlementDetail {
    uint64_t finalAmount=0;
    uint64_t baseAmount=0;
    uint64_t traitBonusAmount=0;
    bool traitSplit=false;
    std::vector<uint16_t> triggeredEnemyTraits;
};

struct RecoveryBoostDetail {
    uint64_t amount=0;
    uint64_t baseBeforeTraits=0;
    uint8_t woundReduction=0;
    bool boostedByTrait=false;
};

namespace combat_traits {
// Emits free strikes for every configured unit after the opening finishes.
void battleStart(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned elapsed,
                 unsigned serial, std::vector<DerivedAction>& strikes,
                 std::vector<std::pair<unsigned, unsigned>>* openingIntimidations = nullptr);
// The holder's attack resolves: applies guard substitution on the defender
// side and returns the defender to strike, merging the holder's per-strike
// modifiers into the given settlement context.
unsigned resolveAttack(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned attacker,
                       unsigned defender, unsigned elapsed, DamageModifiers& modifiers,
                       std::optional<uint16_t>* guardTraitOut = nullptr, bool activeAttack = true,
                       uint64_t attackerDefense = 0, uint64_t attackerSpeed = 0);
unsigned resolveSingleTacticGuard(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                  unsigned caster, unsigned defender, unsigned elapsed,
                                  std::optional<uint16_t>* guardTraitOut = nullptr);
void onGuardSurvived(CombatSetup& state, const CombatCatalog& catalog, unsigned guardian);
void directDamageCounter(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned defender,
                         unsigned attacker, uint64_t lost, unsigned elapsed, unsigned serial,
                         std::vector<DerivedAction>& strikes);
unsigned adjustAtbDrain(const CombatSetup& state, const CombatCatalog& catalog, unsigned target, unsigned points);
bool retryAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed);
void sealOnNormalHit(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                     unsigned attacker,unsigned defender,unsigned elapsed,unsigned action);
void applyIntimidateOnNormalHit(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                unsigned attacker, unsigned defender, unsigned elapsed);
void advanceTraitSeals(CombatSetup& state,unsigned actor,unsigned action);
unsigned physicalDefenseBonus(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed);
uint64_t settleDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount,
                      DamageSettlementDetail* detail=nullptr,uint64_t shadowInitialAmount=0);
uint64_t protectFromLethalDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                 unsigned defender,unsigned elapsed,uint64_t amount,
                                 uint16_t* triggeredTraitOut=nullptr);
bool willDetonateIntimidate(const CombatSetup& state, const CombatCatalog& catalog, unsigned attacker,
                            unsigned defender);
uint64_t bonusAfterNormalAttack(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                unsigned attacker, unsigned defender, uint64_t totalStrength, unsigned elapsed);
bool executeAfterNormalAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned defender,uint64_t totalStrength,unsigned elapsed);
void repeatOffensiveTactic(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                           unsigned caster,unsigned tactic,std::optional<unsigned> target,unsigned elapsed,
                           unsigned sourceAction,std::vector<DerivedAction>& actions,
                           uint16_t* triggeredTraitOut=nullptr);
// The holder's attack applied actual HP loss; emits lifesteal and follow-up strikes.
NormalAttackEffects attackLanded(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random,
                                 unsigned attacker, unsigned defender, uint64_t lost, StrikeOrigin origin,
                                 unsigned elapsed, unsigned serial, bool critical = false, bool chargedSniper = false);
// The defender was hit and the damage applied; emits counters and trait reflection.
void attackReceived(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,StrikeOrigin origin,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedAction>& strikes,
                    std::vector<uint16_t>* triggeredTraitsOut=nullptr);
// A heal cast by the holder is being applied; boosts spell and item healing.
void recoveryBoost(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   const RecoveryContext& recovery,unsigned elapsed,uint64_t& amount,
                   RecoveryBoostDetail* detail=nullptr);
void healthRecoveryCompleted(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                             const RecoveryContext& recovery,unsigned elapsed,uint64_t restored);
unsigned tacticMpCost(const CombatSetup& state,const CombatCatalog& catalog,unsigned caster,unsigned cost);
uint64_t itemAttackPower(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned elapsed,uint64_t base,uint64_t intelligence);
bool markOffensiveTarget(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned target,unsigned elapsed);
void expireTacticMarks(CombatSetup& state,unsigned actor);
uint64_t finishElementalTactic(CombatSetup& state,const CombatCatalog& catalog,unsigned caster,
                              unsigned element,uint64_t baseDamage);
std::optional<ElementalAttackMemory> finishNormalAttack(CombatSetup& state,const CombatCatalog& catalog,
                                                       unsigned attacker,uint64_t baseDamage);
// The holder defeated an enemy; returns ATB points refunded to the killer.
unsigned enemyDown(CombatSetup& state, const CombatCatalog& catalog, CombatRandom& random, unsigned killer,
                   unsigned elapsed, std::vector<unsigned>* intimidatedTargets = nullptr);
// The holder's action fully completed; emits end-of-action strikes.
uint64_t actionEnd(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   unsigned actor,unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes,
                   std::vector<uint16_t>* triggeredTraitsOut=nullptr);
// Evaluates Qimou follow-up after an active normal attack or non-healing skill succeeds.
// Returns HP cost deducted when triggered, or 0 when not triggered.
uint64_t qimouFollowUp(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                       unsigned actor,std::optional<unsigned> skill,bool isSpecial,
                       std::optional<unsigned> target,bool hasEligibleTarget,unsigned elapsed,
                       unsigned serial,std::vector<DerivedAction>& strikes);
// Settles Kuanggu (ActionChainRecovery) once an active action chain fully ends.
ActionChainRecoveryResult actionChainRecovery(CombatSetup& state,const CombatCatalog& catalog,
                                              CombatRandom& random,unsigned actor,uint64_t totalDirectDamage,
                                              unsigned elapsed);
void adjustOpeningAtb(CombatSetup& state,const CombatCatalog& catalog);
unsigned shortenedAilmentDuration(const CombatSetup& state,const CombatCatalog& catalog,
                                  unsigned defender,unsigned turns);
std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                            unsigned attacker,unsigned elapsed,const std::vector<unsigned>& eligible);
}
}
