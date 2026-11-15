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

RecruitmentResult PartyRoster::recruit(CharacterId id,RecruitmentPlacement placement){
    rules->characterCatalog().at(id);
    if(owns(id))return RecruitmentResult::AlreadyOwned;
    const auto empty=std::find(state.formation.begin(),state.formation.end(),0);
    if(placement==RecruitmentPlacement::Formation && empty==state.formation.end())
        return RecruitmentResult::FormationFull;
    if(placement!=RecruitmentPlacement::Formation && placement!=RecruitmentPlacement::OwnedOnly)
        throw std::runtime_error("Unknown recruitment placement");
    std::vector<unsigned> levels;
    for(CharacterId member:activeMembers())levels.push_back(character(member).level);
    const unsigned level=rules->characterCatalog().joiningLevel(id,levels);
    auto record=rules->createCharacter(id,level);
    auto candidate=state;
    candidate.records[id]=std::move(record);
    candidate.owned.insert(id);
    candidate.rear.erase(id);
    if(placement==RecruitmentPlacement::Formation)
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
    if(!owns(id))throw std::runtime_error("Cannot change rank of an unowned character");
    if(rear)state.rear.insert(id);
    else state.rear.erase(id);
}
void PartyRoster::setFormation(const std::array<CharacterId,8>& formation){
    auto candidate=state;
    candidate.formation=formation;
    restore(std::move(candidate));
}
void PartyRoster::exchange(size_t first,size_t second){
    if(first>=formationCapacity || second>=formationCapacity)
        throw std::runtime_error("Party slot outside formation capacity");
    std::swap(state.formation[first],state.formation[second]);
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
    for(CharacterId id:candidate.owned)
        if(!candidate.records.count(id))throw std::runtime_error("Owned character has no record");
    for(CharacterId id:candidate.rear)
        if(!candidate.records.count(id))throw std::runtime_error("Rank references a missing character");
    std::set<CharacterId> used;
    for(CharacterId id:candidate.formation){
        if(!id)continue;
        if(!candidate.owned.count(id) || !used.insert(id).second)
            throw std::runtime_error("Formation references an unowned or duplicate character");
    }
}
void PartyRoster::restore(PartySnapshot candidate){
    validate(candidate);
    using std::swap;
    swap(state,candidate);
}
}
