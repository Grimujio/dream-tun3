#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/battle/battle.hpp"
#include "tt/inventory/economy.hpp"

namespace tt {
struct BattleRequest {
    uint16_t map;
    BattleSelection selection;
    // Explicit seats snapshot an alternate order; character state and rows come from the live roster.
    std::optional<std::array<CharacterId, PartyRoster::activeCapacity>> seats;
    unsigned playthrough = 1;
};
struct BattlePrepared {
    CombatSetup setup;
    CombatRandom random;
    std::array<BattleMenuMemory, 4> menuMemory{};
    unsigned playthrough = 1;
};
enum class BattleExit { Field, GameOver };
// A fight takes its participants from the formal roster, never scene instances.
// Four ally/enemy slots remain fixed while the formal roster capacity is data-driven.
class BattleSession {
public:
    explicit BattleSession(const Content& content, BattlePresentationDriver* driver = nullptr)
        : engine(content, driver), economy(content.economy()), content(content) {}
    void reset();
    void begin(const BattleRequest& request, const PartyRoster& party, CombatRandom seed,
               Inventory* inventory = nullptr);
    void beginPrepared(const PartyRoster& party, const BattlePrepared& prepared,
                       Inventory* inventory = nullptr);
    const BattleRuntime& runtime() const { return engine; }
    bool command(const BattleCommand& command, bool defer = false) { return engine.command(command, defer); }
    bool commandItem(unsigned actor, unsigned target, InventoryEntryReference entry, bool defer = false) {
        return engine.commandItem(actor, target, entry, defer);
    }
    void finishMenuCommand() { engine.finishMenuCommand(); }
    void step(InputActions pressed = {}) { engine.step(pressed); }
    void setHalfTime(bool enabled) { engine.state.clock.halfTime = enabled; }
    void setDifficulty(BattleDifficulty mode) { battleDifficulty = mode; }
    BattleDifficulty difficulty() const { return battleDifficulty; }
    SoundCommand soundCommand(SoundSignal signal) const { return content.soundCommand(signal); }
    std::vector<PlaybackRequest> drainAudio();
    uint64_t settle(PartyRoster& party, LootProgress* loot = nullptr, BattleExit exit = BattleExit::Field);
    void prepareLoot(const LootProgress& loot);
    const std::vector<LootLine>& lootReceipt() const { return engine.lootRewards; }

private:
    friend class BattleInteraction;
    BattleRuntime engine;
    const Economy& economy;
    const Content& content;
    Inventory* inventory = nullptr;
    std::vector<unsigned> enemyIds;
    std::optional<VictoryLootPlan> plannedLoot;
    Json partyAtStart;
    std::array<CharacterId, 4> participants{};
    unsigned participantCount = 0;
    std::vector<CharacterId> reserveParticipants;
    bool pending = false;
    BattleDifficulty battleDifficulty = BattleDifficulty::Easy;
};
}
