#include "tt/characters/party_roster.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace tt {
PartyRoster::PartyRoster(const CombatRules& source, size_t formationCapacity)
    : rules(std::make_shared<const CombatRules>(source)),
      capacity(formationCapacity ? formationCapacity : source.characterCatalog().entries().size()),
      barracksSlots(std::max(partyCapacity, capacity)) {
    if(!capacity || capacity > 255) throw std::runtime_error("Invalid party formation capacity");
    state.formation.assign(capacity, 0);
    state.barracks.assign(barracksSlots, 0);
}

const Character& PartyRoster::character(CharacterId id) const {
    const auto found=state.records.find(id);
    if(found==state.records.end())throw std::runtime_error("Missing character record");
    return found->second;
}
Character PartyRoster::characterAtLevel(CharacterId id,uint64_t level) const {
    rules->characterCatalog().at(id);
    return rules->createCharacter(id,level);
}
bool PartyRoster::isRear(CharacterId id) const {
    character(id);
    return state.rear.count(id)!=0;
}
bool PartyRoster::inParty(CharacterId id) const {
    return std::find(state.formation.begin(), state.formation.end(), id) != state.formation.end() ||
           std::find(state.barracks.begin(), state.barracks.end(), id) != state.barracks.end();
}
std::vector<CharacterId> PartyRoster::activeMembers() const {
    std::vector<CharacterId> result;
    for(size_t slot=0;slot<activeCapacity;++slot)
        if(state.formation[slot])result.push_back(state.formation[slot]);
    return result;
}
std::vector<CharacterId> PartyRoster::reserveMembers() const {
    std::vector<CharacterId> result;
    const size_t limit = partySlotCapacity();
    for(size_t slot = activeCapacity; slot < limit; ++slot)
        if(state.formation[slot]) result.push_back(state.formation[slot]);
    return result;
}
std::vector<CharacterId> PartyRoster::barracksMembers() const {
    std::vector<CharacterId> result;
    for(const auto id : state.barracks)
        if(id) result.push_back(id);
    return result;
}

RecruitmentResult PartyRoster::recruit(CharacterId id){
    rules->characterCatalog().at(id);
    if(inParty(id))return RecruitmentResult::AlreadyInParty;
    size_t totalMembers = 0;
    for(const auto member : state.formation)
        if(member) ++totalMembers;
    for(const auto member : state.barracks)
        if(member) ++totalMembers;
    if(totalMembers >= capacity) return RecruitmentResult::PartyFull;
    auto candidate = state;
    const size_t partyLimit = partySlotCapacity();
    size_t partySlot = partyLimit;
    for(size_t slot = 0; slot < partyLimit; ++slot) {
        if(!candidate.formation[slot]) {
            partySlot = slot;
            break;
        }
    }
    size_t barracksSlot = barracksSlots;
    if(partySlot == partyLimit) {
        for(size_t slot = 0; slot < barracksSlots; ++slot) {
            if(!candidate.barracks[slot]) {
                barracksSlot = slot;
                break;
            }
        }
        if(barracksSlot == barracksSlots) return RecruitmentResult::PartyFull;
    }
    // Returning characters keep their permanent records; only a new extension
    // character receives an initial record.
    if(!candidate.records.count(id))
        candidate.records[id]=rules->createCharacter(id);
    candidate.rear.erase(id);
    if(partySlot < partyLimit)
        candidate.formation[partySlot] = id;
    else
        candidate.barracks[barracksSlot] = id;
    restore(std::move(candidate));
    return RecruitmentResult::Joined;
}

void PartyRoster::replaceRecord(CharacterId id,const Character& record){
    character(id);
    validateRecord(id,record);
    state.records.at(id)=record;
}
bool PartyRoster::changeEquipment(Inventory& inventory, CharacterId id, EquipmentSlot slot,
                                  std::optional<InventoryEntryReference> replacement) {
    if(!inParty(id))return false;
    auto character=this->character(id);
    const auto previousEquipmentHp = character.equipmentHp;
    auto candidate=inventory;
    if(!candidate.changeEquipment(character, slot, replacement)) return false;
    if(!applyEquipmentHp(character, previousEquipmentHp)) return false;
    replaceRecord(id, character);
    inventory.commitCandidate(candidate);
    return true;
}
bool PartyRoster::replaceEquippedItem(CharacterId id, EquipmentSlot slot, unsigned item) {
    const auto index = equipmentSlotIndex(slot);
    if(!inParty(id) || index > size_t(EquipmentSlot::Armor) || !item || !rules->definitions().equipment.count(item))
        return false;
    auto character = this->character(id);
    const auto previousEquipmentHp = character.equipmentHp;
    character.equipment[index] = uint16_t(item);
    if(!applyEquipmentHp(character, previousEquipmentHp)) return false;
    replaceRecord(id, character);
    return true;
}
// Re-derives equipment HP after a slot change and moves the difference onto
// maxHp and hp; an overflowing loadout leaves the record untouched.
bool PartyRoster::applyEquipmentHp(Character& character, uint64_t previousEquipmentHp) const {
    try {
        character.equipmentHp = rules->equipmentStats(character).maxHp;
        if(character.equipmentHp >= previousEquipmentHp) {
            const auto gain = character.equipmentHp - previousEquipmentHp;
            character.maxHp = checkedAdd(character.maxHp, gain);
            character.hp = checkedAdd(character.hp, gain);
        } else {
            const auto loss = previousEquipmentHp - character.equipmentHp;
            if(character.maxHp < loss) throw std::runtime_error("Equipment HP exceeds character maximum");
            character.maxHp -= loss;
        }
        if(character.hp > character.maxHp) character.hp = character.maxHp;
    } catch(const std::overflow_error&) { return false; }
    return true;
}
void PartyRoster::setRear(CharacterId id,bool rear){
    if(!inParty(id))throw std::runtime_error("Cannot change rank of a character outside the party");
    auto candidate=state;
    if(rear)candidate.rear.insert(id);
    else candidate.rear.erase(id);
    restore(std::move(candidate));
}
void PartyRoster::setFormation(PartyFormation formation) {
    if(formation.size() > capacity) throw std::runtime_error("Party formation size is outside capacity");
    formation.resize(capacity, 0);
    auto candidate=state;
    candidate.formation=formation;
    std::set<CharacterId> members;
    for(auto id:formation)if(id)members.insert(id);
    for(auto& id : candidate.barracks)
        if(members.count(id)) id = 0;
    std::set<CharacterId> retainedRanks;
    for(auto id:candidate.rear)if(members.count(id))retainedRanks.insert(id);
    candidate.rear=std::move(retainedRanks);
    restore(std::move(candidate));
}
void PartyRoster::exchange(size_t first,size_t second){
    if(first >= capacity || second >= capacity) throw std::runtime_error("Party slot outside formation capacity");
    auto candidate=state;
    std::swap(candidate.formation[first],candidate.formation[second]);
    restore(std::move(candidate));
}
void PartyRoster::exchangeBarracks(size_t first, size_t second) {
    if(first >= barracksSlots || second >= barracksSlots) throw std::runtime_error("Barracks slot outside capacity");
    auto candidate = state;
    std::swap(candidate.barracks[first], candidate.barracks[second]);
    restore(std::move(candidate));
}
bool PartyRoster::moveToBarracks(size_t partySeat) {
    const size_t partyLimit = partySlotCapacity();
    if(partySeat >= partyLimit || !state.formation[partySeat]) return false;
    if(partySeat < activeCapacity && activeMembers().size() <= 1) return false;
    size_t target = barracksSlots;
    for(size_t slot = 0; slot < barracksSlots; ++slot) {
        if(!state.barracks[slot]) {
            target = slot;
            break;
        }
    }
    if(target == barracksSlots) return false;
    auto candidate = state;
    const CharacterId id = candidate.formation[partySeat];
    candidate.formation[partySeat] = 0;
    candidate.barracks[target] = id;
    candidate.rear.erase(id);
    // Compact active seats 0..3 when an active member moves to barracks so slot 0
    // stays occupied and root menu / field followers have no leading gaps.
    if(partySeat < activeCapacity) {
        size_t write = 0;
        for(size_t slot = 0; slot < activeCapacity; ++slot) {
            if(candidate.formation[slot]) {
                const CharacterId activeId = candidate.formation[slot];
                candidate.formation[slot] = 0;
                candidate.formation[write++] = activeId;
            }
        }
    }
    restore(std::move(candidate));
    return true;
}
bool PartyRoster::moveFromBarracks(size_t barracksSeat) {
    if(barracksSeat >= barracksSlots || !state.barracks[barracksSeat]) return false;
    const size_t partyLimit = partySlotCapacity();
    size_t target = partyLimit;
    for(size_t slot = 0; slot < partyLimit; ++slot) {
        if(!state.formation[slot]) {
            target = slot;
            break;
        }
    }
    if(target == partyLimit) return false;
    auto candidate = state;
    const CharacterId id = candidate.barracks[barracksSeat];
    candidate.barracks[barracksSeat] = 0;
    candidate.formation[target] = id;
    restore(std::move(candidate));
    return true;
}
void PartyRoster::assemble(PartyFormation members, const std::vector<CharacterId>& retained) {
    if(members.size() > capacity) throw std::runtime_error("Assembled formation size is outside capacity");
    members.resize(capacity, 0);
    auto candidate=state;
    candidate.formation.assign(capacity, 0);
    std::set<CharacterId> assembled;
    for(size_t seat=0;seat<candidate.formation.size();++seat){
        const auto id=members[seat];
        if(!id)continue;
        rules->characterCatalog().at(id);
        if(!assembled.insert(id).second) throw std::runtime_error("Assembled formation contains duplicate characters");
        candidate.formation[seat]=id;
    }
    for(const auto id:retained){
        rules->characterCatalog().at(id);
        if(std::find(state.formation.begin(),state.formation.end(),id)==state.formation.end()
           || std::find(candidate.formation.begin(),candidate.formation.end(),id)!=candidate.formation.end())
            continue;
        const auto empty=std::find(candidate.formation.begin(),candidate.formation.end(),0);
        if(empty == candidate.formation.end())
            throw std::runtime_error("Assembled formation exceeds capacity: members=" + std::to_string(members.size()) +
                                     ", retained=" + std::to_string(retained.size()) +
                                     ", capacity=" + std::to_string(capacity));
        *empty=id;
    }
    std::set<CharacterId> partyMembers;
    for(auto id:candidate.formation)if(id)partyMembers.insert(id);
    for(auto& id : candidate.barracks)
        if(partyMembers.count(id)) id = 0;
    std::set<CharacterId> retainedRanks;
    for(auto id:candidate.rear)if(partyMembers.count(id))retainedRanks.insert(id);
    candidate.rear=std::move(retainedRanks);
    restore(std::move(candidate));
}

void PartyRoster::validateRecord(CharacterId id,const Character& record) const {
    rules->characterCatalog().at(id);
    if(record.id!=id || !record.level || !record.maxHp || record.hp>record.maxHp
       || record.mp>record.maxMp || record.bonusHp>record.maxHp || record.bonusMp>record.maxMp || record.recoveryMeter>33
       || !record.remainingXp || record.remainingXp>rules->characterCatalog().experience().toNextLevel(record.level))
        throw std::runtime_error("Invalid character record identity or state");
    for(unsigned item:record.equipment)
        if(item && !rules->definitions().equipment.count(item))
            throw std::runtime_error("Unknown equipped item in character record");
    for(unsigned skill:record.tactics)
        if(skill && !rules->definitions().hasSkill(skill)) throw std::runtime_error("Unknown character tactic");
}
void PartyRoster::validate(const PartySnapshot& candidate) const {
    if(candidate.formation.size() != capacity) throw std::runtime_error("Party formation capacity mismatch");
    if(candidate.barracks.size() != barracksSlots) throw std::runtime_error("Party barracks capacity mismatch");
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
    for(CharacterId id : candidate.barracks) {
        if(!id) continue;
        if(!candidate.records.count(id) || !used.insert(id).second)
            throw std::runtime_error("Barracks references an unknown or duplicate character");
    }
}
void PartyRoster::restore(PartySnapshot candidate){
    if(candidate.barracks.empty()) candidate.barracks.assign(barracksSlots, 0);
    validate(candidate);
    using std::swap;
    swap(state,candidate);
}
void PartyRoster::startNextCycle(const PartyRoster& carried) {
    if(carried.formationCapacity() != capacity) throw std::runtime_error("Next-cycle party capacity mismatch");
    auto candidate = state;
    for(const auto& entry : rules->characterCatalog().entries())
        candidate.records.try_emplace(entry.first, rules->createCharacter(entry.first));
    for(const auto& entry : carried.snapshot().records) candidate.records[entry.first] = entry.second;
    for(auto& entry : candidate.records) {
        auto& record = entry.second;
        record.hp = record.maxHp;
        record.mp = record.maxMp;
        record.recoveryQueue = record.recoveryCarry = record.recoveryMeter = 0;
    }
    PartyFormation formation(capacity, 0);
    PartyFormation barracks(barracksSlots, 0);
    std::set<CharacterId> assigned;
    const size_t partyLimit = partySlotCapacity();
    const auto& carriedFormation = carried.snapshot().formation;
    for(size_t seat = 0; seat < partyLimit && seat < carriedFormation.size(); ++seat) {
        const auto id = carriedFormation[seat];
        if(!id) continue;
        formation[seat] = id;
        assigned.insert(id);
    }
    for(const auto id : carried.snapshot().barracks) {
        if(!id || assigned.count(id)) continue;
        const auto empty = std::find(barracks.begin(), barracks.end(), CharacterId(0));
        if(empty == barracks.end()) break;
        *empty = id;
        assigned.insert(id);
    }
    for(const auto& entry : rules->characterCatalog().entries()) {
        if(assigned.count(entry.first)) continue;
        auto empty = std::find(formation.begin(), formation.begin() + partyLimit, CharacterId(0));
        if(empty != formation.begin() + partyLimit) {
            *empty = entry.first;
            assigned.insert(entry.first);
            continue;
        }
        auto barracksEmpty = std::find(barracks.begin(), barracks.end(), CharacterId(0));
        if(barracksEmpty == barracks.end()) break;
        *barracksEmpty = entry.first;
        assigned.insert(entry.first);
    }
    candidate.formation = std::move(formation);
    candidate.barracks = std::move(barracks);
    std::set<CharacterId> rear;
    for(const auto id : carried.snapshot().rear)
        if(std::find(candidate.formation.begin(), candidate.formation.end(), id) != candidate.formation.end())
            rear.insert(id);
    candidate.rear = std::move(rear);
    restore(std::move(candidate));
}
unsigned PartyRoster::equippedMountCount(unsigned item) const {
    if(!item)return 0;
    unsigned count=0;
    for(auto id:state.formation)if(id)
        for(unsigned slot:{4u,5u})if(state.records.at(id).equipment[slot]==item)++count;
    for(auto id : state.barracks)
        if(id)
            for(unsigned slot : { 4u, 5u })
                if(state.records.at(id).equipment[slot] == item) ++count;
    return count;
}
bool PartyRoster::consumeEquippedMounts(const std::vector<ItemAmount>& mounts){
    std::map<unsigned,unsigned> requested;
    for(const auto& mount:mounts){
        if(!mount.item||!mount.quantity)return false;
        requested[mount.item]+=mount.quantity;
        if(requested[mount.item]>equippedMountCount(mount.item))return false;
    }
    if(requested.empty())return true;
    auto candidate=state;
    auto consumeFrom = [&](const PartyFormation& list) {
        for(auto& [item, remaining] : requested)
            for(auto id : list)
                if(id && remaining)
                    for(unsigned slot : { 4u, 5u })
                        if(candidate.records.at(id).equipment[slot] == item) {
                            candidate.records.at(id).equipment[slot] = 0;
                            --remaining;
                        }
    };
    consumeFrom(candidate.formation);
    consumeFrom(candidate.barracks);
    for(const auto& [item,remaining]:requested)if(remaining)return false;
    restore(std::move(candidate));
    return true;
}
}
