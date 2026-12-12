#pragma once
#include "tt/characters/party_roster.hpp"
#include <optional>
#include <set>

namespace tt {
enum class SceneActorKind { Character, Npc };
enum class SceneActorLifetime { Layout, Transient };
enum class SceneActorVisibility { Visible, Hidden, Blink };
enum class SceneActorSource { Party, Map, Story };
// The cardinal facings in walking order. No heading is represented by std::nullopt.
enum class ActorFacing : uint8_t { North = 0, South = 1, West = 2, East = 3 };
// Pose numbers identify stable scene placements. A sprite bank can map a gait
// phase to any frame independently of that pose numbering.
inline constexpr unsigned sceneGaitPoseCount = 4;
inline constexpr uint8_t sceneJumpPose = 16;
inline unsigned facingIndex(ActorFacing facing) { return unsigned(facing); }
inline std::optional<ActorFacing> facingFromIndex(unsigned value) {
    if(value > 3) return std::nullopt;
    return ActorFacing(value);
}
inline ActorFacing oppositeFacing(ActorFacing facing) {
    switch(facing) {
    case ActorFacing::North: return ActorFacing::South;
    case ActorFacing::South: return ActorFacing::North;
    case ActorFacing::West: return ActorFacing::East;
    case ActorFacing::East: return ActorFacing::West;
    default: return ActorFacing::North;
    }
}
struct SceneActorReference {
    SceneActorKind kind = SceneActorKind::Character;
    unsigned id = 0;
    static SceneActorReference character(CharacterId id) { return { SceneActorKind::Character, id }; }
    static SceneActorReference npc(unsigned identity) { return { SceneActorKind::Npc, identity }; }
};
struct ScenePosition {
    int x = 0, y = 0;
    ActorFacing facing = ActorFacing::North; // the sprite facing
    uint8_t frame = 0;                       // the gait frame inside the facing
    bool jump = false;                       // the jump pose
    std::optional<ActorFacing> heading;      // the movement heading; empty keeps the facing
    std::string conversation;
    std::optional<uint32_t> gaitPhase{};
    // The compiled sprite frame of the authored facing.
    uint8_t pose() const { return jump ? sceneJumpPose : uint8_t(unsigned(facing) * sceneGaitPoseCount + frame); }
    void animateGait(uint32_t phase) {
        gaitPhase = phase;
        frame = uint8_t(phase % sceneGaitPoseCount);
        jump = false;
    }
    // Decode a compiled sprite frame into its facing and gait frame.
    void setPose(uint8_t value) {
        gaitPhase.reset();
        if(value >= sceneJumpPose) {
            jump = true;
            return;
        }
        jump = false;
        facing = ActorFacing(value / sceneGaitPoseCount);
        frame = uint8_t(value % sceneGaitPoseCount);
    }
};
struct SceneActor {
    std::string name;
    SceneActorReference reference;
    ScenePosition position;
    SceneActorLifetime lifetime = SceneActorLifetime::Layout;
    SceneActorSource source = SceneActorSource::Story;
    std::string role{}, layout{};
    bool followsParty = false;
    SceneActorVisibility visibility = SceneActorVisibility::Visible;
};
struct SceneActorSnapshot {
    // Declaration order controls drawing precedence; it is never an identity.
    std::vector<SceneActor> actors;
};

// Active geometry belongs exclusively to named scene instances. The roster
// owns membership and statistics; it does not contain another copy of geometry.
class SceneActors {
public:
    explicit SceneActors(const CharacterCatalog& catalog);
    const SceneActorSnapshot& snapshot() const { return state; }
    uint64_t generation() const { return revision; }
    bool contains(const std::string& name) const;
    const SceneActor& actor(const std::string& name) const;
    std::optional<std::string> forRole(SceneActorSource source, const std::string& role) const;
    unsigned renderActorId(const std::string& name) const;

    void restore(SceneActorSnapshot candidate);
    void place(SceneActor actor);
    void erase(const std::string& name);
    void setPosition(const std::string& name, ScenePosition position);
    void applyPositions(const std::vector<std::pair<std::string, ScenePosition>>& updates);
    void remove(SceneActorSource source, const std::string& name);
    void clear();
    Json encode() const;
    void decode(const Json& document);

private:
    std::shared_ptr<const CharacterCatalog> catalog;
    SceneActorSnapshot state;
    uint64_t revision = 0;
    void validateActor(const SceneActor& actor) const;
    void validate(const SceneActorSnapshot& candidate) const;
};

struct SceneCastBackup {
    std::vector<SceneActor> actors;
    // Names retain drawing precedence; only displaced actors retain geometry.
    std::vector<std::string> drawOrder;
};
// Restore a displaced cast atomically, removing the staged names first and
// reinstating the retained drawing precedence.
void restoreSceneCast(SceneActors& actors, const SceneCastBackup& backup, const std::set<std::string>& cast);
}
