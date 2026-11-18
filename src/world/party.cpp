#include "tt/world/session.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>

namespace tt {
void WorldSession::assembleEventFormation(const Json& members,const Json& retained){
    if(!members.is_array()||members.size()!=PartyRoster::formationCapacity||!retained.is_array())throw std::runtime_error("Invalid assembled formation");
    auto candidate=roster.snapshot();candidate.formation={};
    for(size_t seat=0;seat<candidate.formation.size();++seat){
        const auto id=unsigned(json_checks::bounded(members.at(seat),255));if(!id)continue;
        rules.characterCatalog().at(id);candidate.formation[seat]=id;candidate.owned.insert(id);
    }
    for(const auto& member:retained){
        const auto id=unsigned(json_checks::bounded(member,255));rules.characterCatalog().at(id);const auto& previous=roster.snapshot().formation;
        if(std::find(previous.begin(),previous.end(),id)==previous.end()||std::find(candidate.formation.begin(),candidate.formation.end(),id)!=candidate.formation.end())continue;
        const auto empty=std::find(candidate.formation.begin(),candidate.formation.end(),0);
        if(empty==candidate.formation.end())throw std::runtime_error("Assembled formation exceeds capacity");*empty=id;
    }
    commitPartyChange(std::move(candidate));
}
void WorldSession::rememberEventFormation(){
    const auto members=roster.snapshot().formation;if(!members[0])throw std::runtime_error("Cannot remember a formation without a leader");
    rememberedFormation=members;
}
void WorldSession::restoreEventFormation(){setEventFormation(Json(rememberedFormation));}
void WorldSession::prepareEventBattle(const Json& participants){
    if(!participants.is_array()||participants.size()!=4)throw std::runtime_error("Scripted battle needs four entries");
    std::array<CharacterId,4> candidate{};std::set<CharacterId> used;bool gap=false;auto rosterCandidate=roster.snapshot();
    for(size_t seat=0;seat<candidate.size();++seat){
        const auto id=unsigned(json_checks::bounded(participants.at(seat),255));if(!id){gap=true;continue;}
        if(gap||!used.insert(id).second)throw std::runtime_error("Invalid or missing scripted battle participant");
        rosterCandidate.records.at(id);candidate[seat]=id;
    }
    if(!candidate[0])throw std::runtime_error("Scripted battle must have a leader");
    for(const auto id:candidate)if(id)rosterCandidate.owned.insert(id);
    commitPartyChange(std::move(rosterCandidate));
    pendingBattleFormation=candidate;
}
void WorldSession::commitPartyChange(PartySnapshot candidate){
    auto party=roster;party.restore(std::move(candidate));auto scene=instances;
    if(party.snapshot().formation!=roster.snapshot().formation)synchronizeFormation(party.snapshot(),scene);
    roster=std::move(party);instances=std::move(scene);
}
void WorldSession::setEventFormation(const Json& members){
    if(nativeCastBase||preparedScene||pendingMotion||motion.busy()||scriptWalking||camera.busy()||reaction.active()||inBattle)throw std::runtime_error("Cannot change formal formation during a scene operation");
    if(!members.is_array()||members.size()!=PartyRoster::formationCapacity)throw std::runtime_error("Invalid event formation");
    auto candidate=roster.snapshot();
    for(size_t seat=0;seat<candidate.formation.size();++seat)candidate.formation[seat]=unsigned(json_checks::bounded(members.at(seat),255));
    if(!candidate.formation[0])throw std::runtime_error("Event formation must retain a leader");
    commitPartyChange(std::move(candidate));
}
}
