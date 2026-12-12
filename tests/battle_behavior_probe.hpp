#pragma once
#include "tt/content/audio_requests.hpp"
#include "tt/characters/character_record.hpp"
#include "character_test_records.hpp"

namespace tt::test {
inline uint32_t battlePixelCrc(const std::vector<uint32_t>& pixels){
    std::string bytes;bytes.reserve(pixels.size()*4);
    for(auto pixel:pixels)for(unsigned shift:{0u,8u,16u,24u})bytes.push_back(char(pixel>>shift));
    return checksum32(bytes);
}
inline Json battleState(const BattleRuntime& battle){
    const auto& state=battle.state;const auto& clock=state.clock;
    Json units=Json::array(),party=Json::array();
    for(unsigned slot=0;slot<state.party.size();++slot)party.push_back(state.participantRecord(slot));
    for(const auto& unit:state.units)units.push_back(Json::array({unit.ally,unit.active,unit.enemyId,unit.rear,unit.guarding,unit.down(),unit.escaped(),unit.unavailable(),unsigned(unit.ailment.kind()),unit.ailment.turns(),
        unit.attackBoost,unit.attackWeaken,unit.defenseBoost,unit.defenseWeaken,unit.haste,unit.slow,unit.type,unit.hp,unit.mp,unit.ailment.icon()}));
    Json paused=Json::array(),ready=Json::array(),queued=Json::array();
    for(unsigned slot=0;slot<8;++slot){paused.push_back(clock.paused(slot));ready.push_back(clock.ready(slot));queued.push_back(clock.queued(slot));}
    return { { "phase", unsigned(battle.phase) },
             { "outcome", unsigned(battle.outcome) },
             { "elapsed", battle.elapsed },
             { "completed", battle.actionsCompleted },
             { "gold", battle.goldReward },
             { "xp", battle.xpReward },
             { "random", battle.random.snapshot() },
             { "sounds", battle.audioRequests },
             { "party", party },
             { "identities", state.characterOrder() },
             { "units", units },
             { "x", state.x },
             { "y", state.y },
             { "kind", state.kind },
             { "choice", state.choice },
             { "music", state.music },
             { "clock",
               { { "rates", clock.rates },
                 { "fractions", clock.fractions },
                 { "meters", clock.meters },
                 { "queue", clock.queueRanks },
                 { "ready_ranks", clock.readyRanks },
                 { "ally_count", clock.allyCount },
                 { "enemy_count", clock.enemyCount },
                 { "disabled", paused },
                 { "ready", ready },
                 { "selected", queued },
                 { "next_queue", clock.nextQueueRank },
                 { "next_ready", clock.nextReadyRank },
                 { "half_time", clock.halfTime },
                 { "menu_open", clock.menuOpen } } },
             { "frames", battle.view.actorFrames() },
             { "offset_x", battle.view.actorOffsetX() },
             { "offset_y", battle.view.actorOffsetY() },
             { "flash", battle.view.actorFlashes() },
             { "flash_white", battle.view.actorWhiteFlashes() },
             { "palette", battle.view.colors() },
             { "party_palette", battle.view.partyColors() },
             { "view_sounds", battle.view.soundRequests },
             { "stage", unsigned(battle.actionStage()) },
             { "ticks", battle.actionStageFrames() } };
}
inline std::vector<BattleCommand> physicalCommands(const BattleRuntime& battle){
    std::vector<BattleCommand> commands;
    unsigned target=4;
    while(target<8 && (!battle.state.units[target].active || !battle.state.units[target].hp || (battle.state.units[target].outOfFight())))++target;
    if(target<8)for(auto actor:battle.readyAllies())commands.push_back({actor,tt::BattleAttack{target}});
    return commands;
}
inline std::vector<Character> battleRecords(const CombatRules& rules,const Json& input){
    auto records=characterRecords(rules);
    if(input.contains("level"))for(auto& record:records)record=rules.createCharacter(record.id,input.at("level"));
    return records;
}
}
