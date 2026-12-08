#pragma once
#include "tt/render/battle_view.hpp"
#include "tt/inventory/inventory.hpp"
#include "tt/battle/battle_menu.hpp"

#include <optional>
#include <variant>
#include <vector>

namespace tt {
struct HealingSettlementEvent {
    unsigned caster=8,target=0;
    RecoverySource source=RecoverySource::None;
    uint64_t baseAmount=0,bonusRestored=0;
};
struct AttackSettlementEvent {
    unsigned actor=8,originalTarget=8,actualTarget=8;
    bool guarded=false,hit=false,critical=false,retriedAfterMiss=false,criticalPierceTriggered=false;
    uint64_t baseDamage=0,traitBonusDamage=0;
    unsigned traitBonusElement=0;
    bool weaknessHit=false,executed=false,targetDefeated=false;
    std::vector<unsigned> splashTargets{};
};
struct SkillSettlementEvent {
    struct TargetResult {
        unsigned target=0;
        uint64_t baseDamage=0,traitBonusDamage=0;
        bool weaknessHit=false;
    };
    unsigned actor=8,skill=0;
    bool fromItem=false;
    unsigned element=0;
    std::optional<unsigned> markedTarget;
    std::vector<TargetResult> targets;
};
struct EnemyTraitTriggerEvent {
    unsigned combatant=8;
    uint16_t traitId=0;
};
using BattleSettlementEvent=std::variant<HealingSettlementEvent,AttackSettlementEvent,SkillSettlementEvent,EnemyTraitTriggerEvent>;
enum class BattlePhase {Inactive,Opening,Running,Victory,Defeat,Escaped,Finished};
enum class BattleActionStage {
    Idle,AttackWindup,AttackNotice,Leap,StartSwing,SwingSound,SwingHit,SwingEnd,Recoil,EnemyStrike,
    CastWindup,CastNotice,CastApproach,CastImpact,EnemyCast,CastEffects,
    Retreat,Effects,Wait,EscapeWindup,EscapeNotice,EscapeRoll,PartyDeparture,
    EnemyDepartureNotice,EnemyDeparture,EscapeRecoil,EscapeFailed
};
struct BattleSkillChoice {unsigned id=0,cost=0;};
struct BattleItemChoice {
    InventoryEntryReference entry;
    unsigned id=0,quantity=0;
    TargetPolicy targets;
};
struct BattleCommandOptions {
    std::array<bool,6> enabled{};
    std::vector<BattleSkillChoice> tactics,special;
    std::vector<BattleItemChoice> items;
    bool allows(BattleCommandKind kind) const {return enabled.at(unsigned(kind));}
};
// The original clears these five bytes at battle start, then keeps a separate
// choice for each participant throughout that battle. They are not save data.
struct BattleMenuMemory {
    uint8_t command=0,skill=0,item=0;
    InventoryEntryReference itemEntry;
    std::optional<unsigned> targetSlot;
};
class OriginalBattle {
public:
    OriginalCombatRules rules;
    OriginalBattleView view;
    CombatSetup state;
    CombatRandom random;
    BattlePhase phase=BattlePhase::Inactive,outcome=BattlePhase::Inactive;
    uint64_t goldReward = 0;
    uint64_t xpReward=0;
    unsigned elapsed=0,actionsCompleted=0;
    std::vector<PlaybackRequest> audioRequests;
    BattleActionStage actionStage() const {return currentActionStage;}
    unsigned actionStageFrames() const {return actionFrames;}
    std::vector<LootLine> lootRewards;
    std::array<BattleMenuMemory,4> menuMemory{};
    std::array<uint64_t,4> initialEnemyHp{};
    bool targetMenuInitialized=false;
    uint8_t menuConfirmRepeat=0;
    OriginalBattleCursor menuCursor,enemyCursor;
    OriginalBattleMenuPresentation menuPresentation;
    std::optional<unsigned> preferredTarget(unsigned actor,const TargetPolicy& policy) const;
    bool moveTarget(unsigned actor,unsigned& target,const TargetPolicy& policy,InputActions pressed) const;
    bool canTarget(unsigned actor,unsigned target,const TargetPolicy& policy) const;
    explicit OriginalBattle(const Content& content,BattlePresentationDriver* driver=nullptr);
    void beginPrepared(CombatSetup candidate,CombatRandom clock);
    bool command(const BattleCommand& command,bool deferUntilMenuCloses=false);
    void bindInventory(OriginalInventory& bag){inventory=&bag;}
    bool commandItem(unsigned actor,unsigned target,InventoryEntryReference entry,bool deferUntilMenuCloses=false);
    BattleCommandOptions availableCommands(unsigned actor) const;
    std::optional<BattleItemChoice> itemChoice(unsigned actor,InventoryEntryReference entry) const;
    void finishMenuCommand();
    void refundItems();
    void step(InputActions pressed={});
    std::vector<unsigned> readyAllies() const;
    std::vector<uint32_t> render() const {return view.render(state);}
    const std::vector<BattleSettlementEvent>& settlementEvents() const {return settlementEventLog;}
private:
    BattlePresentationDriver* presentationOverride;
    BattlePresentationDriver& playback(){return presentationOverride?*presentationOverride:view;}
    const BattlePresentationDriver& playback() const {
        if(presentationOverride)return *presentationOverride;
        return view;
    }
    bool reached(BattleCue cue,unsigned actor=0) const{return playback().feedback(cue,state,actor)!=BattleFeedback::Pending;}
    bool canChooseCommand(unsigned actor) const;
    std::optional<unsigned> skillCost(unsigned actor,BattleSkillKind kind,unsigned skill) const;
    bool queueAlly(const BattleCommand& command);
    std::optional<unsigned> selectTarget(unsigned actor,const TargetPolicy& policy,std::optional<unsigned> remembered) const;
    std::vector<unsigned> resolveTargets(unsigned actor,const TargetPolicy& policy,std::optional<unsigned> selected) const;
    BattleActions actions{};
    std::optional<unsigned> active;
    std::optional<BattleCommand> menuCommand;
    AttackScratch scratch;
    OriginalInventory* inventory=nullptr;
    struct PendingSkill {unsigned actor=0,skill=0;std::vector<unsigned> targets;bool fromItem=false,fullRevive=false;};
    std::optional<PendingSkill> pendingSkill;
    struct PendingItem {unsigned identity=0;std::vector<unsigned> targets;};
    std::optional<PendingItem> pendingItem;
    void resolvePendingItem(unsigned actor);
    void presentSkill(unsigned actor,unsigned skill,const std::vector<unsigned>& selected,bool fromItem,bool fullRevive=false);
    void resolvePendingSkill();
    void refundItem(unsigned actor);
    void releaseItem(BattleAction& action);
    bool hasReservedItem(unsigned actor) const;
    void executeItem(unsigned actor,BattleItem& action);
    BattleActionStage currentActionStage=BattleActionStage::Idle;
    unsigned actionFrames=0,lastAttackTarget=8;
    unsigned attackOriginalTarget=8;
    bool attackGuarded=false,attackRetriedAfterMiss=false,playingRetryArrow=false;
    AttackScratch retriedScratch{};
    std::optional<bool> attackPreRolledBonus;
    struct PendingGuardCounter { unsigned guardSlot=8,targetSlot=8; uint64_t amount=0; };
    std::optional<PendingGuardCounter> pendingGuardCounter;
    struct ActionChainTracker {
        bool active=false;
        unsigned actor=8,serial=0;
        uint64_t totalDirectDamage=0;
    } actionChain;
    void settleActionChainRecovery(unsigned actor);
    bool hasQueuedFollowUp(unsigned actor) const;
    bool hasQueuedFollowUpCast(unsigned actor) const;
    bool castFollowUpInPlace=false;
    std::vector<BattleSettlementEvent> settlementEventLog;
    void recordSettlementEvent(BattleSettlementEvent event);
    enum class ResultStage {VictoryNotice,Experience,Rewards,Growth,LevelNotice,LearnedNotice,ReturnPrompt,Fade,EscapeNotice,WalkOff};
    ResultStage resultStage=ResultStage::VictoryNotice;
    unsigned resultTicks=0,resultSlot=0,resultFadeSteps=0;
    uint64_t resultShare=0;
    unsigned resultLootIndex=0;
    std::optional<CharacterGrowth> resultGrowth;
    unsigned resultGrowthLevel=0;
    void beginOutcome(BattlePhase result);
    void enterResultStage(ResultStage stage,unsigned delay);
    void stepOutcome(InputActions pressed);
    void stepResultExit(InputActions pressed);
    void stepGrowthResult();
    void finishOutcome();
    void startPresentation(unsigned actor);
    void enterActionStage(BattleActionStage stage);
    void stepPresentation(unsigned actor);
    void stepAttack(unsigned actor);
    void startAttackMotion(unsigned actor);
    void stepAttackMotion(unsigned actor);
    void prepareAttack(unsigned actor);
    void applyAttackImpact(unsigned actor);
    void resolvePhysicalDamage(const DamageContext& hit,AttackScratch& attack,DamageSettlementDetail* detail=nullptr);
    void applyElementalFollowUp(unsigned attacker,unsigned defender,unsigned element,uint64_t amount,
                                bool* weaknessOut=nullptr,uint64_t* lostOut=nullptr);
    void resolveNormalAttackAftermath(const DamageContext& hit,uint64_t totalStrength,
                                      uint64_t* bonusLostOut=nullptr,bool* executedOut=nullptr);
    void applyDefenseReflection(unsigned attacker,unsigned defender,uint64_t lost);
    uint64_t combatantDefense(unsigned combatant) const;
    void stepCast(unsigned actor);
    void stepActionRecovery(unsigned actor);
    void stepEscape(unsigned actor);
    void completePresentation(unsigned actor);
    bool tryEscape(unsigned actor)const;
    void requestAudio(PlaybackRequest request);
    void execute(unsigned actor);
    void change(const SpellEvent& event,RecoverySource source=RecoverySource::None,unsigned sourceUnit=8,bool showPopup=true);
    void applyAtbRewards();
    void finishAction(unsigned actor);
    void checkOutcome();
    std::vector<unsigned> living(bool allies) const;
    // Derived battle actions: trait effects enqueue strike requests instead of
    // recursing into the attack flow. The queue runs between main actions, so
    // only one action presents at any time; each entry records its originating
    // action serial for cancellation and a depth that blocks further strikes.
    struct PendingDerived {DerivedAction action;std::optional<BattleAction> stashed;};
    std::vector<DerivedAction> derivedActions;
    std::optional<PendingDerived> performing;
    unsigned actionSerial=0,actingSerial=0;
    DamageModifiers actionModifiers{};
    // Kill-triggered ATB advances apply after the acting unit's gauge is
    // completed, so the regular completion cannot overwrite them.
    std::array<unsigned,8> pendingAtbRewards{};
    bool startDerivedAction();
};
}
