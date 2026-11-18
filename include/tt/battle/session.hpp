#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/original_battle.hpp"
#include "tt/economy.hpp"

namespace tt {
// A fight takes its participants from the formal roster, never scene instances.
// Four ally/enemy slots remain fixed while persistent records can exceed eight.
class BattleSession {
public:
    explicit BattleSession(const Content& content):engine(content),economy(content){}
    void reset();
    void begin(uint16_t map,uint16_t argument,const PartyRoster& party,ReferenceRandom clock,uint8_t raster,OriginalInventory* inventory=nullptr);
    // The story enlists explicit participants before this boundary; their formal
    // formation slots remain independent of the four battle seats.
    void beginScripted(uint16_t map,uint16_t argument,const PartyRoster& party,const std::array<CharacterId,4>& participants,ReferenceRandom clock,uint8_t raster,OriginalInventory* inventory=nullptr);
    const OriginalBattle& runtime() const {return engine;}
    bool command(const BattleCommand& command,bool defer=false){return engine.command(command,defer);}
    bool commandItem(unsigned actor,unsigned target,unsigned bagSlot,bool defer=false){return engine.commandItem(actor,target,bagSlot,defer);}
    void finishMenuCommand(){engine.finishMenuCommand();}
    void step(uint8_t pressed=0){engine.step(pressed);}
    void setHalfTime(bool enabled){engine.state.clock.halfTime=enabled;}
    std::vector<uint16_t> drainSounds();
    void commit(PartyRoster& party,uint32_t& gold,LootProgress* loot=nullptr);
    void prepareLoot(const LootProgress& loot);
    const Economy& catalog() const {return economy;}
    const std::vector<LootLine>& lootReceipt() const {return receipt;}
private:
    friend class BattleInteraction;
    OriginalBattle engine;
    Economy economy;
    OriginalInventory* inventory=nullptr;
    std::vector<unsigned> enemyIds;
    std::vector<LootLine> receipt;
    std::optional<OriginalInventory> plannedInventory;
    std::optional<LootProgress> plannedLoot;
    Json inventoryAtPlan,lootAtPlan;
    Json partyAtStart;
    std::array<CharacterId,4> participants{};
    unsigned participantCount=0;
    bool pending=false;
};
}
