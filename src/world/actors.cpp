#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::string WorldSession::formationRole(size_t seat) const { return story.partyRoles().at(seat); }

const SceneActor& WorldSession::actorForRole(const std::string& role) const {
    const auto name = instances.forRole(SceneActorSource::Party, role);
    if(!name)
        throw std::runtime_error("Scene role is unavailable: " + role + " at " + storyRuntime.node + " (" +
                                 storyRuntime.lastOperation + ")");
    return instances.actor(*name);
}

std::optional<std::string> WorldSession::actorForScriptRole(const std::string& role) const {
    if(isPartyRole(role)) return instances.forRole(SceneActorSource::Party, role);
    if(instances.contains(role) && instances.actor(role).source == SceneActorSource::Story) return role;
    if(const auto storyActor = instances.forRole(SceneActorSource::Story, role)) return storyActor;
    if(const auto mapActor = instances.forRole(SceneActorSource::Map, role)) return mapActor;
    return std::nullopt;
}

bool WorldSession::isPartyRole(const std::string& role) const { return story.isPartyRole(role); }
const SceneActor& WorldSession::leader() const { return actorForRole(formationRole(0)); }

// Walking party always comes from the formal party roster; story actors never
// impersonate the leader or borrow party slots.
std::vector<std::string> WorldSession::walkingParty() const {
    std::vector<std::string> party;
    party.push_back(leader().name);
    for(const auto& name : partyInstances())
        if(name != party.front()) party.push_back(name);
    return party;
}

const std::vector<uint8_t>& WorldSession::presentationMask() const {
    const auto& source = instances.snapshot().actors;
    const auto leaderRole = formationRole(0);
    const auto stagedNpcRole = [&](const std::string& role) {
        if(role.empty()) return false;
        return std::any_of(source.begin(), source.end(), [&](const SceneActor& actor) {
            return actor.source == SceneActorSource::Story && actor.reference.kind == SceneActorKind::Npc &&
                   actor.role == role;
        });
    };
    const auto stagedPosition = [&](int x, int y) {
        return std::any_of(source.begin(), source.end(), [&](const SceneActor& actor) {
            return actor.source == SceneActorSource::Story && actor.position.x == x && actor.position.y == y;
        });
    };
    presentationMaskBuffer.resize(source.size());
    for(size_t index = 0; index < source.size(); ++index) {
        const auto& actor = source[index];
        bool hidden = false;
        if(actor.source == SceneActorSource::Party) {
            hidden = storyStage.partyHidden || actor.role != leaderRole;
        } else if(actor.source == SceneActorSource::Story) {
            hidden = storyStage.hiddenStoryActors.count(actor.name) != 0;
        } else if(actor.source == SceneActorSource::Map && actor.reference.kind == SceneActorKind::Npc) {
            hidden = stagedNpcRole(actor.role) || stagedPosition(actor.position.x, actor.position.y);
        }
        presentationMaskBuffer[index] = hidden ? 0 : 1;
    }
    return presentationMaskBuffer;
}

std::vector<std::string> WorldSession::partyInstances() const {
    std::vector<std::string> result;
    for(const auto& actor : instances.snapshot().actors)
        if(actor.source == SceneActorSource::Party && actor.followsParty) result.push_back(actor.name);
    return result;
}

void WorldSession::synchronizeFormation(const PartySnapshot& party, SceneActors& scene, ScenePosition insertedOrigin,
                                        bool useInsertedOrigin) const {
    // Map occupied formation slots densely onto scene party roles so an empty
    // slot 0 naturally promotes the first non-empty active member to leader.
    PartyFormation dense(party.formation.size(), 0);
    size_t write = 0;
    for(size_t seat = 0; seat < party.formation.size(); ++seat)
        if(party.formation[seat]) dense[write++] = party.formation[seat];
    std::map<std::string, size_t> seats;
    for(size_t seat = 0; seat < dense.size(); ++seat) seats.emplace(formationRole(seat), seat);
    ScenePosition origin;
    if(useInsertedOrigin)
        origin = insertedOrigin;
    else if(const auto name = scene.forRole(SceneActorSource::Party, formationRole(0)))
        origin = scene.actor(*name).position;
    const auto& following = story.followingRoles();
    const auto make = [&](size_t seat, ScenePosition position) {
        const auto id = dense[seat];
        const auto role = formationRole(seat);
        SceneActor actor{ "party/" + std::to_string(id), SceneActorReference::character(id), std::move(position),
                          SceneActorLifetime::Layout, SceneActorSource::Party };
        actor.role = role;
        actor.followsParty = std::find(following.begin(), following.end(), role) != following.end();
        actor.visibility = SceneActorVisibility::Visible;
        return actor;
    };
    SceneActorSnapshot candidate;
    for(const auto& actor : scene.snapshot().actors) {
        if(actor.source != SceneActorSource::Party) {
            candidate.actors.push_back(actor);
            continue;
        }
        const auto found = seats.find(actor.role);
        if(found != seats.end() && dense[found->second])
            candidate.actors.push_back(make(found->second, actor.position));
    }
    for(size_t seat = 0; seat < dense.size(); ++seat)
        if(dense[seat] && !scene.forRole(SceneActorSource::Party, formationRole(seat)))
            candidate.actors.push_back(make(seat, origin));
    scene.restore(std::move(candidate));
}

void WorldSession::clearStoryStageFrom(SceneActors& candidate) const {
    auto snapshot = candidate.snapshot();
    const auto before = snapshot.actors.size();
    snapshot.actors.erase(
        std::remove_if(snapshot.actors.begin(), snapshot.actors.end(),
                       [](const SceneActor& actor) { return actor.source == SceneActorSource::Story; }),
        snapshot.actors.end());
    if(snapshot.actors.size() != before) candidate.restore(std::move(snapshot));
}

void WorldSession::clearStoryStage() {
    auto candidate = instances;
    clearStoryStageFrom(candidate);
    instances = std::move(candidate);
    storyStage.clearCast();
}

void WorldSession::rebuildPartyActors(std::optional<ScenePosition> anchor) {
    auto candidate = instances;
    synchronizeFormation(roster.snapshot(), candidate);
    if(anchor) {
        auto target = *anchor;
        target.conversation.clear();
        const auto leaderRole = formationRole(0);
        std::vector<std::pair<std::string, ScenePosition>> placements;
        for(const auto& actor : candidate.snapshot().actors)
            if(actor.source == SceneActorSource::Party && (actor.role == leaderRole || actor.followsParty))
                placements.emplace_back(actor.name, target);
        candidate.applyPositions(placements);
    }
    instances = std::move(candidate);
}

void WorldSession::endStoryStage(const std::string& anchorActor) {
    std::optional<ScenePosition> anchor;
    if(!anchorActor.empty()) {
        if(const auto resolved = actorForScriptRole(anchorActor)) anchor = instances.actor(*resolved).position;
    }
    clearStoryStage();
    rebuildPartyActors(std::move(anchor));
}

void WorldSession::recruitForEvent(CharacterId id, bool inheritLeader) {
    // NG+: nobody joins or leaves the party.
    if(playthroughValue >= 2) return;
    auto party = roster;
    if(party.recruit(id) == RecruitmentResult::PartyFull)
        throw std::runtime_error("Recruitment exceeds formal party capacity");
    publishPartyRoster(std::move(party), inheritLeader ? leader().position : ScenePosition{}, true);
}
} // namespace tt
