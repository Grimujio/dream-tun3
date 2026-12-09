#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace tt {
struct Content;

enum class StoryOp : uint8_t {
    ActorReaction,
    ActorState,
    AssembleFormation,
    AwaitCamera,
    Battle,
    BuildingCommand,
    Cancel,
    CastActors,
    ClearProgress,
    CommitScene,
    Condition,
    BranchChoice,
    BranchFacing,
    BranchFlagCount,
    Credits,
    End,
    EndingCard,
    FadeFromWhite,
    FadeIn,
    FadeOut,
    FadeSettings,
    FadeWhite,
    FallingEffect,
    FieldWave,
    Flash,
    FullScreenMessage,
    GrantItem,
    GridWalkAnimation,
    IncrementConversation,
    IncrementVariable,
    InnRestore,
    Invalid,
    Jump,
    Label,
    Message,
    MoveActors,
    MoveRoles,
    Music,
    PalettePulse,
    PanCamera,
    PixelWalkAnimation,
    PositionActor,
    PrepareScene,
    Reaction,
    RecruitCharacter,
    ReleaseActors,
    ReleaseCast,
    RememberFormation,
    RemoveActor,
    RequestMapMusic,
    RestoreFormation,
    RestoreHealth,
    RestoreParty,
    Reward,
    SceneObject,
    SceneSequence,
    ScreenOverlay,
    SelectPartyTactic,
    SetConversation,
    SetFormation,
    SetHiddenParty,
    SetNpcVisibility,
    SetPose,
    SetProgress,
    SetVariable,
    SetWalkSpeed,
    Shop,
    Sound,
    StageRoles,
    StepActor,
    TogglePalettePulse,
    ToggleProgress,
    ToggleScreenOverlay,
    Treasure,
    Unsupported,
    Wait,
    WalkLeader
};

enum class StoryExecutor : uint8_t { Control, Event, Scene };
const char* storyOperationName(StoryOp op);
StoryExecutor storyOperationExecutor(StoryOp op);

struct ConditionExpr;
using Condition = std::shared_ptr<const ConditionExpr>;
Condition decodeCondition(const Json& value, const std::string& location);

struct ConstantCondition {
    bool value = false;
};
struct StateCondition {
    std::string name;
    std::optional<unsigned> equals;
    std::optional<unsigned> atLeast;
};
struct ItemCondition {
    unsigned id = 0;
    unsigned atLeast = 0;
};
struct FlagCondition {
    std::string flag;
};
struct BuildingCondition {
    std::string building;
    std::string part;
    std::string state;
};
struct NotCondition {
    Condition child;
};
struct AllCondition {
    std::vector<Condition> children;
};
struct AnyCondition {
    std::vector<Condition> children;
};
struct PartyCondition {
    unsigned character = 0;
    bool activeOnly = false;
};

struct ConditionExpr {
    using Value = std::variant<ConstantCondition, StateCondition, ItemCondition, FlagCondition, BuildingCondition,
                               NotCondition, AllCondition, AnyCondition, PartyCondition>;
    Value value;
};

struct StoryActorReference {
    enum class Kind : uint8_t { Character, Npc };
    Kind kind = Kind::Character;
    unsigned id = 0;
};

struct StoryPlacement {
    std::string actor;
    StoryActorReference reference;
    int x = 0, y = 0;
    uint8_t pose = 0;
    std::string role;
    std::string layout;
    std::string conversation;
    bool followsParty = false;
};

struct StoryActorTarget {
    std::string actor;
    bool layoutLifetime = false;
    std::optional<StoryActorReference> reference;
    std::optional<std::array<int, 2>> position;
    std::optional<uint8_t> pose;
};

struct StoryMotionTarget {
    std::string actor;
    int x = 0, y = 0;
    uint8_t pose = 0;
};

struct StoryParticipant {
    Condition when;
    std::optional<StoryPlacement> placement;
    std::optional<StoryMotionTarget> movement;
};

struct StoryReward {
    enum class Kind : uint8_t { Item, Tactic, Cash, Key };
    Kind kind = Kind::Item;
    unsigned id = 0;
    unsigned amount = 0;
};

enum class StoryBattleKind : uint8_t { MapEncounter, Formation };

struct StoryOperation {
    StoryOp op = StoryOp::End;
    std::string next;
    std::string yes, no, success, failure;
    std::string dialogue, key, group, stage, building, part, action, actor, direction, effect, policy, mode;
    std::string object, shop, reason, space;
    unsigned value = 0, x = 0, y = 0, speed = 0, phase = 0, map = 0, visual = 0, mask = 0, rate = 0, sound = 0;
    uint8_t pose = 0;
    bool enabled = false, visible = false, await = false, asynchronous = false, frozen = false;
    bool followFormation = false, inheritLeader = false, choice = false, freezeGridAnimation = false;
    bool partyFollowers = false, battleBackup = false, fromBackup = false;
    std::vector<unsigned> members, retain, followerIds;
    std::vector<std::string> flags, roles, actors, visibleActors, disabledAnimation, alternateAnimation;
    std::array<std::string, 4> facingTargets{};
    std::map<unsigned, std::string> countedTargets;
    Condition when;
    StoryReward reward;
    std::vector<StoryPlacement> placements;
    std::vector<StoryActorTarget> actorTargets;
    std::vector<StoryMotionTarget> motions;
    std::vector<StoryParticipant> participants;
    std::optional<std::string> battleVictory, battleDefeat;
    StoryBattleKind battleKind = StoryBattleKind::MapEncounter;
    uint16_t battleId = 0;
};

struct ControlInstruction {
    StoryOperation operation;
};
struct EventInstruction {
    StoryOperation operation;
};
struct SceneInstruction {
    StoryOperation operation;
};
using StoryInstruction = std::variant<ControlInstruction, EventInstruction, SceneInstruction>;

struct StoryDialogueToken {
    enum class Kind : uint8_t { Glyph, Newline, Speed, InkToggle };
    Kind kind = Kind::Glyph;
    int value = 0;
};

enum class DialogueEndAction : uint8_t { Close, NextSegment, Choice, TriggerEvent };

struct StoryDialogueSegment {
    std::optional<std::string> speaker;
    DialogueEndAction endAction = DialogueEndAction::Close;
    unsigned endEvent = 0;
    std::vector<StoryDialogueToken> tokens;
};

struct StoryDialogueVariant {
    enum class Mode : uint8_t { Insert, Replace };
    Condition when;
    Mode mode = Mode::Insert;
    unsigned before = 0;
    std::vector<StoryDialogueSegment> segments;
};

struct StoryContinuationTarget {
    std::optional<std::string> node;
    std::map<unsigned, std::string> regions;
    std::string resolve(unsigned region) const;
};

struct StoryDialogueContinuation {
    std::optional<StoryContinuationTarget> next, yes, no;
};

struct StoryDialogue {
    std::vector<StoryDialogueSegment> segments;
    std::vector<StoryDialogueVariant> variants;
    std::optional<StoryDialogueContinuation> continuation;
};

struct NpcDialogueGroup {
    std::vector<std::string> order;
    std::map<std::string, StoryDialogue> profiles;
};

struct NpcSceneActor {
    std::string name;
    unsigned graphic = 0;
    int x = 0, y = 0;
    uint8_t facing = 0;
    uint8_t frame = 0;
    bool specialPose = false;
    std::optional<uint8_t> heading;
    std::string conversation;
    bool visible = false;
    std::string layout;
    std::string role;
    std::optional<std::array<int, 4>> roaming;
};

struct CampaignTrigger {
    std::string name;
    std::string on;
    uint16_t map = 0;
    std::optional<std::array<int, 2>> at;
    Condition when;
    bool once = true;
    std::string entry;
    unsigned order = 0;
};

struct StoryStart {
    uint16_t map = 0;
    uint16_t visual = 0;
    unsigned event = 0;
    uint32_t gold = 0;
    std::vector<unsigned> members;
    std::vector<std::string> visibleObjects;
};

class StoryCatalog {
public:
    explicit StoryCatalog(const Content& content);

    const StoryInstruction& node(const std::string& name) const;
    const StoryInstruction* findNode(const std::string& name) const;
    std::string nextNode(const std::string& name) const;
    const std::string* entrance(uint16_t region, unsigned event) const;
    std::optional<std::pair<uint16_t, unsigned>> entranceByNode(const std::string& name) const;
    uint16_t mapRegion(uint16_t map) const;
    unsigned mapMusic(uint16_t map) const;
    const StoryStart& start() const { return startValue; }
    const std::string& systemBattleNode() const { return systemBattle; }
    const std::vector<uint8_t>& fallingEffectDelays() const { return fallingDelays; }

    const StoryDialogue& dialogue(const std::string& id) const;
    const NpcDialogueGroup& npcDialogueGroup(const std::string& id) const;
    const std::vector<NpcSceneActor>& npcActors(uint16_t map) const;
    const std::vector<std::string>& partyRoles() const { return partyRoleNames; }
    const std::vector<std::string>& roles() const { return roleNames; }
    const std::vector<std::string>& followingRoles() const { return followingRoleNames; }
    const std::map<std::string, std::string>& roleLayouts() const { return layouts; }
    const std::vector<unsigned>& retainedPartyMembers() const { return retainedMembers; }
    const std::map<std::string, unsigned>& initialCampaignState() const { return campaignState; }
    const std::vector<CampaignTrigger>& campaignTriggers() const { return triggers; }
    const std::vector<std::string>& progressFlags() const { return mapFlags; }
    std::optional<uint16_t> progressFlagId(const std::string& flag) const;

    bool isPartyRole(const std::string& role) const;
    bool followsParty(const std::string& role) const;
    bool isRole(const std::string& role) const;
    std::string roleLayout(const std::string& role) const;

private:
    std::map<std::string, StoryInstruction> nodes;
    std::map<uint16_t, std::map<unsigned, std::string>> entries;
    std::multimap<std::string, std::pair<uint16_t, unsigned>> reverseEntries;
    std::map<uint16_t, uint16_t> regions;
    std::map<uint16_t, unsigned> music;
    std::map<std::string, StoryDialogue> dialogues;
    std::map<std::string, NpcDialogueGroup> npcGroups;
    std::map<uint16_t, std::vector<NpcSceneActor>> npcMaps;
    std::vector<std::string> partyRoleNames, roleNames, followingRoleNames;
    std::map<std::string, std::string> layouts;
    std::vector<unsigned> retainedMembers;
    std::map<std::string, unsigned> campaignState;
    std::vector<CampaignTrigger> triggers;
    std::vector<std::string> mapFlags;
    std::map<std::string, uint16_t> mapFlagIds;
    std::vector<uint8_t> fallingDelays;
    StoryStart startValue;
    std::string systemBattle;
};
} // namespace tt
