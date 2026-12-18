#include "tt/battle/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
bool sameCombatData(const CharacterCombatData& left, const CharacterCombatData& right) {
    return left.id == right.id && left.level == right.level && left.intelligence == right.intelligence &&
           left.speed == right.speed && left.maxHp == right.maxHp && left.maxMp == right.maxMp &&
           left.strength == right.strength && left.defense == right.defense &&
           left.magicDefense == right.magicDefense && left.remainingXp == right.remainingXp && left.xp == right.xp &&
           left.bonusHp == right.bonusHp && left.bonusMp == right.bonusMp && left.equipmentHp == right.equipmentHp &&
           left.equipment == right.equipment && left.tactics == right.tactics &&
           left.recoveryQueue == right.recoveryQueue && left.recoveryCarry == right.recoveryCarry &&
           left.recoveryMeter == right.recoveryMeter;
}
}
void BattleSession::reset() {
    engine.refundItems();
    engine.view.end();
    engine.state = {};
    engine.phase = engine.outcome = BattlePhase::Inactive;
    engine.audioRequests.clear();
    pending = false;
    partyAtStart = Json{};
    participants = {};
    participantCount = 0;
    reserveParticipants.clear();
    engine.reserveParty.clear();
    inventory = nullptr;
    enemyIds.clear();
    plannedLoot.reset();
    engine.lootRewards.clear();
}
std::vector<PlaybackRequest> BattleSession::drainAudio() {
    std::vector<PlaybackRequest> events;
    events.swap(engine.audioRequests);
    return events;
}
void BattleSession::begin(const BattleRequest& request, const PartyRoster& party, CombatRandom seed,
                          Inventory* inventory) {
    if(pending) throw std::runtime_error("Previous battle has not been committed");
    engine.rules = CombatRules(content.combatCatalog(request.playthrough));
    const auto stamp = party.encode();
    // Validate rule/content identities against this session before preparing art
    // or allowing any mutable runtime state to change.
    PartyRoster validated(engine.rules, party.formationCapacity());
    validated.decode(stamp);
    std::array<CharacterId, PartyRoster::activeCapacity> selected{};
    if(request.seats)
        selected = *request.seats;
    else
        std::copy_n(party.snapshot().formation.begin(), selected.size(), selected.begin());
    std::vector<BattleParticipant> selectedCharacters;
    std::set<CharacterId> used;
    for(size_t slot = 0; slot < PartyRoster::activeCapacity; ++slot) {
        const auto id = selected[slot];
        if(!id) continue;
        if(!used.insert(id).second) throw std::runtime_error("Duplicate battle participant");
        selectedCharacters.push_back({ party.character(id), unsigned(slot), party.isRear(id) });
    }
    auto setup = engine.rules.prepareBattle(request.map, request.selection, selectedCharacters, seed, battleDifficulty);
    std::array<CharacterId, 4> bindings{};
    for(unsigned slot = 0; slot < setup.clock.allyCount; ++slot) bindings[slot] = setup.party[slot].id;
    const unsigned count = setup.clock.allyCount;
    std::vector<unsigned> enemies;
    for(unsigned i = 0; i < setup.clock.enemyCount; ++i) enemies.push_back(setup.units[i + 4].enemyId);
    engine.beginPrepared(std::move(setup), seed);
    reserveParticipants.clear();
    const auto& formation = party.snapshot().formation;
    const size_t partyLimit = party.partySlotCapacity();
    for(size_t slot = 0; slot < partyLimit; ++slot) {
        const auto id = formation[slot];
        if(id && !used.count(id)) {
            reserveParticipants.push_back(id);
            engine.reserveParty.push_back(party.character(id));
        }
    }
    if(inventory) engine.bindInventory(*inventory);
    this->inventory = inventory;
    enemyIds = std::move(enemies);
    plannedLoot.reset();
    participants = bindings;
    participantCount = count;
    partyAtStart = stamp;
    pending = true;
}
void BattleSession::beginPrepared(const PartyRoster& party, const BattlePrepared& prepared,
                                  Inventory* inventory) {
    if(pending) throw std::runtime_error("Previous battle has not been committed");
    engine.rules = CombatRules(content.combatCatalog(prepared.playthrough));
    const auto& setup = prepared.setup;
    if(!setup.clock.allyCount || setup.clock.allyCount > 4 || setup.clock.enemyCount > 4)
        throw std::runtime_error("Invalid prepared battle slot count");
    const auto stamp = party.encode();
    PartyRoster validated(engine.rules, party.formationCapacity());
    validated.decode(stamp);
    std::set<CharacterId> used;
    std::array<CharacterId, 4> bindings{};
    for(unsigned slot = 0; slot < setup.clock.allyCount; ++slot) {
        const auto& unit = setup.units.at(slot);
        const auto& record = setup.party.at(slot);
        if(!record.id || !used.insert(record.id).second || !unit.ally || !unit.active || unit.enemyId)
            throw std::runtime_error("Invalid prepared ally identity or slot");
        const auto& formal = validated.character(record.id);
        if(!sameCombatData(record, formal)) throw std::runtime_error("Prepared ally does not match the formal roster");
        if(unit.hp != formal.hp || unit.mp != formal.mp)
            throw std::runtime_error("Prepared ally resources do not match its record");
        bindings[slot] = record.id;
    }
    uint64_t gold = 0;
    for(unsigned slot = 4; slot < 4u + setup.clock.enemyCount; ++slot) {
        const auto& unit = setup.units.at(slot);
        if(unit.ally || !engine.rules.definitions().hasEnemy(unit.enemyId))
            throw std::runtime_error("Invalid prepared enemy identity or slot");
        const auto reward = engine.rules.enemy(unit.enemyId).goldReward;
        if(reward > UINT64_MAX - gold)
            throw std::runtime_error("Prepared battle total gold reward exceeds 64-bit range");
        gold += reward;
    }
    for(unsigned combatant = 0; combatant < setup.units.size(); ++combatant) {
        const auto& bound = setup.traitsFor(combatant).bindings();
        const auto capacity = setup.units[combatant].ally ? characterTraitCapacity : enemyTraitCapacity;
        if(bound.size() > capacity) throw std::runtime_error("Prepared combatant exceeds its trait capacity");
        std::set<uint16_t> unique;
        for(const auto id : bound)
            if(!engine.rules.definitions().trait(id) || !unique.insert(id).second)
                throw std::runtime_error("Prepared battle binds an unknown or duplicate trait");
    }
    for(const auto& memory : prepared.menuMemory) {
        if(memory.skill && !engine.rules.definitions().hasSkill(memory.skill))
            throw std::runtime_error("Prepared menu remembers an unknown skill");
        if(memory.targetSlot && *memory.targetSlot >= 8)
            throw std::runtime_error("Prepared menu target is outside battle slots");
    }
    std::vector<unsigned> enemies;
    for(unsigned slot = 4; slot < 4u + setup.clock.enemyCount; ++slot) enemies.push_back(setup.units[slot].enemyId);
    engine.beginPrepared(setup, prepared.random);
    reserveParticipants.clear();
    const auto& formation = party.snapshot().formation;
    const size_t partyLimit = party.partySlotCapacity();
    for(size_t slot = 0; slot < partyLimit; ++slot) {
        const auto id = formation[slot];
        if(id && !used.count(id)) {
            reserveParticipants.push_back(id);
            engine.reserveParty.push_back(party.character(id));
        }
    }
    engine.menuMemory = prepared.menuMemory;
    if(inventory) engine.bindInventory(*inventory);
    this->inventory = inventory;
    enemyIds = std::move(enemies);
    plannedLoot.reset();
    participants = bindings;
    participantCount = setup.clock.allyCount;
    partyAtStart = stamp;
    pending = true;
}
void BattleSession::prepareLoot(const LootProgress& loot) {
    if(plannedLoot || !pending || !inventory || engine.outcome != BattlePhase::Victory ||
       (engine.phase != BattlePhase::Victory && engine.phase != BattlePhase::Finished))
        return;
    engine.refundItems();
    std::vector<unsigned> defeated;
    for(unsigned i = 0; i < enemyIds.size(); ++i)
        if(!engine.state.units[i + 4].hp) defeated.push_back(enemyIds[i]);
    auto plan = economy.prepareVictoryLoot(defeated, *inventory, loot);
    engine.lootRewards = std::move(plan.receipt);
    plannedLoot = std::move(plan);
}
uint64_t BattleSession::settle(PartyRoster& party, LootProgress* loot, BattleExit exit) {
    if(!pending || engine.phase != BattlePhase::Finished)
        throw std::runtime_error("Battle result is not ready to commit");
    if(party.encode() != partyAtStart) throw std::runtime_error("Formal party changed during battle");
    if(engine.state.clock.allyCount != participantCount) throw std::runtime_error("Invalid battle result state");
    if(engine.reserveParty.size() != reserveParticipants.size())
        throw std::runtime_error("Invalid battle reserve result state");
    std::set<CharacterId> expectedIds;
    for(unsigned slot = 0; slot < participantCount; ++slot) {
        if(!participants[slot] || !expectedIds.insert(participants[slot]).second)
            throw std::runtime_error("Battle result character identity mismatch");
    }
    for(const auto id : reserveParticipants) {
        if(!id || !expectedIds.insert(id).second)
            throw std::runtime_error("Battle reserve character identity mismatch");
    }
    std::set<CharacterId> actualIds;
    auto candidate = party.snapshot();
    for(unsigned slot = 0; slot < participantCount; ++slot) {
        auto record = engine.state.participantRecord(slot);
        if(!record.id || !actualIds.insert(record.id).second || !expectedIds.count(record.id))
            throw std::runtime_error("Battle result character identity mismatch");
        if(exit == BattleExit::Field && engine.state.units[slot].down()) record.hp = 1;
        candidate.records.at(record.id) = record;
    }
    for(const auto& record : engine.reserveParty) {
        if(!record.id || !actualIds.insert(record.id).second || !expectedIds.count(record.id))
            throw std::runtime_error("Battle reserve character identity mismatch");
        candidate.records.at(record.id) = record;
    }
    const bool victory = engine.outcome == BattlePhase::Victory;
    if(victory && inventory) {
        if(!loot) throw std::runtime_error("Victory settlement requires loot progress");
        prepareLoot(*loot);
        plannedLoot->verify(*inventory, *loot);
    }
    party.restore(std::move(candidate));
    if(victory && inventory) std::move(*plannedLoot).publish(*inventory, *loot);
    pending = false;
    plannedLoot.reset();
    reserveParticipants.clear();
    engine.reserveParty.clear();
    return victory ? engine.goldReward : 0;
}
}
