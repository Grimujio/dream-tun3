#pragma once
#include "../../story_checkpoint_fixture.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/content/battle_art_catalog.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <variant>
#include <vector>

namespace render_capture {
namespace battle_fixture {
constexpr std::uint32_t seed = 0x9e3779b9u;
constexpr std::uint16_t map = 512;
constexpr tt::FormationBattle formation{ 0 };

inline void require(bool condition, const char* message) {
    if(!condition) throw std::runtime_error(message);
}

inline tt::Json observation(const tt::BattleRuntime& battle) {
    tt::Json units = tt::Json::array(), events = tt::Json::array();
    for(const auto& unit : battle.state.units)
        units.push_back(
            { unit.active, unit.enemyId, unit.hp, unit.mp, unsigned(unit.ailment.kind()), unit.ailment.turns() });
    for(const auto& event : battle.settlementEvents()) {
        if(const auto* attack = std::get_if<tt::AttackSettlementEvent>(&event))
            events.push_back({ "attack", attack->actor, attack->actualTarget, attack->hit, attack->critical,
                               attack->baseDamage, attack->traitBonusDamage, attack->targetDefeated });
        else if(const auto* heal = std::get_if<tt::HealingSettlementEvent>(&event))
            events.push_back(
                { "heal", heal->caster, heal->target, unsigned(heal->source), heal->baseAmount, heal->bonusRestored });
        else if(const auto* skill = std::get_if<tt::SkillSettlementEvent>(&event))
            events.push_back({ "skill", skill->actor, skill->skill, skill->element });
        else if(const auto* trait = std::get_if<tt::EnemyTraitTriggerEvent>(&event))
            events.push_back({ "trait", trait->combatant, trait->traitId });
    }
    return { { "formation", battle.state.kind },
             { "choice", battle.state.choice },
             { "seed", seed },
             { "random", battle.random.snapshot() },
             { "phase", unsigned(battle.phase) },
             { "outcome", unsigned(battle.outcome) },
             { "elapsed", battle.elapsed },
             { "stage", unsigned(battle.actionStage()) },
             { "stage_frame", battle.actionStageFrames() },
             { "atb", battle.state.clock.meters },
             { "units", units },
             { "events", events },
             { "actions", battle.actionsCompleted },
             { "xp", battle.xpReward },
             { "gold", battle.goldReward } };
}

template <class Emit>
void capture(const char* name, tt::WorldSession& world, Emit& emit, unsigned command, bool confirm = false) {
    auto state = observation(world.battle());
    state["in_battle"] = world.battling();
    state["command"] = command;
    state["confirm"] = confirm;
    state["menu"] = unsigned(world.battleMenu().stage);
    state["audio"] = world.drainAudio();
    if(!world.battling()) {
        const auto field = world.observe();
        state["party"] = world.party().encode();
        state["party_gold"] = field.at("gold");
    }
    emit(name, world.render(), state.dump());
}

inline tt::BattlePrepared prepare(const tt::WorldSession& world, const tt::PartyRoster& party,
                                  tt::FormationBattle encounter) {
    std::vector<tt::BattleParticipant> participants;
    const auto seats = party.snapshot().formation;
    for(unsigned seat = 0; seat < tt::PartyRoster::activeCapacity; ++seat) {
        if(const auto id = seats.at(seat)) participants.push_back({ party.character(id), seat, party.isRear(id) });
    }
    tt::BattlePrepared prepared;
    prepared.random = tt::CombatRandom(seed);
    prepared.setup = world.battle().rules.prepareBattle(map, encounter, participants, prepared.random);
    return prepared;
}

template <class Emit> void opening(const tt::Content& content, const tt::PartyRoster& party, Emit& emit) {
    // The prepared WorldSession entry skips the opening. Record it using the same battle and HUD composition.
    tt::BattleSession session(content);
    session.begin({ map, formation, {} }, party, tt::CombatRandom(seed));
    const auto& battle = session.runtime();
    tt::InterfaceView hud(content);
    unsigned frames = 0;
    do {
        auto pixels = battle.render();
        auto state = observation(battle);
        state["audio"] = session.drainAudio();
        emit("battle-opening", hud.battle(tt::buildBattleHud(battle, {}), pixels), state.dump());
        if(battle.phase != tt::BattlePhase::Opening) break;
        session.step();
    } while(++frames < 250);
    require(battle.phase == tt::BattlePhase::Running, "Battle opening did not reach the running phase");
}

template <class Emit> void attack(const tt::Content& content, const tt::Json& checkpoint, Emit& emit) {
    auto world = tt::WorldSession::fromCheckpoint(content, checkpoint);
    auto party = world->party();
    for(const tt::CharacterId id : party.activeMembers()) {
        auto member = party.characterAtLevel(id, 5000);
        member.equipment = party.character(id).equipment;
        party.replaceRecord(id, member);
    }
    world->commitParty(party.snapshot());
    // A single-opponent encounter keeps the full attack and outcome within a short capture.
    auto prepared = prepare(*world, party, tt::FormationBattle{ 9 });
    // Hold opponents at their initial ATB while the player takes the first turn.
    for(unsigned slot = 4; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(0);
    world->beginPreparedBattle(prepared);
    const auto& battle = world->battle();
    capture("battle-attack", *world, emit, 0);
    for(unsigned frame = 0; frame < 500 && world->battling(); ++frame) {
        bool submitted = false;
        if(battle.phase == tt::BattlePhase::Running) {
            for(auto actor : battle.readyAllies()) {
                const auto target = battle.preferredTarget(actor, {});
                if(target && world->battleCommand({ actor, tt::BattleAttack{ *target } })) submitted = true;
            }
        }
        const bool confirm = battle.phase == tt::BattlePhase::Victory && frame % 5 == 0;
        world->step(confirm ? tt::InputActions(tt::InputAction::Confirm) : tt::InputActions{});
        capture("battle-attack", *world, emit, unsigned(submitted), confirm);
    }
    const auto& events = battle.settlementEvents();
    require(std::any_of(events.begin(), events.end(),
                        [](const auto& event) {
                            const auto* attack = std::get_if<tt::AttackSettlementEvent>(&event);
                            return attack && attack->hit && attack->baseDamage > 0;
                        }),
            "Battle capture did not complete a damaging attack");
    require(!world->battling() && battle.outcome == tt::BattlePhase::Victory,
            "Battle capture did not complete victory and return to the field");
}

template <class Emit>
void tactic(const tt::Content& content, const tt::Json& checkpoint, unsigned skill, const char* name, Emit& emit) {
    auto world = tt::WorldSession::fromCheckpoint(content, checkpoint);
    auto party = world->party();
    party.recruit(2);
    for(const tt::CharacterId id : { 1u, 2u }) {
        auto member = party.character(id);
        member.hp = 1;
        if(id == 1u) {
            member.mp = member.maxMp = 500;
            member.tactics.fill(std::uint8_t(skill));
        }
        party.replaceRecord(id, member);
    }
    world->commitParty(party.snapshot());
    auto prepared = prepare(*world, party, formation);
    for(unsigned slot = 0; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(0);
    if(skill == 4u) prepared.setup.units[1].ailment.apply(tt::CombatStatus::Poison, 20, 535);
    if(skill == 29u) {
        auto& enemy = prepared.setup.units[4];
        const auto* effect = content.battleArtCatalog()->skillEffect(skill);
        require(effect && enemy.active &&
                    std::find(effect->hiddenEnemies.begin(), effect->hiddenEnemies.end(), int(enemy.enemyId)) ==
                        effect->hiddenEnemies.end(),
                "Battle inspection fixture needs an enemy with visible statistics");
        enemy.hp = enemy.maxHp = 1000;
    }
    world->beginPreparedBattle(prepared);
    const auto& battle = world->battle();
    capture(name, *world, emit, 0);
    const auto targets = battle.rules.skillTargetPolicy(skill).candidates(battle.state, 0);
    require(!targets.empty() &&
                world->battleCommand({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, skill, targets.front() } }),
            "Battle capture tactic was rejected");
    bool sawEffect = false, sawPrelude = false, sawStatusWithPopups = false, sawInspection = false;
    for(unsigned frame = 0; frame < 800 && !battle.actionsCompleted; ++frame) {
        world->step();
        capture(name, *world, emit, frame == 0 ? skill : 0);
        sawEffect |= battle.view.activeSkillEffect() != 0;
        sawPrelude |= battle.view.summonPreludeActive();
        sawStatusWithPopups |=
            battle.state.units[1].ailment.present() && battle.view.popupKind(0) && battle.view.popupKind(1);
        sawInspection |= battle.view.activeSkillEffect() == 29 && !battle.view.activeInspectTraits().empty();
    }
    require(sawEffect && battle.actionsCompleted == 1 && !battle.view.activeSkillEffect() &&
                !battle.view.summonPreludeActive(),
            "Battle tactic effect did not play and clear");
    if(skill == 4u) require(sawStatusWithPopups, "Battle capture missed the status and healing overlay");
    if(skill == 29u) require(sawInspection, "Battle capture missed the inspection panel");
    if(skill == 65u) require(sawPrelude, "Battle capture missed the summon prelude");
}
} // namespace battle_fixture

template <class Emit> void battle(const tt::Content& content, Emit& emit) {
    const auto world = tt::test::stableNewGameSession(content);
    const auto checkpoint = world->checkpoint();
    battle_fixture::opening(content, world->party(), emit);
    battle_fixture::attack(content, checkpoint, emit);
    battle_fixture::tactic(content, checkpoint, 4, "battle-heal-status", emit);
    battle_fixture::tactic(content, checkpoint, 65, "battle-summon", emit);
    battle_fixture::tactic(content, checkpoint, 29, "battle-inspect", emit);
}
} // namespace render_capture
