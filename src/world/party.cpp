#include "tt/world/session.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
RewardClaimResult WorldSession::claimReward(const Reward& reward,CharacterId characterId,bool collectTreasure){
    const auto oldRoster=roster.snapshot();auto candidate=oldRoster;
    const auto oldInventory=inventory;auto candidateInventory=oldInventory;
    const auto oldGold=gold;auto candidateGold=oldGold;

    switch(reward.kind){
    case RewardKind::Item:
        if(!candidateInventory.add(reward.id))return RewardClaimResult::BagFull;
        break;
    case RewardKind::Tactic:{
        const unsigned id=reward.id;
        if(!id) throw std::logic_error("Invalid reward tactic identity");
        const auto found=candidate.records.find(characterId);
        if(found==candidate.records.end())return RewardClaimResult::RecipientUnavailable;
        switch(candidateInventory.learnTactic(found->second, id)) {
        case LearnTacticResult::Ineligible: return RewardClaimResult::TacticIneligible;
        case LearnTacticResult::AlreadyKnown: return RewardClaimResult::TacticKnown;
        case LearnTacticResult::Full: return RewardClaimResult::TacticSlotsFull;
        case LearnTacticResult::Learned: break;
        }
        break;}
    case RewardKind::Cash:
        if(reward.amount > goldHeadroom(candidateGold)) return RewardClaimResult::GoldLimit;
        candidateGold+=reward.amount;
        break;
    case RewardKind::Key:
        if(!candidateInventory.addKey(reward.id))return RewardClaimResult::KeySlotsFull;
        break;
    default:
        throw std::logic_error("Unknown reward kind");
    }
    if(collectTreasure){
        const auto chests=candidateInventory.worldTreasures(mapId);
        const auto chest=std::find_if(chests.begin(),chests.end(),[&](const auto& entry){return entry.cell==interactionCell;});
        if(chest!=chests.end()){
            if(chest->collected)return RewardClaimResult::AlreadyCollected;
            candidateInventory.collectWorldTreasure(mapId,interactionCell);
        }
    }
    try{
        inventory=std::move(candidateInventory);
        gold=candidateGold;
        roster.restore(std::move(candidate));
        applyProgress();
    }catch(...){inventory=oldInventory;gold=oldGold;roster.restore(oldRoster);throw;}
    return RewardClaimResult::Granted;
}
bool WorldSession::changeEquipment(CharacterId actor, EquipmentSlot slot,
                                   std::optional<InventoryEntryReference> replacement) {
    return roster.changeEquipment(inventory, actor, slot, replacement);
}
EquipmentStats WorldSession::equipmentPreview(CharacterId actor, EquipmentSlot slot,
                                              const std::optional<InventoryEntryView>& choice) const {
    auto character=roster.character(actor);
    if(choice){
        const auto selected=inventory.entry(inventory.referenceAt(choice->slot));
        if(!selected || !inventory.eligible(actor, slot, selected->item))
            throw std::logic_error("Invalid equipment preview candidate");
        character.equipment[equipmentSlotIndex(slot)] = uint16_t(selected->item);
    }
    try {
        return rules.equipmentStats(character);
    } catch(const std::overflow_error&) { return rules.equipmentStats(roster.character(actor)); }
}
InventoryResult WorldSession::craftAtMerchant(unsigned first,unsigned second){
    return economy.craftPair(first,second,inventory,gold,&roster);
}
InventoryResult WorldSession::upgradeEquipment(const EquipmentUpgradeTarget& target) {
    return economy.upgradeEquipment(target, inventory, gold, &roster);
}
InventoryResult WorldSession::inheritUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem,
                                             unsigned destTier) {
    return economy.inheritUpgrade(target, donorItem, destTier, inventory, gold, &roster);
}
void WorldSession::assembleEventFormation(const std::vector<unsigned>& members, const std::vector<unsigned>& retained) {
    if(members.size() != roster.formationCapacity())
        throw std::runtime_error("Invalid assembled formation: members=" + std::to_string(members.size()) +
                                 ", expected=" + std::to_string(roster.formationCapacity()));
    PartyFormation order(roster.formationCapacity(), 0);
    std::vector<CharacterId> retainedMembers;
    for(size_t seat=0;seat<order.size();++seat){
        const auto id = members.at(seat);
        if(!id) continue;
        order[seat]=id;
    }
    for(const auto& member:retained){
        retainedMembers.push_back(member);
    }
    if(playthroughValue >= 2) {
        // NG+: the player's roster stays frozen. Story scenes and battles use
        // this transient formation instead.
        storyFormation = order;
        storyFormationActive = true;
        synchronizeFormation(currentPartySnapshot(), instances);
        return;
    }
    auto candidate=roster;candidate.assemble(order,retainedMembers);
    publishPartyRoster(std::move(candidate));
}
void WorldSession::rememberFormation(){
    const auto members = playthroughValue >= 2 && storyFormationActive ? storyFormation : roster.snapshot().formation;
    if(!members[0]) throw std::runtime_error("Cannot remember a formation without a leader");
    rememberedFormation=members;
}
void WorldSession::restoreFormation() {
    if(playthroughValue >= 2) {
        storyFormation = rememberedFormation;
        storyFormationActive = true;
        synchronizeFormation(currentPartySnapshot(), instances);
        return;
    }
    setEventFormation(std::vector<unsigned>(rememberedFormation.begin(), rememberedFormation.end()));
}
void WorldSession::commitParty(PartySnapshot candidate){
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
void WorldSession::exchangeBarracksSlots(size_t first, size_t second) {
    auto candidate = roster;
    candidate.exchangeBarracks(first, second);
    publishPartyRoster(std::move(candidate));
}
bool WorldSession::movePartyToBarracks(size_t partySeat) {
    auto candidate = roster;
    if(!candidate.moveToBarracks(partySeat)) return false;
    publishPartyRoster(std::move(candidate));
    return true;
}
bool WorldSession::moveBarracksToParty(size_t barracksSeat) {
    auto candidate = roster;
    if(!candidate.moveFromBarracks(barracksSeat)) return false;
    publishPartyRoster(std::move(candidate));
    return true;
}
void WorldSession::togglePartyRank(size_t seat){
    const auto id=roster.snapshot().formation.at(seat);
    if(!id)throw std::runtime_error("Cannot change the rank of an empty party slot");
    auto candidate=roster;candidate.setRear(id,!roster.isRear(id));
    publishPartyRoster(std::move(candidate));
}
void WorldSession::setEventFormation(const std::vector<unsigned>& members) {
    if(storyStage.nativeCastBase || preparedScene || storyStage.pendingMotion || motion.busy() ||
       storyStage.scriptedWalk || camera.busy() || reaction.active() || battling())
        throw std::runtime_error("Cannot change formal formation during a scene operation");
    if(members.size() != roster.formationCapacity())
        throw std::runtime_error("Invalid event formation: members=" + std::to_string(members.size()) +
                                 ", expected=" + std::to_string(roster.formationCapacity()) + ".");
    PartyFormation formation(roster.formationCapacity(), 0);
    for(size_t seat = 0; seat < formation.size(); ++seat) {
        formation[seat] = members.at(seat);
    }
    if(!formation[0])throw std::runtime_error("Event formation must retain a leader");
    if(playthroughValue >= 2) {
        // NG+: the player's roster stays frozen. Story scenes and battles use
        // this transient formation instead.
        storyFormation = formation;
        storyFormationActive = true;
        synchronizeFormation(currentPartySnapshot(), instances);
        return;
    }
    auto candidate=roster;candidate.setFormation(formation);
    publishPartyRoster(std::move(candidate));
}
}
