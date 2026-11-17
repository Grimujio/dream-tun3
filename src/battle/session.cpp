#include "tt/battle/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void BattleSession::reset(){
    engine.refundItems();engine.state={};engine.phase=engine.outcome=BattlePhase::Inactive;engine.error.clear();engine.soundRequests.clear();
    pending=false;partyAtStart=Json{};participants={};participantCount=0;inventory=nullptr;enemyIds.clear();receipt.clear();plannedInventory.reset();plannedLoot.reset();engine.lootRewards.clear();
}
std::vector<uint16_t> BattleSession::drainSounds(){
    std::vector<uint16_t> events;
    events.swap(engine.soundRequests);
    return events;
}
void BattleSession::begin(uint16_t map,uint16_t argument,const PartyRoster& party,ReferenceRandom clock,uint8_t raster,OriginalInventory* inventory){
    std::array<CharacterId,4> selected{};
    std::copy_n(party.snapshot().formation.begin(),selected.size(),selected.begin());
    beginScripted(map,argument,party,selected,clock,raster,inventory);
}
void BattleSession::beginScripted(uint16_t map,uint16_t argument,const PartyRoster& party,const std::array<CharacterId,4>& selected,ReferenceRandom clock,uint8_t raster,OriginalInventory* inventory){
    if(pending)throw std::runtime_error("Previous battle has not been committed");
    const auto stamp=party.encode();
    // Validate rule/content identities against this session before preparing art
    // or allowing any mutable runtime state to change.
    PartyRoster validated(engine.rules);validated.decode(stamp);
    std::vector<BattleParticipant> selectedCharacters;
    std::set<CharacterId> used;
    for(size_t slot=0;slot<PartyRoster::activeCapacity;++slot){
        const auto id=selected[slot];
        if(!id)continue;
        if(!used.insert(id).second)throw std::runtime_error("Duplicate scripted battle participant");
        selectedCharacters.push_back({party.character(id),unsigned(slot),party.isRear(id)});
    }
    auto setup=engine.rules.prepareBattle(map,argument,selectedCharacters,clock,raster);
    std::array<CharacterId,4> bindings{};
    for(unsigned slot=0;slot<setup.clock.allyCount;++slot)bindings[slot]=setup.persistentCharacterIds[slot];
    const unsigned count=setup.clock.allyCount;
    std::vector<unsigned> enemies;for(unsigned i=0;i<setup.clock.enemyCount;++i)enemies.push_back(setup.units[i+4].id);
    engine.beginPrepared(std::move(setup),clock);
    if(inventory)engine.bindInventory(*inventory);
    this->inventory=inventory;enemyIds=std::move(enemies);receipt.clear();plannedInventory.reset();plannedLoot.reset();
    participants=bindings;participantCount=count;partyAtStart=stamp;pending=true;
}
void BattleSession::prepareLoot(const LootProgress& loot){
    if(plannedLoot||!pending||!inventory||engine.outcome!=BattlePhase::Victory||
       (engine.phase!=BattlePhase::Victory&&engine.phase!=BattlePhase::Finished))return;
    engine.refundItems();
    auto candidate=*inventory;auto progress=loot;
    std::vector<unsigned> defeated;
    for(unsigned i=0;i<enemyIds.size();++i)if(!engine.state.units[i+4].hp)defeated.push_back(enemyIds[i]);
    for(const auto& item:economy.roll(defeated,progress.random))progress.defer(item);
    for(const auto& item:economy.awardFirstWins(defeated,progress))progress.defer(item);
    auto awarded=progress.claim(candidate);
    inventoryAtPlan=inventory->snapshot();lootAtPlan=loot.encode();
    plannedInventory=std::move(candidate);plannedLoot=std::move(progress);receipt=std::move(awarded);
    engine.lootRewards=receipt;
}
void BattleSession::commit(PartyRoster& party,uint32_t& gold,LootProgress* loot){
    if(!pending || engine.phase!=BattlePhase::Finished || !engine.error.empty())
        throw std::runtime_error("Battle result is not ready to commit");
    if(party.encode()!=partyAtStart)throw std::runtime_error("Formal party changed during battle");
    if(engine.state.clock.allyCount!=participantCount)
        throw std::runtime_error("Invalid battle result state");
    auto candidate=party.snapshot();
    for(unsigned slot=0;slot<participantCount;++slot){
        const auto id=participants[slot];
        if(!id || engine.state.persistentCharacterIds[slot]!=id ||
           engine.state.party[slot].id!=engine.rules.characterCatalog().at(id).battleRuleId)
            throw std::runtime_error("Battle result character identity mismatch");
        auto record=engine.state.party[slot];record.id=uint8_t(id);
        candidate.records.at(id)=std::move(record);
    }
    const auto reward=engine.outcome==BattlePhase::Victory?uint64_t(engine.goldReward):0;
    const auto nextGold=uint32_t(std::min<uint64_t>(9999999u,uint64_t(gold)+reward));
    if(loot)prepareLoot(*loot);
    if(plannedLoot&&(!loot||!inventory||loot->encode()!=lootAtPlan||inventory->snapshot()!=inventoryAtPlan))
        throw std::runtime_error("Loot state changed after the battle receipt was prepared");
    party.restore(std::move(candidate)); // Full candidate validation before reward publication.
    if(plannedInventory)inventory->bag=plannedInventory->bag;
    if(plannedLoot)*loot=std::move(*plannedLoot);
    gold=nextGold;pending=false;
}
}
