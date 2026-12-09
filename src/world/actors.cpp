#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::string WorldSession::formationRole(size_t seat) const { return story.partyRoles().at(seat); }
SceneActorVisibility WorldSession::visibilityForRole(const std::string& role) const {
    const auto state = storyStage.roleVisibility.find(role);
    return state == storyStage.roleVisibility.end() ? SceneActorVisibility::Visible : state->second;
}
const SceneActor& WorldSession::actorForRole(const std::string& role) const {
    const auto name=instances.forRole(SceneActorSource::Party,role);
    if(!name)
        throw std::runtime_error("Scene role is unavailable: " + role + " at " + storyRuntime.node + " (" +
                                 storyRuntime.lastOperation + ")");
    return instances.actor(*name);
}
std::optional<std::string> WorldSession::actorForScriptRole(const std::string& role) const {
    for(const auto& actor:instances.snapshot().actors)
        if(actor.source == SceneActorSource::Story && actor.role == role &&
           storyStage.storyActorNames.count(actor.name))
            return actor.name;
    if(storyStage.castStandsForParty && isPartyRole(role)) return std::nullopt;
    if(const auto mapActor=instances.forRole(SceneActorSource::Map,role))return mapActor;
    return instances.forRole(SceneActorSource::Party,role);
}
bool WorldSession::isPartyRole(const std::string& role) const { return story.isPartyRole(role); }
const SceneActor& WorldSession::leader() const {return actorForRole(formationRole(0));}
// A staged leader stands for the walking party: staged characters in party roles
// follow it, while NPCs staged into a party slot stay where the script put them.
// A staged follower without a staged leader stays at its authored position; it
// must not be mixed into the real party list.
std::vector<std::string> WorldSession::walkingParty() const {
    const auto& actors=instances.snapshot().actors;
    const auto staged = [&](const SceneActor& actor) {
        return actor.source == SceneActorSource::Story && storyStage.storyActorNames.count(actor.name);
    };
    const auto leaderRole = formationRole(0);
    const auto stagedLeader = std::find_if(actors.begin(), actors.end(), [&](const SceneActor& actor) {
        return staged(actor) && actor.role == leaderRole;
    });
    std::vector<std::string> party;
    if(stagedLeader != actors.end()) {
        party.push_back(stagedLeader->name);
        for(const auto& actor : actors)
            if(staged(actor) && actor.followsParty && actor.name != party.front() &&
               actor.reference.kind == SceneActorKind::Character)
                party.push_back(actor.name);
        return party;
    }
    party.push_back(leader().name);
    for(const auto& name : partyInstances())
        if(name != party.front()) party.push_back(name);
    return party;
}
SceneActors WorldSession::actorsForPresentation() const {
    auto scene=instances;
    auto presentation=instances.snapshot();
    const auto& partyRoles = story.partyRoles();
    std::set<std::string> stagedRoles,stagedNpcRoles;
    std::set<CharacterId> stagedCharacters;
    std::set<std::pair<int,int>> stagedPositions;
    for(const auto& actor:presentation.actors){
        if(actor.source==SceneActorSource::Story){
            stagedPositions.emplace(actor.position.x,actor.position.y);
            if(actor.reference.kind==SceneActorKind::Npc&&!actor.role.empty())
                stagedNpcRoles.insert(actor.role);
        }
        if(actor.source != SceneActorSource::Story ||
           std::find(partyRoles.begin(), partyRoles.end(), actor.role) == partyRoles.end())
            continue;
        stagedRoles.insert(actor.role);
        if(actor.reference.kind==SceneActorKind::Character)stagedCharacters.insert(actor.reference.id);
    }
    presentation.actors.erase(std::remove_if(presentation.actors.begin(),presentation.actors.end(),[&](const SceneActor& actor){
        if(actor.source==SceneActorSource::Party)
            return storyStage.castStandsForParty || stagedRoles.count(actor.role) ||
                   stagedCharacters.count(actor.reference.id) || !presentedPartyRoles.count(actor.role);
        if(actor.source==SceneActorSource::Map&&actor.reference.kind==SceneActorKind::Npc&&
           (stagedNpcRoles.count(actor.role)||stagedPositions.count({actor.position.x,actor.position.y})))return true;
        return std::find(partyRoles.begin(), partyRoles.end(), actor.role) != partyRoles.end() &&
               !presentedPartyRoles.count(actor.role);
    }),presentation.actors.end());
    scene.restore(std::move(presentation));
    return scene;
}
std::vector<std::string> WorldSession::partyInstances() const {
    std::vector<std::string> result;
    for(const auto& actor:instances.snapshot().actors)
        if(actor.source==SceneActorSource::Party&&actor.followsParty)result.push_back(actor.name);
    return result;
}
void WorldSession::synchronizeFormation(const PartySnapshot& party,SceneActors& scene,ScenePosition insertedOrigin,bool useInsertedOrigin) const {
    std::map<std::string,size_t> seats;
    for(size_t seat=0;seat<party.formation.size();++seat)seats.emplace(formationRole(seat),seat);
    ScenePosition origin;
    if(useInsertedOrigin)origin=insertedOrigin;
    else if(const auto name=scene.forRole(SceneActorSource::Party,formationRole(0)))origin=scene.actor(*name).position;
    const auto& following = story.followingRoles();
    const auto make=[&](size_t seat,ScenePosition position){
        const auto id=party.formation[seat];const auto role=formationRole(seat);
        SceneActor actor{"party/"+std::to_string(id),SceneActorReference::character(id),std::move(position),SceneActorLifetime::Layout,SceneActorSource::Party};
        actor.role = role;
        actor.followsParty = std::find(following.begin(), following.end(), role) != following.end();
        actor.visibility=visibilityForRole(role);
        actor.layout = story.roleLayout(role);
        return actor;
    };
    SceneActorSnapshot candidate;
    for(const auto& actor:scene.snapshot().actors){
        if(actor.source!=SceneActorSource::Party){candidate.actors.push_back(actor);continue;}
        const auto found=seats.find(actor.role);
        if(found!=seats.end()&&party.formation[found->second])candidate.actors.push_back(make(found->second,actor.position));
    }
    for(size_t seat=0;seat<party.formation.size();++seat)
        if(party.formation[seat]&&!scene.forRole(SceneActorSource::Party,formationRole(seat)))
            candidate.actors.push_back(make(seat,origin));
    scene.restore(std::move(candidate));
}

void WorldSession::removeStoryCast(SceneActors& candidate) const {
    if(storyStage.nativeCastBase) {
        if(motion.busy() || storyStage.pendingMotion) throw std::runtime_error("Cannot restore a cast during movement");
        restoreSceneCast(candidate, *storyStage.nativeCastBase, storyStage.nativeCastNames);
    }
    for(const auto& name : storyStage.storyActorNames)
        if(!storyStage.nativeCastNames.count(name) && candidate.contains(name))
            candidate.remove(SceneActorSource::Story, name);
}

void WorldSession::finishStoryCast() { storyStage.clearCast(); }

void WorldSession::regroupSceneParty(){
    const auto leaderRole=formationRole(0);
    const auto stagedLeader=instances.forRole(SceneActorSource::Story,leaderRole);
    auto candidate=instances;
    removeStoryCast(candidate);
    synchronizeFormation(roster.snapshot(),candidate);
    if(stagedLeader){
        auto endpoint=instances.actor(*stagedLeader).position;
        endpoint.conversation.clear();
        std::vector<std::pair<std::string,ScenePosition>> placements;
        for(const auto& actor:candidate.snapshot().actors)
            if(actor.source==SceneActorSource::Party&&(actor.role==leaderRole||actor.followsParty))
                placements.emplace_back(actor.name,endpoint);
        candidate.applyPositions(placements);
    }
    instances=std::move(candidate);
    finishStoryCast();
    presentedPartyRoles={leaderRole};
}

void WorldSession::clearStoryActors(){
    if(!storyStage.nativeCastBase && storyStage.storyActorNames.empty() && !storyStage.castStandsForParty) return;
    auto candidate=instances;
    removeStoryCast(candidate);
    instances=std::move(candidate);
    finishStoryCast();
}
void WorldSession::restoreRetainedParty(){
    auto candidate=instances;
    for(const auto value : story.retainedPartyMembers()) {
        const auto id = CharacterId(value);
        const auto& formation = roster.snapshot().formation;
        const auto seat=std::find(formation.begin(),formation.end(),id);if(seat==formation.end())continue;
        const bool represented=std::any_of(candidate.snapshot().actors.begin(),candidate.snapshot().actors.end(),
            [&](const auto& actor){return actor.source==SceneActorSource::Party&&actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id;});
        if(represented)continue;
        SceneActor actor{"party/"+std::to_string(id),SceneActorReference::character(id),leader().position,SceneActorLifetime::Layout,SceneActorSource::Party};
        actor.role=formationRole(size_t(seat-formation.begin()));actor.followsParty=true;actor.position.conversation.clear();
        actor.visibility=visibilityForRole(actor.role);
        if(const auto previous=candidate.forRole(SceneActorSource::Party,actor.role))throw std::runtime_error("Retained party role is occupied: "+actor.role);
        candidate.place(std::move(actor));
    }
    instances=std::move(candidate);
}
void WorldSession::recruitForEvent(CharacterId id,bool inheritLeader){
    restoreNativeCast();auto party=roster;
    if(party.recruit(id)==RecruitmentResult::PartyFull)throw std::runtime_error("Recruitment exceeds formal party capacity");
    publishPartyRoster(std::move(party),inheritLeader?leader().position:ScenePosition{},true);
}
}
