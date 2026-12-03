#pragma once
#include "tt/characters/party_roster.hpp"
#include <optional>

namespace tt {
enum class SceneActorKind {Character,Npc};
enum class SceneActorLifetime {Layout,Transient};
enum class SceneActorVisibility {Visible,Hidden,Blink};
enum class SceneActorSource {Party,Map,Story};
struct SceneActorReference {
    SceneActorKind kind=SceneActorKind::Character;
    unsigned id=0;
    static SceneActorReference character(CharacterId id){return {SceneActorKind::Character,id};}
    static SceneActorReference npc(unsigned identity){return {SceneActorKind::Npc,identity};}
};
struct ScenePosition {
    int x=0,y=0;
    uint8_t pose=0,direction=255;
    std::string conversation;
};
struct SceneActor {
    std::string name;
    SceneActorReference reference;
    ScenePosition position;
    SceneActorLifetime lifetime=SceneActorLifetime::Layout;
    SceneActorSource source=SceneActorSource::Story;
    std::string role{},layout{};
    bool followsParty=false;
    SceneActorVisibility visibility=SceneActorVisibility::Visible;
};
struct SceneActorSnapshot {
    // Declaration order controls drawing precedence; it is never an identity.
    std::vector<SceneActor> actors;
};

// Active geometry belongs exclusively to named scene instances. The roster
// owns membership and statistics; it does not contain another copy of geometry.
class SceneActors {
public:
    explicit SceneActors(const OriginalCharacterCatalog& catalog);
    const SceneActorSnapshot& snapshot() const {return state;}
    uint64_t generation() const {return revision;}
    bool contains(const std::string& name) const;
    const SceneActor& actor(const std::string& name) const;
    std::optional<std::string> forRole(SceneActorSource source,const std::string& role) const;
    unsigned renderActorId(const std::string& name) const;

    void restore(SceneActorSnapshot candidate);
    void place(SceneActor actor);
    void erase(const std::string& name);
    void setPosition(const std::string& name,ScenePosition position);
    void applyPositions(const std::vector<std::pair<std::string,ScenePosition>>& updates);
    void remove(SceneActorSource source,const std::string& name);
    void clear();
    Json encode() const;
    void decode(const Json& document);
private:
    std::shared_ptr<const OriginalCharacterCatalog> catalog;
    SceneActorSnapshot state;
    uint64_t revision=0;
    void validateActor(const SceneActor& actor) const;
    void validate(const SceneActorSnapshot& candidate) const;
};
}
