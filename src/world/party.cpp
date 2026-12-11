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
        if(!id||id>=256)throw std::logic_error("Invalid reward tactic identity");
        const auto found=candidate.records.find(characterId);
        if(found==candidate.records.end())return RewardClaimResult::RecipientUnavailable;
        if(!candidateInventory.canLearn(characterId,id))return RewardClaimResult::TacticIneligible;
        auto& tactics=found->second.tactics;
        if(std::find(tactics.begin(),tactics.end(),id)!=tactics.end())return RewardClaimResult::TacticKnown;
        const auto empty=std::find(tactics.begin(),tactics.end(),0);
        if(empty==tactics.end())return RewardClaimResult::TacticSlotsFull;
        *empty=uint8_t(id);
        break;}
    case RewardKind::Cash:
        if(candidateGold>9999999u||reward.amount>9999999u-candidateGold)return RewardClaimResult::GoldLimit;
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
    return rules.equipmentStats(character);
}
InventoryResult WorldSession::craftAtMerchant(unsigned first,unsigned second){
    return economy.craftPair(first,second,inventory,gold,&roster);
}
void WorldSession::assembleEventFormation(const std::vector<unsigned>& members, const std::vector<unsigned>& retained) {
    if(members.size() != roster.formationCapacity())
        throw std::runtime_error("Invalid assembled formation: members=" + std::to_string(members.size()) +
                                 ", expected=" + std::to_string(roster.formationCapacity()));
    PartyFormation order(roster.formationCapacity(), 0);
    if(playthroughValue >= 2) {
        // NG+: story formations never remove party members. Keep every current
        // member and only seat members the story newly requests.
        order = roster.snapshot().formation;
        for(const auto id : members) {
            if(!id) continue;
            if(id > 255) throw std::runtime_error("Invalid assembled formation member");
            if(std::find(order.begin(), order.end(), id) != order.end()) continue;
            const auto empty = std::find(order.begin(), order.end(), 0);
            if(empty != order.end()) *empty = id;
        }
        auto candidate = roster;
        candidate.assemble(order, {});
        publishPartyRoster(std::move(candidate));
        return;
    }
    std::vector<CharacterId> retainedMembers;
    for(size_t seat=0;seat<order.size();++seat){
        const auto id = members.at(seat);
        if(!id) continue;
        if(id > 255) throw std::runtime_error("Invalid assembled formation member");
        order[seat]=id;
    }
    for(const auto& member:retained){
        if(member > 255) throw std::runtime_error("Invalid retained formation member");
        retainedMembers.push_back(member);
    }
    auto candidate=roster;candidate.assemble(order,retainedMembers);
    publishPartyRoster(std::move(candidate));
}
void WorldSession::rememberFormation(){
    const auto members=roster.snapshot().formation;if(!members[0])throw std::runtime_error("Cannot remember a formation without a leader");
    rememberedFormation=members;
}
void WorldSession::restoreFormation() {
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
    if(playthroughValue >= 2) {
        // NG+: story formations never remove party members. Keep every current
        // member and only seat members the story newly requests.
        formation = roster.snapshot().formation;
        for(const auto id : members) {
            if(!id) continue;
            if(id > 255) throw std::runtime_error("Invalid event formation member");
            if(std::find(formation.begin(), formation.end(), id) != formation.end()) continue;
            const auto empty = std::find(formation.begin(), formation.end(), 0);
            if(empty != formation.end()) *empty = id;
        }
    } else {
        for(size_t seat = 0; seat < formation.size(); ++seat) {
            if(members.at(seat) > 255) throw std::runtime_error("Invalid event formation member");
            formation[seat] = members.at(seat);
        }
    }
    if(!formation[0])throw std::runtime_error("Event formation must retain a leader");
    auto candidate=roster;candidate.setFormation(formation);
    publishPartyRoster(std::move(candidate));
}
}
