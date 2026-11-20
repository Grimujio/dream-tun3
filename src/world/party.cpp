#include "tt/world/session.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>

namespace tt {
void WorldSession::assembleEventFormation(const Json& members,const Json& retained){
    if(!members.is_array()||members.size()!=PartyRoster::formationCapacity||!retained.is_array())throw std::runtime_error("Invalid assembled formation");
    std::array<CharacterId,PartyRoster::formationCapacity> order{};
    std::vector<CharacterId> retainedMembers;
    for(size_t seat=0;seat<order.size();++seat){
        const auto id=unsigned(json_checks::bounded(members.at(seat),255));if(!id)continue;
        order[seat]=id;
    }
    for(const auto& member:retained){
        retainedMembers.push_back(unsigned(json_checks::bounded(member,255)));
    }
    auto candidate=roster;candidate.assemble(order,retainedMembers);
    publishPartyRoster(std::move(candidate));
}
void WorldSession::rememberEventFormation(){
    const auto members=roster.snapshot().formation;if(!members[0])throw std::runtime_error("Cannot remember a formation without a leader");
    rememberedFormation=members;
}
void WorldSession::restoreEventFormation(){setEventFormation(Json(rememberedFormation));}
void WorldSession::commitPartyChange(PartySnapshot candidate){
    auto party=roster;party.restore(std::move(candidate));
    publishPartyRoster(std::move(party));
}
void WorldSession::publishPartyRoster(PartyRoster candidate,ScenePosition insertedOrigin,bool useInsertedOrigin){
    auto scene=instances;
    if(candidate.snapshot().formation!=roster.snapshot().formation)synchronizeFormation(candidate.snapshot(),scene,insertedOrigin,useInsertedOrigin);
    roster=std::move(candidate);instances=std::move(scene);
}
void WorldSession::exchangePartySlots(size_t first,size_t second){
    auto candidate=roster;candidate.exchange(first,second);
    publishPartyRoster(std::move(candidate));
}
void WorldSession::togglePartyRank(size_t seat){
    const auto id=roster.snapshot().formation.at(seat);
    if(!id)throw std::runtime_error("Cannot change the rank of an empty party slot");
    auto candidate=roster;candidate.setRear(id,!roster.isRear(id));
    publishPartyRoster(std::move(candidate));
}
void WorldSession::setEventFormation(const Json& members){
    if(nativeCastBase||preparedScene||pendingMotion||motion.busy()||scriptWalking||camera.busy()||reaction.active()||inBattle)throw std::runtime_error("Cannot change formal formation during a scene operation");
    if(!members.is_array()||members.size()!=PartyRoster::formationCapacity)throw std::runtime_error("Invalid event formation");
    std::array<CharacterId,PartyRoster::formationCapacity> formation{};
    for(size_t seat=0;seat<formation.size();++seat)formation[seat]=unsigned(json_checks::bounded(members.at(seat),255));
    if(!formation[0])throw std::runtime_error("Event formation must retain a leader");
    auto candidate=roster;candidate.setFormation(formation);
    publishPartyRoster(std::move(candidate));
}
}
