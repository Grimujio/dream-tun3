#include "tt/world/session.hpp"
#include <algorithm>

namespace tt {
std::string WorldSession::formationRole(size_t seat) const {return events.at("party_roles").at(seat).get<std::string>();}
SceneActorVisibility WorldSession::visibilityForRole(const std::string& role) const {
    const auto state=roleVisibility.find(role);
    return state==roleVisibility.end()?SceneActorVisibility::Visible:state->second;
}
const SceneActor& WorldSession::actorForRole(const std::string& role) const {
    const auto name=instances.forRole(role);
    if(!name)throw std::runtime_error("Scene role is unavailable: "+role+" at "+node+" ("+lastOperation+")");
    return instances.actor(*name);
}
const SceneActor& WorldSession::leader() const {return actorForRole(formationRole(0));}
std::vector<std::string> WorldSession::partyInstances() const {
    std::vector<std::string> result;
    for(const auto& actor:instances.snapshot().actors)if(actor.followsParty)result.push_back(actor.name);
    return result;
}
void WorldSession::placeRoleActor(const std::string& role,SceneActorReference reference,ScenePosition position){
    SceneActor actor{"role/"+role,reference,std::move(position),SceneActorLifetime::Layout};actor.role=role;
    actor.visibility=visibilityForRole(role);
    const auto& following=events.at("following_roles");actor.followsParty=std::find(following.begin(),following.end(),Json(role))!=following.end();
    if(events.at("role_layouts").contains(role))actor.layout=events.at("role_layouts").at(role).get<std::string>();
    auto candidate=instances;
    if(const auto previous=candidate.forRole(role))candidate.erase(*previous);
    candidate.place(std::move(actor));instances=std::move(candidate);
}
void WorldSession::synchronizeFormation(const PartySnapshot& party,SceneActors& scene) const {
    std::map<std::string,size_t> seats;
    for(size_t seat=0;seat<party.formation.size();++seat)seats.emplace(formationRole(seat),seat);
    ScenePosition origin;
    if(const auto name=scene.forRole(formationRole(0)))origin=scene.actor(*name).position;
    const auto& following=events.at("following_roles");
    const auto make=[&](size_t seat,ScenePosition position){
        const auto id=party.formation[seat];const auto role=formationRole(seat);
        SceneActor actor{"party/"+std::to_string(id),SceneActorReference::character(id),std::move(position),SceneActorLifetime::Layout};
        actor.role=role;actor.followsParty=std::find(following.begin(),following.end(),Json(role))!=following.end();
        actor.visibility=visibilityForRole(role);
        if(events.at("role_layouts").contains(role))actor.layout=events.at("role_layouts").at(role).get<std::string>();
        return actor;
    };
    SceneActorSnapshot candidate;std::set<size_t> represented;
    for(const auto& actor:scene.snapshot().actors){
        const auto found=seats.find(actor.role);
        if(found==seats.end()){candidate.actors.push_back(actor);continue;}
        const auto seat=found->second;represented.insert(seat);
        if(party.formation[seat])candidate.actors.push_back(make(seat,actor.position));
    }
    for(size_t seat=0;seat<party.formation.size();++seat)
        if(party.formation[seat]&&!represented.count(seat))candidate.actors.push_back(make(seat,origin));
    scene.restore(std::move(candidate));
}

void WorldSession::clearSceneTransients(){restoreNativeCast();instances.clearTransients();}
void WorldSession::restoreRetainedParty(){
    auto candidate=instances;
    for(const auto& value:events.at("retained_party_members")){
        const auto id=value.get<CharacterId>();const auto& formation=roster.snapshot().formation;
        const auto seat=std::find(formation.begin(),formation.end(),id);if(seat==formation.end())continue;
        if(std::any_of(candidate.snapshot().actors.begin(),candidate.snapshot().actors.end(),[&](const auto& actor){return actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id;}))continue;
        SceneActor actor{"party/"+std::to_string(id),SceneActorReference::character(id),leader().position,SceneActorLifetime::Layout};
        actor.role=formationRole(size_t(seat-formation.begin()));actor.followsParty=true;actor.position.conversation.clear();
        actor.visibility=visibilityForRole(actor.role);
        if(const auto previous=candidate.forRole(actor.role))throw std::runtime_error("Retained party role is occupied: "+actor.role);
        candidate.place(std::move(actor));
    }
    instances=std::move(candidate);
}
void WorldSession::recruitForEvent(CharacterId id,bool inheritLeader){
    restoreNativeCast();auto party=roster;
    const bool retain=party.snapshot().records.count(id)&&!rules.characterCatalog().at(id).rules.value("authored_extension",false);
    const auto record=retain?std::optional<OriginalCharacter>(party.character(id)):std::nullopt;
    if(party.recruit(id)==RecruitmentResult::FormationFull)throw std::runtime_error("Recruitment exceeds formal party capacity");
    if(record)party.replaceRecord(id,*record);
    auto snapshot=party.snapshot();
    if(std::find(snapshot.formation.begin(),snapshot.formation.end(),id)==snapshot.formation.end()){
        const auto empty=std::find(snapshot.formation.begin(),snapshot.formation.end(),0);
        if(empty==snapshot.formation.end())throw std::runtime_error("Recruitment exceeds formal party capacity");
        *empty=id;party.restore(std::move(snapshot));
    }
    auto candidate=instances;
    if(std::none_of(candidate.snapshot().actors.begin(),candidate.snapshot().actors.end(),[&](const auto& actor){return actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id;})){
        const auto& formation=party.snapshot().formation;const auto seat=std::find(formation.begin(),formation.end(),id);
        const auto role=formationRole(size_t(seat-formation.begin()));
        ScenePosition position=inheritLeader?leader().position:ScenePosition{};position.conversation.clear();
        if(const auto previous=candidate.forRole(role))candidate.erase(*previous);
        SceneActor actor{"party/"+std::to_string(id),SceneActorReference::character(id),position,SceneActorLifetime::Layout};actor.role=role;actor.followsParty=true;
        actor.visibility=visibilityForRole(role);
        candidate.place(std::move(actor));
    }
    roster=std::move(party);instances=std::move(candidate);
}
}
