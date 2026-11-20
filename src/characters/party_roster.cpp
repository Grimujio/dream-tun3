#include "tt/characters/party_roster.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
PartyRoster::PartyRoster(const OriginalCombatRules& source)
    :rules(std::make_shared<const OriginalCombatRules>(source)){}

const OriginalCharacter& PartyRoster::character(CharacterId id) const {
    const auto found=state.records.find(id);
    if(found==state.records.end())throw std::runtime_error("Missing character record");
    return found->second;
}
bool PartyRoster::isRear(CharacterId id) const {
    character(id);
    return state.rear.count(id)!=0;
}
bool PartyRoster::inParty(CharacterId id) const {
    return std::find(state.formation.begin(),state.formation.end(),id)!=state.formation.end();
}
std::vector<CharacterId> PartyRoster::activeMembers() const {
    std::vector<CharacterId> result;
    for(size_t slot=0;slot<activeCapacity;++slot)
        if(state.formation[slot])result.push_back(state.formation[slot]);
    return result;
}
std::vector<CharacterId> PartyRoster::reserveMembers() const {
    std::vector<CharacterId> result;
    for(size_t slot=activeCapacity;slot<formationCapacity;++slot)
        if(state.formation[slot])result.push_back(state.formation[slot]);
    return result;
}

RecruitmentResult PartyRoster::recruit(CharacterId id){
    rules->characterCatalog().at(id);
    if(inParty(id))return RecruitmentResult::AlreadyInParty;
    const auto empty=std::find(state.formation.begin(),state.formation.end(),0);
    if(empty==state.formation.end())return RecruitmentResult::PartyFull;
    std::vector<unsigned> levels;
    for(CharacterId member:activeMembers())levels.push_back(character(member).level);
    auto candidate=state;
    // Returning characters keep their permanent records; only a new extension
    // character receives an initial record.
    if(!candidate.records.count(id))
        candidate.records[id]=rules->createCharacter(id,rules->characterCatalog().joiningLevel(id,levels));
    candidate.rear.erase(id);
    candidate.formation[size_t(empty-state.formation.begin())]=id;
    restore(std::move(candidate));
    return RecruitmentResult::Joined;
}

void PartyRoster::replaceRecord(CharacterId id,const OriginalCharacter& record){
    character(id);
    validateRecord(id,record);
    state.records.at(id)=record;
}
void PartyRoster::setRear(CharacterId id,bool rear){
    if(!inParty(id))throw std::runtime_error("Cannot change rank of a character outside the party");
    auto candidate=state;
    if(rear)candidate.rear.insert(id);
    else candidate.rear.erase(id);
    restore(std::move(candidate));
}
void PartyRoster::setFormation(const std::array<CharacterId,8>& formation){
    auto candidate=state;
    candidate.formation=formation;
    std::set<CharacterId> members;
    for(auto id:formation)if(id)members.insert(id);
    std::set<CharacterId> retainedRanks;
    for(auto id:candidate.rear)if(members.count(id))retainedRanks.insert(id);
    candidate.rear=std::move(retainedRanks);
    restore(std::move(candidate));
}
void PartyRoster::exchange(size_t first,size_t second){
    if(first>=formationCapacity || second>=formationCapacity)
        throw std::runtime_error("Party slot outside formation capacity");
    auto candidate=state;
    std::swap(candidate.formation[first],candidate.formation[second]);
    restore(std::move(candidate));
}
void PartyRoster::assemble(const std::array<CharacterId,8>& members,const std::vector<CharacterId>& retained){
    auto candidate=state;
    candidate.formation={};
    for(size_t seat=0;seat<candidate.formation.size();++seat){
        const auto id=members[seat];
        if(!id)continue;
        rules->characterCatalog().at(id);
        candidate.formation[seat]=id;
    }
    for(const auto id:retained){
        rules->characterCatalog().at(id);
        if(std::find(state.formation.begin(),state.formation.end(),id)==state.formation.end()
           || std::find(candidate.formation.begin(),candidate.formation.end(),id)!=candidate.formation.end())
            continue;
        const auto empty=std::find(candidate.formation.begin(),candidate.formation.end(),0);
        if(empty==candidate.formation.end())throw std::runtime_error("Assembled formation exceeds capacity");
        *empty=id;
    }
    std::set<CharacterId> partyMembers;
    for(auto id:candidate.formation)if(id)partyMembers.insert(id);
    std::set<CharacterId> retainedRanks;
    for(auto id:candidate.rear)if(partyMembers.count(id))retainedRanks.insert(id);
    candidate.rear=std::move(retainedRanks);
    restore(std::move(candidate));
}

void PartyRoster::validateRecord(CharacterId id,const OriginalCharacter& record) const {
    rules->characterCatalog().at(id);
    if(record.id!=id || !record.level || record.level>99 || record.hp>record.maxHp
       || record.mp>record.maxMp || record.recoveryMeter>33)
        throw std::runtime_error("Invalid character record identity or state");
    for(unsigned item:record.equipment)
        if(item && !rules->data.at("equipment").contains(std::to_string(item)))
            throw std::runtime_error("Unknown equipped item in character record");
    for(unsigned skill:record.tactics)
        if(skill>=rules->data.at("skills").size())throw std::runtime_error("Unknown character tactic");
}
void PartyRoster::validate(const PartySnapshot& candidate) const {
    for(const auto& entry:candidate.records)validateRecord(entry.first,entry.second);
    for(CharacterId id:candidate.rear)
        if(!candidate.records.count(id) || std::find(candidate.formation.begin(),candidate.formation.end(),id)==candidate.formation.end())
            throw std::runtime_error("Rank references a character outside the party");
    std::set<CharacterId> used;
    for(CharacterId id:candidate.formation){
        if(!id)continue;
        if(!candidate.records.count(id) || !used.insert(id).second)
            throw std::runtime_error("Formation references an unknown or duplicate character");
    }
}
void PartyRoster::restore(PartySnapshot candidate){
    validate(candidate);
    using std::swap;
    swap(state,candidate);
}
}
