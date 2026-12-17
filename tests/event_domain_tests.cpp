#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "story_checkpoint_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include "story_test_fixture.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <stdexcept>

namespace tt {
struct EventScenarioObservation {
    static auto sequence(const WorldSession& world) { return world.effects.sequence().commands(0x4c); }
    static bool falling(const WorldSession& world) { return world.effects.fallingEffect().active; }
    static bool narration(const WorldSession& world) { return world.narration.active; }
    static bool credits(const WorldSession& world) { return world.credits.active; }
    static bool sharesStory(const WorldSession& a, const WorldSession& b) {
        return &a.story == &b.story && &a.worldMaps == &b.worldMaps;
    }
};
}

namespace {
using namespace tt;
void check(bool ok, const char* text);
template <class Action> void rejects(Action action);
// The presentation mask is the production field filter; the tests copy the
// surviving actors into a scene view so identity lookups read like rendering.
SceneActors presentedActors(const WorldSession& world) {
    SceneActors scene = world.sceneActors();
    const auto& mask = world.presentationMask();
    const auto snapshot = scene.snapshot();
    if(mask.size() != snapshot.actors.size()) throw std::runtime_error("Presentation mask size mismatch");
    SceneActorSnapshot filtered;
    for(size_t index = 0; index < snapshot.actors.size(); ++index)
        if(mask[index]) filtered.actors.push_back(snapshot.actors[index]);
    scene.restore(std::move(filtered));
    return scene;
}
struct EventFixture {
    static const SceneActor& leader(const WorldSession& world) {
        return world.sceneActors().actor("party/" + std::to_string(world.party().activeMembers().front()));
    }
    static void message(WorldSession& world) {
        action(world, { { "op", "message" }, { "dialogue", "fixture.message" } });
    }
    static std::string action(WorldSession& w, Json input) {
        std::string next = input.value("next", std::string());
        bool immediate = false, handled = false;
        auto typed = tt::test::instruction(input);
        std::visit(
            [&](const auto& operation) {
                using Type = std::decay_t<decltype(operation)>;
                if constexpr(std::is_same_v<Type, tt::EventInstruction>)
                    handled = w.executeEventAction(operation, next);
                else if constexpr(std::is_same_v<Type, tt::SceneInstruction>)
                    handled = w.executeSceneAction(operation, immediate);
            },
            typed);
        if(!handled) throw std::runtime_error("Unknown component action: " + input.dump());
        return next;
    }
    static void scene(WorldSession& world, unsigned map, unsigned visual) {
        action(world, { { "op", "prepare_scene" }, { "map", map }, { "visual", visual } });
        action(world, { { "op", "commit_scene" } });
    }
    static void fieldEncounterTransition(const Content& content) {
        auto session = test::stableNewGameSession(content);
        scene(*session, 512, 512);
        auto checkpoint = session->checkpoint();
        const auto enemies = session->observe().at("field").at("actors");
        const auto enemy =
            std::find_if(enemies.begin(), enemies.end(), [](const auto& actor) { return actor.at("active") == true; });
        if(enemy == enemies.end()) throw std::runtime_error("Yellow Turban field has no active enemy");
        checkpoint = test::faceLeader(std::move(checkpoint), enemy->at("x"), enemy->at("y"));
        auto encounter = WorldSession::fromCheckpoint(content, checkpoint);
        const auto palette = encounter->observe().at("live_palette");
        encounter->step();
        if(!encounter->battling() || encounter->battle().phase != BattlePhase::Opening)
            throw std::runtime_error("Yellow Turban field contact exposed an intermediate field frame");
        if(encounter->observe().at("live_palette") != palette)
            throw std::runtime_error("Yellow Turban field contact blackened the scene before battle");
        encounter->render();
    }
    static void battleExitHealth(const Content& content, bool gameOver) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        scene(w, 512, 512);
        // Isolated Yellow Turban battle with level-5000 Guan Yu and Zhang Fei.
        auto party = w.party();
        for(CharacterId id : { 2u, 3u }) {
            party.recruit(id);
            party.replaceRecord(id, party.characterAtLevel(id, 5000));
        }
        if(gameOver) {
            for(const CharacterId id : { 1u, 2u, 3u }) {
                auto record = party.character(id);
                record.hp = 0;
                party.replaceRecord(id, record);
            }
        } else {
            auto fallen = party.character(2);
            fallen.hp = 0;
            party.replaceRecord(2, fallen);
        }
        w.commitParty(party.snapshot());
        std::vector<BattleParticipant> participants;
        for(unsigned slot = 0; slot < 4; ++slot) {
            const auto id = party.snapshot().formation[slot];
            if(id) participants.push_back({ party.character(id), slot, party.isRear(id) });
        }
        BattlePrepared prepared;
        prepared.setup = CombatRules(content.combatCatalog())
                             .prepareBattle(512, tt::FormationBattle{ 0 }, participants, prepared.random);
        for(unsigned slot = 4; slot < 4u + prepared.setup.clock.enemyCount; ++slot) {
            prepared.setup.units[slot].hp = 1;
            prepared.setup.clock.pause(slot);
        }
        if(!gameOver) {
            prepared.setup.units[1].knockOut();
            prepared.setup.clock.remove(1);
            prepared.setup.clock.markReady(0);
        } else
            for(unsigned slot = 4; slot < 4u + prepared.setup.clock.enemyCount; ++slot)
                prepared.setup.clock.markReady(slot);
        if(gameOver)
            for(unsigned slot = 0; slot < prepared.setup.clock.allyCount; ++slot) {
                prepared.setup.units[slot].knockOut();
                prepared.setup.clock.remove(slot);
            }
        w.beginPreparedBattle(prepared);
        const auto outcome = gameOver ? BattlePhase::Defeat : BattlePhase::Victory;
        bool resultShown = false;
        const auto& battle = w.battle();
        for(unsigned tick = 0; tick < 10000 && w.battling(); ++tick) {
            if(!gameOver) {
                unsigned target = 4;
                while(target < 8 && (!battle.state.units[target].active || !battle.state.units[target].hp ||
                                     battle.state.units[target].outOfFight()))
                    ++target;
                if(target < 8)
                    for(const auto actor : battle.readyAllies()) w.battleCommand({ actor, BattleAttack{ target } });
            }
            w.step(tick % 17 ? InputActions{} : InputAction::Confirm);
            if(w.battling() && battle.phase == outcome) {
                resultShown = true;
                if(battle.state.units[1].hp != 0)
                    throw std::runtime_error("Yellow Turban results revived a fallen ally while still on screen");
            }
        }
        if(!resultShown || w.battling() || w.finished() != gameOver || battle.state.units[1].hp != 0 ||
           w.party().character(2).hp != (gameOver ? 0 : 1))
            throw std::runtime_error(
                "Yellow Turban battle exit published the wrong fallen ally HP; gameOver=" +
                std::to_string(gameOver ? 1 : 0) + ", resultShown=" + std::to_string(resultShown ? 1 : 0) +
                ", battling=" + std::to_string(w.battling() ? 1 : 0) + ", finished=" +
                std::to_string(w.finished() ? 1 : 0) + ", unitHp=" + std::to_string(battle.state.units[1].hp) +
                ", recordHp=" + std::to_string(w.party().character(2).hp) + ", phase=" +
                std::to_string(unsigned(battle.phase)) + ", outcome=" + std::to_string(unsigned(battle.outcome)));
        if(gameOver) {
            const auto cycle = w.playthrough();
            rejects([&] { w.startNextCycle(); });
            check(w.playthrough() == cycle, "Defeat advanced the playthrough");
        }
    }
    static void dialoguePacing(const Content& content) {
        for(unsigned mask : { 1u, 2u }) {
            auto world = test::stableNewGameSession(content);
            action(*world, { { "op", "message" }, { "dialogue", "fixture.speed" + std::to_string(mask) } });
            for(unsigned tick = 0; tick < 14 && world->message().glyphs.empty(); ++tick) world->step();
            // The first eligible tick is even. The mask affects the second tick immediately.
            for(size_t tick = 0; tick < 12; ++tick) {
                const size_t expected = mask == 1 ? tick + 1 : (tick / 2 + 1) * 2;
                check(world->message().glyphs.size() == expected, "Dialogue speed mask changed its frame cadence");
                world->step(tick == 2 ? InputActions(InputAction::Confirm) : InputActions{});
            }
        }
        for(auto answer : { InputAction::North, InputAction::South }) {
            auto world = test::stableNewGameSession(content);
            const auto key = variables(*world).begin().key();
            program(*world, "component.prompt");
            for(unsigned tick = 0; tick < 150 && !world->message().waiting; ++tick) world->step();
            check(world->message().waiting && world->message().glyphs.size() == 48, "Choice skipped the first page");
            world->step(InputAction::Cancel);
            check(world->message().waiting, "Cancel unexpectedly advanced a dialogue page");
            world->step(InputAction::Confirm);
            for(unsigned tick = 0; tick < 100 && !world->message().choice; ++tick) world->step();
            check(world->message().choice && world->message().glyphs.size() == 64, "Choice lost the last page");
            world->step(answer);
            world->step(InputAction::Cancel);
            check(world->message().choice, "Cancel unexpectedly submitted a choice");
            world->step(InputAction::Confirm);
            for(unsigned tick = 0; tick < 20 && running(*world); ++tick) world->step();
            check(!running(*world) && variables(*world).at(key) == (answer == InputAction::North ? 1 : 2),
                  "Choice took the wrong exit");
        }
        for(bool scripted : { false, true }) {
            auto session = test::stableNewGameSession(content);
            if(scripted)
                action(*session, { { "op", "message" }, { "dialogue", "fixture.pacing" } });
            else {
                auto checkpoint = session->checkpoint();
                auto actors = session->sceneActors();
                actors.place({ "fixture.pacing", SceneActorReference::npc(2),
                               ScenePosition{ 32, 32, ActorFacing::North, 0, false, std::nullopt, "fixture.pacing" } });
                checkpoint.at("scene") = actors.encode();
                checkpoint = test::faceLeader(std::move(checkpoint), 32, 0);
                session = WorldSession::fromCheckpoint(content, checkpoint);
                session->step(InputAction::Confirm);
            }
            auto& world = *session;
            if(!world.talking()) throw std::runtime_error("Pacing dialogue did not open");
            for(unsigned i = 0; i < 9; ++i) world.step();
            if(world.message().glyphs.size()) throw std::runtime_error("Dialogue opening timing changed");
            for(unsigned i = 0; i < 8; ++i) world.step();
            if(world.message().glyphs.size() != size_t(scripted ? 4 : 16))
                throw std::runtime_error("Dialogue reveal is not twice the original rate");
            if(!scripted) {
                for(unsigned i = 0; i < 80; ++i) world.step();
                if(world.message().glyphs.size() != 48 || !world.message().waiting)
                    throw std::runtime_error("Faster text skipped the page barrier");
            }
        }
    }
    static std::vector<uint32_t> worldMapControls(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        w.step(tt::InputAction::WorldMap);
        if(!w.viewingWorldMap() || w.freeToMove() || w.canSave())
            throw std::runtime_error("World map did not open from town");
        const auto image = w.render();
        const auto before = w.observe();
        for(unsigned i = 0; i < 10; ++i) {
            w.render();
            w.step(tt::InputAction::WorldMap);
        }
        if(w.render() != image || w.observe() != before) throw std::runtime_error("World continued while viewing map");
        w.step(tt::InputActions{});
        w.step(tt::InputAction::Cancel);
        if(w.viewingWorldMap() || !w.freeToMove()) throw std::runtime_error("Cancel failed to restore field control");
        scene(w, 0, 0);
        const auto original = w.sceneActors().encode();
        w.step(tt::InputActions{});
        w.step(tt::InputAction::WorldMap);
        if(!w.viewingWorldMap() || w.render() == image) throw std::runtime_error("Outdoor position marker is missing");
        const auto outdoor = w.render();
        w.step(tt::InputActions{});
        w.step(tt::InputAction::WorldMap);
        if(w.viewingWorldMap() || w.sceneActors().encode() != original)
            throw std::runtime_error("Map toggle changed actors");
        return outdoor;
    }
    static void andingCast(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        w.startEvent({ u8"主线/曹袁交界关隘一·夏侯渊为曹操寻仇" });
        for(unsigned i = 0; i < 3000; ++i) {
            w.step(i % 17 ? tt::InputActions{} : tt::InputAction::Confirm);
            if(w.talking() && w.eventNode() == u8"主线/曹袁交界关隘一·夏侯渊为曹操寻仇/迎战夏侯渊") break;
        }
        if(!w.talking()) throw std::runtime_error("Anding dialogue fixture failed");
        const auto guest = w.sceneActors().forRole(SceneActorSource::Story, u8"客人");
        if(!guest || w.sceneActors().actor(*guest).reference.id != 28 ||
           w.sceneActors().forRole(SceneActorSource::Story, u8"场景人物1"))
            throw std::runtime_error("Anding guard was not removed for Xiahou Yuan");
        for(const auto& actor : w.sceneActors().snapshot().actors)
            if(actor.reference.kind == SceneActorKind::Npc && actor.position.x == 160 && actor.position.y == 192 &&
               actor.name != *guest)
                throw std::runtime_error("Another NPC obscures Xiahou Yuan");
    }
    static void fieldFollowers(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& world = *session;
        action(world, { { "op", "recruit_character" }, { "value", 2 }, { "inherit_leader", true } });
        action(world, { { "op", "recruit_character" }, { "value", 8 }, { "inherit_leader", true } });
        const auto checkLeaderOnly = [&] {
            const auto presented = presentedActors(world);
            for(const auto& actor : presented.snapshot().actors)
                if(actor.source == SceneActorSource::Party && actor.reference.id != 1)
                    throw std::runtime_error("Field view draws companions through the leader");
        };
        checkLeaderOnly();
        const auto origin = leader(world).position;
        const std::array<InputAction, 4> keys = { InputAction::East, InputAction::West, InputAction::South,
                                                  InputAction::North };
        const std::array<int, 4> dx = { 1, -1, 0, 0 }, dy = { 0, 0, 1, -1 };
        size_t direction = 0;
        for(; direction < keys.size(); ++direction) {
            const int x = origin.x / 32 + dx[direction], y = origin.y / 32 + dy[direction];
            const auto* tile = world.terrainCell(x, y);
            if(tile && tile->walkable() && !world.npcOccupiesCell(x, y) &&
               !world.mapTrigger(x, y, MapTriggerKind::Step))
                break;
        }
        if(direction == keys.size()) throw std::runtime_error("Field follower fixture has no valid step");
        world.step(keys.at(direction));
        for(unsigned frame = 0; frame < 32 && !world.freeToMove(); ++frame) world.step();
        for(const auto& actor : world.sceneActors().snapshot().actors)
            if(actor.followsParty)
                if(actor.position.x != origin.x + 32 * dx[direction] ||
                   actor.position.y != origin.y + 32 * dy[direction])
                    throw std::runtime_error("Field walking left a member behind");
        checkLeaderOnly();
        scene(world, 262, 269);
        const auto entry = leader(world).position;
        for(const auto& actor : world.sceneActors().snapshot().actors)
            if(actor.followsParty)
                if(actor.position.x != entry.x || actor.position.y != entry.y)
                    throw std::runtime_error("Map entry left a follower at the old map position");
    }
    static void regroupedPartyKeepsStagedEndpoint(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        auto party = w.party();
        for(CharacterId id : { 2u, 3u }) party.recruit(id);
        w.commitParty(party.snapshot());
        const auto role = content.storyCatalog()->partyRoles().at(0);
        const auto before = leader(w).position;
        action(w, { { "op", "stage_roles" },
                    { "actors", Json::array({ { { "actor", role },
                                                { "reference", { { "kind", "character" }, { "id", 1 } } },
                                                { "position", { before.x, before.y, 0 } },
                                                { "facing", 0 },
                                                { "conversation", "" } } }) } });
        action(w, { { "op", "position_actor" }, { "actor", role }, { "x", before.x + 32 }, { "y", before.y } });
        action(w, { { "op", "set_pose" }, { "actor", role }, { "pose", 4 } });
        action(w, { { "op", "restore_party" } });
        if(w.sceneActors().forRole(SceneActorSource::Story, role))
            throw std::runtime_error("Party regroup kept the staged leader active");
        for(const auto& actor : w.sceneActors().snapshot().actors) {
            if(actor.source != SceneActorSource::Party || (!actor.followsParty && actor.role != role)) continue;
            const auto& at = actor.position;
            if(at.x != before.x + 32 || at.y != before.y || at.pose() != 4 || at.heading.has_value())
                throw std::runtime_error("Party regroup lost the staged leader endpoint or facing");
        }
    }
    static void zhangLiaoEntrance(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto party = session->party();
        for(const CharacterId id : { 2u, 3u }) {
            party.recruit(id);
            party.replaceRecord(id, party.characterAtLevel(id, 5000));
        }
        session->commitParty(party.snapshot());
        const auto origin = leader(*session).position;
        auto candidate = test::faceLeader(session->checkpoint(), origin.x, origin.y);
        auto world = WorldSession::fromCheckpoint(content, candidate);
        auto& w = *world;
        w.startEvent({ u8"主线/曹袁交界关隘三·张辽拦阻关羽出关" });
        bool first = false, second = false;
        for(unsigned frame = 0; frame < 16000; ++frame) {
            if(w.battling())
                for(const auto actor : w.battle().readyAllies())
                    if(const auto target = w.battle().preferredTarget(actor, {}))
                        w.battleCommand({ actor, BattleAttack{ *target } });
            w.step(frame % 17 ? InputActions{} : InputAction::Confirm);
            if(w.talking() && (w.eventNode() == u8"主线/曹袁交界关隘三·张辽拦阻关羽出关/关羽上前应答" ||
                               w.eventNode() == u8"主线/曹袁交界关隘三·张辽拦阻关羽出关/迎战张辽")) {
                const auto scene = presentedActors(w);
                const auto visibleRole = [&](const std::string& role) {
                    for(const auto source : { SceneActorSource::Story, SceneActorSource::Map, SceneActorSource::Party })
                        if(const auto name = scene.forRole(source, role)) return name;
                    return std::optional<std::string>{};
                };
                const auto guardName = visibleRole(u8"场景人物1");
                const auto generalName = visibleRole(u8"同伴5");
                if(!guardName || !generalName) throw std::runtime_error("Zhang Liao scene cast is missing");
                const auto& guard = scene.actor(*guardName);
                const auto& general = scene.actor(*generalName);
                if(guard.reference.kind != SceneActorKind::Npc || guard.reference.id != 8 || guard.position.x != 128 ||
                   guard.position.y != 192 || general.reference.kind != SceneActorKind::Npc ||
                   general.reference.id != 27 || general.position.x != 160)
                    throw std::runtime_error("Zhang Liao entrance lost the general or moving soldier");
                if(w.eventNode() == u8"主线/曹袁交界关隘三·张辽拦阻关羽出关/关羽上前应答") {
                    if(general.position.y != 160)
                        throw std::runtime_error("Zhang Liao first entrance position differs");
                    first = true;
                } else {
                    if(general.position.y != 192) throw std::runtime_error("Zhang Liao approach did not complete");
                    second = true;
                }
                w.render();
            }
            if(first && second && w.freeToMove()) break;
        }
        const auto roles = Json(content.storyCatalog()->partyRoles().at(0));
        if(!first || !second || !w.canSave() ||
           w.checkpoint().at("field").at("presented_party_roles") != Json::array({ roles }))
            throw std::runtime_error("Zhang Liao scene failed to restore field presentation");
    }
    // Lingyun Pass (大地图·士兵剧情): after the soldier lets the party through, the
    // staged companion leaves and the staged leader walks on. The original script
    // has no restore_party before that walk.
    static void stagedLeaderWalksOn(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto party = session->party();
        party.recruit(3);
        session->commitParty(party.snapshot());
        const auto origin = leader(*session).position;
        auto world = WorldSession::fromCheckpoint(content, test::faceLeader(session->checkpoint(), origin.x, origin.y));
        auto& w = *world;
        w.startEvent({ u8"主线/曹袁交界关隘一·守关士兵验袁绍书信" });
        const auto leaderRole = content.storyCatalog()->partyRoles().at(0);
        int northernmost = 224;
        unsigned departures = 0;
        for(unsigned frame = 0; frame < 16000 && !w.freeToMove(); ++frame) {
            w.step(frame % 17 ? InputActions{} : InputAction::Confirm);
            const auto scene = presentedActors(w);
            const auto staged = scene.forRole(SceneActorSource::Story, leaderRole);
            if(!staged) continue;
            const auto& actor = scene.actor(*staged);
            if(actor.reference.kind != SceneActorKind::Character || actor.reference.id != 1)
                throw std::runtime_error("Lingyun Pass staged leader is not Liu Bei");
            for(const auto& other : scene.snapshot().actors) {
                if(other.source == SceneActorSource::Party)
                    throw std::runtime_error("Field party instance shows through the Lingyun Pass cast");
                if(other.reference.kind == SceneActorKind::Character && other.reference.id == 3 &&
                   scene.forRole(SceneActorSource::Story, u8"同伴2") != other.name)
                    throw std::runtime_error("Zhang Fei stayed on screen after the staged companion left");
            }
            if(scene.forRole(SceneActorSource::Story, u8"同伴2")) continue;
            ++departures;
            northernmost = std::min(northernmost, actor.position.y);
        }
        const auto roles = Json(content.storyCatalog()->partyRoles().at(0));
        if(!departures || northernmost >= 224 || !w.freeToMove() || !w.canSave() ||
           w.checkpoint().at("field").at("presented_party_roles") != Json::array({ roles }))
            throw std::runtime_error("Lingyun Pass leader did not walk on after its companion left");
    }
    // While a cast stands for the party the party instances are off stage, and a
    // party role names a staged actor only. That holds until restore_party, even
    // after the staged leader itself has left.
    static void castStandsForTheParty(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        auto party = w.party();
        party.recruit(2);
        party.recruit(3);
        w.commitParty(party.snapshot());
        const auto& roles = content.storyCatalog()->partyRoles();
        const auto leaderRole = roles.at(0), companion = roles.at(1), absent = roles.at(2);
        const auto unstagedMember = w.sceneActors().actor("party/3").position;
        const auto offStage = [&] {
            unsigned staged = 0;
            const auto presented = presentedActors(w);
            for(const auto& actor : presented.snapshot().actors) {
                if(actor.source == SceneActorSource::Party)
                    throw std::runtime_error("Party instance stayed on stage under a cast");
                if(actor.source == SceneActorSource::Story) ++staged;
            }
            return staged;
        };
        const auto memberUntouched = [&] {
            const auto& actor = w.sceneActors().actor("party/3");
            return actor.position.x == unstagedMember.x && actor.position.y == unstagedMember.y;
        };
        action(w, { { "op", "stage_roles" },
                    { "actors", Json::array({ { { "actor", leaderRole },
                                                { "reference", { { "kind", "character" }, { "id", 1 } } },
                                                { "position", { 160, 224, 0 } },
                                                { "facing", 0 },
                                                { "conversation", "" } },
                                              { { "actor", companion },
                                                { "reference", { { "kind", "character" }, { "id", 2 } } },
                                                { "position", { 192, 224, 0 } },
                                                { "facing", 0 },
                                                { "conversation", "" } } }) } });
        if(offStage() != 2) throw std::runtime_error("Cast did not replace the party on stage");
        action(w, { { "op", "position_actor" }, { "actor", absent }, { "x", 96 }, { "y", 96 } });
        action(w, { { "op", "remove_actor" }, { "actor", absent } });
        if(!memberUntouched() || !w.sceneActors().contains("party/3"))
            throw std::runtime_error("A party role without a staged actor reached the party instance");
        action(w, { { "op", "remove_actor" }, { "actor", leaderRole } });
        if(offStage() != 1) throw std::runtime_error("Party returned to the stage while its cast was still playing");
        action(w, { { "op", "remove_actor" }, { "actor", companion } });
        if(offStage() != 0) throw std::runtime_error("Party returned to the stage before restore_party");
        action(w, { { "op", "restore_party" } });
        bool leaderBack = false;
        const auto presented = presentedActors(w);
        for(const auto& actor : presented.snapshot().actors)
            if(actor.source == SceneActorSource::Party && actor.reference.id == 1) leaderBack = true;
        if(!leaderBack || !w.canSave()) throw std::runtime_error("Party did not return to the stage at restore_party");
    }
    // A staged follower without a staged leader stays at its authored position;
    // walking the real party must not mix it in or duplicate the leader target.
    static void stagedFollowerDoesNotJoinPartyWalk(const Content& content) {
        auto session = test::stableNewGameSession(content);
        auto& w = *session;
        const auto origin = leader(w).position;
        action(w, { { "op", "stage_roles" },
                    { "actors", Json::array({ { { "actor", "同伴2" },
                                                { "reference", { { "kind", "character" }, { "id", 2 } } },
                                                { "position", { origin.x + 32, origin.y, 0 } },
                                                { "facing", 0 },
                                                { "conversation", "" } } }) } });
        const auto stagedStart = w.sceneActors().actor("role/同伴2").position;
        const int destinationX = origin.x / 32 + 1, destinationY = origin.y / 32;
        action(w, { { "op", "walk_leader" },
                    { "x", destinationX },
                    { "y", destinationY },
                    { "speed", 2 },
                    { "await_arrival", true },
                    { "followers", { { "kind", "party" } } } });
        for(unsigned i = 0; i < 200 && !w.freeToMove(); ++i) w.step(InputActions{});
        const auto& walked = w.sceneActors().actor("party/1").position;
        const auto& follower = w.sceneActors().actor("role/同伴2").position;
        if(!w.freeToMove() || walked.x != destinationX * 32 || walked.y != destinationY * 32)
            throw std::runtime_error("Staged follower blocked the real party leader walk");
        if(follower.x != stagedStart.x || follower.y != stagedStart.y)
            throw std::runtime_error("Staged follower moved with the real party walk");
    }
    static bool overlay(const WorldSession& w) { return w.observe().at("screen_overlay").get<bool>(); }
    static bool ready(const WorldSession& w) { return w.observe().at("event").at(1).get<bool>(); }
    static unsigned fade(const WorldSession& w) { return w.observe().at("fade").at(0); }
    static int shift(const WorldSession& w) { return w.observe().at("fade").at(4); }
    static unsigned selector(const WorldSession& w) { return w.observe().at("selector"); }
    static bool camera(const WorldSession& w) {
        SceneCamera camera;
        camera.restore(w.observe().at("camera"));
        return camera.busy();
    }
    static bool moving(const WorldSession& w) {
        const auto state = w.observe();
        const auto& motion = state.at("motion");
        return motion.at("status") == unsigned(SceneMotionStatus::Running) || !motion.at("pending").empty() ||
               state.at("reaction").at("kind") != "none";
    }
    static Json variables(const WorldSession& w) {
        Json result = Json::object();
        for(const auto& entry : w.storyProgress().variablesForObservation()) result[entry.first] = entry.second;
        return result;
    }
    static unsigned quantity(const WorldSession& w, unsigned item) { return test::inventoryQuantity(w, item); }
    static void fixtureMembers(WorldSession& w) {
        auto party = w.party();
        party.recruit(2);
        w.commitParty(party.snapshot());
    }
    static void nextPlaythrough(const Content& content) {
        auto funded = test::stableNewGameCheckpoint(content);
        funded.at("field")["gold"] = UINT64_MAX;
        auto session = WorldSession::fromCheckpoint(content, funded);
        auto& world = *session;
        auto party = world.party();
        for(CharacterId id : { 2u, 3u }) party.recruit(id);
        const auto equipment = party.characterAtLevel(2, 77).equipment;
        for(CharacterId id : { 1u, 2u, 3u }) {
            auto record = party.characterAtLevel(id, 77);
            record.bonusHp = 111;
            record.bonusMp = 22;
            record.equipment = equipment;
            record.hp = 1;
            record.mp = 0;
            party.replaceRecord(id, record);
        }
        world.commitParty(party.snapshot());
        const auto stock = world.merchantStock("shop_000");
        check(!stock.empty(), "Merchant fixture has no stock");
        const auto item = stock.front();
        check(world.buyFromMerchant("shop_000", item, 1) == InventoryResult::Success,
              "Could not place a carried inventory item");
        const auto gold = world.observe().at("gold").get<uint64_t>();
        const auto itemCount = test::inventoryQuantity(world, item);
        const auto carriedFormation = world.party().snapshot().formation;
        const auto carriedRecords = world.party().snapshot().records;
        action(world, { { "op", "ending_card" } });
        check(world.ending() && world.canStartNextCycle(), "Ending did not allow the next playthrough");
        world.startNextCycle();
        check(world.playthrough() == 2 && !world.ending(), "Next playthrough did not advance");
        for(unsigned frame = 0; frame < 8000 && !world.canSave(); ++frame)
            world.step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
        check(world.canSave(), "Next playthrough did not reach a stable field");
        check(world.observe().at("gold").get<uint64_t>() == gold, "Gold was not inherited");
        check(test::inventoryQuantity(world, item) == itemCount, "Inventory was not inherited");
        const auto& catalog = content.combatCatalog()->characters;
        PartyFormation expected(world.party().formationCapacity(), 0);
        std::set<CharacterId> seated;
        for(size_t seat = 0; seat < expected.size() && seat < carriedFormation.size(); ++seat) {
            expected[seat] = carriedFormation[seat];
            if(carriedFormation[seat]) seated.insert(carriedFormation[seat]);
        }
        for(const auto& entry : catalog.entries()) {
            if(seated.count(entry.first)) continue;
            const auto empty = std::find(expected.begin(), expected.end(), CharacterId(0));
            if(empty == expected.end()) break;
            *empty = entry.first;
            seated.insert(entry.first);
        }
        check(world.party().snapshot().formation == expected, "Next playthrough did not inherit every general");
        check(seated.size() == catalog.entries().size(), "Next playthrough left a general out of the party");
        const auto beforeStoryFormation = world.party().snapshot().formation;
        action(world, { { "op", "remember_formation" } });
        action(world,
               { { "op", "assemble_formation" }, { "members", { 1, 0, 0, 0, 0, 0, 0, 0, 0 } }, { "retain", {} } });
        check(world.party().snapshot().formation == beforeStoryFormation, "NG+ story formation removed a party member");
        check(world.activePartyMembers() == std::vector<CharacterId>{ 1 },
              "NG+ story formation did not drive the active party");
        action(world, { { "op", "restore_formation" } });
        std::vector<CharacterId> restoredActive;
        for(size_t slot = 0; slot < PartyRoster::activeCapacity && slot < beforeStoryFormation.size(); ++slot)
            if(beforeStoryFormation[slot]) restoredActive.push_back(beforeStoryFormation[slot]);
        check(world.activePartyMembers() == restoredActive, "NG+ restore did not return the story formation");
        auto trimmed = world.party().snapshot();
        std::replace(trimmed.formation.begin(), trimmed.formation.end(), CharacterId(2), CharacterId(0));
        world.commitParty(std::move(trimmed));
        const auto frozen = world.party().snapshot().formation;
        action(world, { { "op", "recruit_character" }, { "value", 2 } });
        check(world.party().snapshot().formation == frozen, "NG+ story recruitment added a party member");
        for(const auto& entry : carriedRecords) {
            const auto id = entry.first;
            const auto& record = world.party().character(id);
            check(record.level == entry.second.level && record.bonusHp == entry.second.bonusHp &&
                      record.bonusMp == entry.second.bonusMp && record.equipment == entry.second.equipment,
                  "Character growth or equipment was not inherited");
            check(record.hp == record.maxHp && record.mp == record.maxMp, "Next playthrough did not restore HP/MP");
        }
        for(const auto id : { 1u, 2u, 3u }) {
            const auto& record = world.party().character(id);
            check(record.level == 77 && record.bonusHp == 111 && record.bonusMp == 22 && record.equipment == equipment,
                  "The playthrough-one growth was not inherited");
        }
        auto fresh = test::stableNewGameSession(content);
        check(world.observe().at("map") == fresh->observe().at("map"), "Map was not reset");
        check(world.storyProgress().checkpoint().variables == fresh->storyProgress().checkpoint().variables,
              "Campaign state was not reset");
        auto checkpoint = world.checkpoint();
        checkpoint["playthrough"] = 5;
        auto capped = WorldSession::fromCheckpoint(content, checkpoint);
        action(*capped, { { "op", "ending_card" } });
        check(capped->ending() && !capped->canStartNextCycle(), "Fifth playthrough still offered another cycle");
        rejects([&] { capped->startNextCycle(); });
        auto normal = test::stableNewGameSession(content);
        rejects([&] { normal->startNextCycle(); });
    }
    static void treasureCapacityAndTacticDuplicates(const Content& content) {
        auto checkpoint = test::stableNewGameCheckpoint(content);
        checkpoint.at("field")["map"] = 262;
        checkpoint.at("field")["visual"] = 268;
        const auto face = [&](int x, int y) { return test::faceLeader(checkpoint, x * 32, y * 32, 0); };
        auto world = WorldSession::fromCheckpoint(content, face(17, 6));
        const auto tap = [&](InputAction key) {
            world->step();
            world->step(key);
        };
        const auto open = [&] {
            tap(InputAction::Confirm);
            for(unsigned frame = 0; frame < 12 && world->interaction().kind != WorldInteractionKind::Treasure; ++frame)
                world->step();
            check(world->interaction().kind == WorldInteractionKind::Treasure,
                  "Authored Lousang treasure did not open");
        };
        const auto collected = [&] { return world->observe().at("inventory").at("collected_ids"); };
        auto roster = world->party();
        auto member = roster.character(1);
        member.tactics.fill(0);
        member.tactics.back() = 1;
        const auto commit = [&] {
            roster.replaceRecord(1, member);
            world->commitParty(roster.snapshot());
        };
        commit();
        const auto initialChests = collected();
        for(bool full : { false, true }) {
            if(full) {
                member.tactics.fill(2);
                commit();
            }
            open();
            check(world->fieldInteraction().treasureState().reward.id == 1,
                  "Lousang tactic chest did not present the copper immortal tactic");
            const auto record = world->party().encode();
            tap(InputAction::Confirm);
            check(world->interaction().kind == WorldInteractionKind::Treasure &&
                      !world->fieldInteraction().treasureState().notice.empty() && world->party().encode() == record &&
                      collected() == initialChests,
                  "Duplicate or full tactic recipient consumed the treasure");
            tap(InputAction::Cancel);
            for(unsigned frame = 0; frame < 30 && !world->canSave(); ++frame) world->step();
        }
        member.tactics.back() = 0;
        commit();
        open();
        tap(InputAction::Confirm);
        for(unsigned frame = 0; frame < 30 && !world->canSave(); ++frame) world->step();
        const auto claimed = world->checkpoint();
        check(world->party().character(1).tactics.back() == 1 &&
                  claimed.at("inventory").at("collected_ids").size() == initialChests.size() + 1,
              "Tactic chest did not fill the final slot or mark itself collected");
        world = WorldSession::fromCheckpoint(content, claimed);
        check(world->party().character(1).tactics.back() == 1 &&
                  collected() == claimed.at("inventory").at("collected_ids"),
              "Tactic reward and collection flag did not survive reload");

        world = WorldSession::fromCheckpoint(content, test::fullBagFixture(face(4, 7)));
        const auto inventory = world->observe().at("inventory");
        open();
        check(world->fieldInteraction().treasureState().reward.id == 9 &&
                  world->fieldInteraction().treasureState().notice.find(u8"已满") != std::string::npos &&
                  world->observe().at("inventory") == inventory,
              "A full bag silently consumed the Lousang item chest");
        tap(InputAction::Confirm);
        for(unsigned frame = 0; frame < 30 && !world->canSave(); ++frame) world->step();
        world->discardBagEntry(253);
        open();
        tap(InputAction::Confirm);
        for(unsigned frame = 0; frame < 30 && !world->canSave(); ++frame) world->step();
        check(world->bagEntry(253).item == 9 && world->bagEntry(253).quantity == 1 &&
                  collected().size() == inventory.at("collected_ids").size() + 1,
              "Freeing the last bag slot did not permit collecting the chest again");
        const auto itemSave = world->checkpoint();
        world = WorldSession::fromCheckpoint(content, itemSave);
        check(world->bagEntry(253).item == 9 && world->observe().at("inventory") == itemSave.at("inventory"),
              "Last bag slot or claimed chest did not survive reload");
    }
    static void taodongInnAcceptsAndDeclines(const Content& content) {
        constexpr auto innkeeper = u8"驿馆掌柜";
        constexpr unsigned innMap = 28674, innVisual = 780, fee = 10;
        constexpr GoldBalance initialGold = 100;
        auto initial = test::stableNewGameSession(content);
        scene(*initial, innMap, innVisual);
        auto party = initial->party();
        auto injured = party.character(1);
        injured.hp = 1;
        injured.mp = 0;
        party.replaceRecord(1, injured);
        initial->commitParty(party.snapshot());
        const auto& host = initial->sceneActors().actor(innkeeper);
        auto checkpoint = test::faceLeader(initial->checkpoint(), host.position.x, host.position.y + 32, 0);
        checkpoint.at("field")["gold"] = initialGold;

        for(bool accept : { true, false }) {
            auto world = WorldSession::fromCheckpoint(content, checkpoint);
            world->step(InputAction::Confirm);
            check(world->talking() && world->message().npcActor == innkeeper,
                  "Confirm did not open the authored innkeeper conversation");
            for(unsigned tick = 0; tick < 500 && !world->message().choice; ++tick)
                world->step(tick % 17 == 0 ? InputAction::Confirm : InputActions{});
            check(world->message().choice, "The innkeeper did not ask whether to pay for lodging");
            world->step(accept ? InputAction::North : InputAction::South);
            check(world->observe().at("choice") == (accept ? "yes" : "no"), "The innkeeper choice was not selected");
            world->step(InputAction::Confirm);
            for(unsigned tick = 0; tick < 2000 && !world->canSave(); ++tick) world->step();
            const auto state = world->observe();
            const auto& settled = world->party().character(1);
            check(world->freeToMove() && world->canSave() && state.at("map") == innMap &&
                      state.at("visual") == innVisual,
                  "The innkeeper response did not end in the inn");
            check(state.at("gold") == (accept ? initialGold - fee : initialGold) &&
                      settled.hp == (accept ? injured.maxHp : injured.hp) &&
                      settled.mp == (accept ? injured.maxMp : injured.mp),
                  "The innkeeper's yes/no continuation changed the fee or recovery");
        }
    }
    static void jiangxiaRescueAndXiangyangFort(const Content& content, const fs::path& output) {
        constexpr auto rescuePrerequisite = u8"进度·剧情·其二";
        constexpr auto rescueComplete = u8"进度·荆州大殿-大殿·李傕剧情";
        constexpr auto duelComplete = u8"进度·江夏水寨-水寨三·黄忠剧情";
        constexpr auto chestId = u8"江夏水寨/水寨三·139";
        constexpr unsigned huangZhong = 6, chestItem = 191;
        auto initial = test::stableNewGameSession(content);
        test::prepareStoryVanguard(*initial);
        const auto base = initial->checkpoint();
        const auto place = [&](Json checkpoint, unsigned map, unsigned visual, int x, int y) {
            checkpoint.at("field")["map"] = map;
            checkpoint.at("field")["visual"] = visual;
            return WorldSession::fromCheckpoint(content, test::faceLeader(std::move(checkpoint), x * 32, y * 32, 0));
        };
        const auto at = [](const WorldSession& world, unsigned map, unsigned visual) {
            const auto state = world.observe();
            return state.at("map") == map && state.at("visual") == visual;
        };
        const auto settle = [](WorldSession& world) {
            for(unsigned frame = 0; frame < 2000 && !world.canSave(); ++frame) world.step(InputActions{});
            check(world.canSave(), "Geography route did not return to a stable field");
        };
        const auto win = [&](WorldSession& world, unsigned encounter, unsigned map, unsigned visual) {
            bool fought = false;
            for(unsigned frame = 0; frame < 16000; ++frame) {
                if(world.battling()) {
                    const auto& battle = world.battle();
                    if(!fought) {
                        check(battle.state.kind == encounter && at(world, map, visual),
                              "Authored battle loaded a different encounter or scene");
                        fought = true;
                    }
                    if(battle.phase == BattlePhase::Running)
                        for(const auto slot : battle.readyAllies())
                            if(const auto target = battle.preferredTarget(slot, {}))
                                world.battleCommand({ slot, BattleAttack{ *target } });
                } else if(world.canSave()) {
                    break;
                }
                world.step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
            }
            check(fought && world.canSave(), "Geography battle did not resolve and return to a stable field");
        };

        auto rescue = base;
        rescue.at("field").at("progress_flags").push_back(rescuePrerequisite);
        auto world = place(std::move(rescue), 3584, 3584, 27, 23);
        check(world->mapTrigger(27, 22, MapTriggerKind::Bump) != nullptr, "Jiangxia rescue bump trigger is missing");
        world->step(InputAction::North);
        win(*world, 24, 3585, 775);
        check(at(*world, 0, 22) && world->storyProgress().mapFlag(rescueComplete),
              "Jiangxia rescue did not return from the secret passage with its progress");

        world = place(base, 5120, 5120, 3, 1);
        world->step(InputAction::North);
        settle(*world);
        check(at(*world, 5376, 5376), "Xiangyang's north gate did not enter the first water fort");

        world = place(base, 5378, 5380, 27, 1);
        check(!world->party().inParty(huangZhong), "Huang Zhong must start outside the party");
        world->step(InputAction::North);
        win(*world, 37, 5379, 5381);
        check(at(*world, 0, 30) && world->storyProgress().mapFlag(duelComplete) && world->party().inParty(huangZhong),
              "Water fort duel did not recruit Huang Zhong and record his progress");
        const auto afterDuel = world->checkpoint();

        world = place(afterDuel, 5120, 5120, 3, 1);
        world->step(InputAction::North);
        settle(*world);
        check(at(*world, 5379, 5381), "Xiangyang's north gate did not take the post-duel shortcut");
        world = place(world->checkpoint(), 5379, 5381, 3, 8);
        world->step(InputAction::South);
        settle(*world);
        check(at(*world, 5120, 5121), "The water fort exit did not return to its Xiangyang entrance");

        world = place(afterDuel, 5378, 5380, 43, 3);
        const auto before = test::inventoryQuantity(*world, chestItem);
        world->step(InputAction::Confirm);
        for(unsigned frame = 0; frame < 12 && world->interaction().kind != WorldInteractionKind::Treasure; ++frame)
            world->step();
        check(world->interaction().kind == WorldInteractionKind::Treasure, "Water fort chest did not open");
        world->step();
        world->step(InputAction::Confirm);
        settle(*world);
        const auto inventory = world->checkpoint().at("inventory");
        check(test::inventoryQuantity(*world, chestItem) == before + 1 &&
                  std::any_of(inventory.at("collected_ids").begin(), inventory.at("collected_ids").end(),
                              [&](const auto& id) { return id == chestId; }),
              "Water fort chest lost its item or stable collection identity");
        const auto save = output / "xiangyang-water-fort-chest.json";
        world->saveFile(save);
        world = WorldSession::fromSave(content, save);
        check(at(*world, 5378, 5380) && world->party().inParty(huangZhong) &&
                  world->storyProgress().mapFlag(duelComplete) && world->checkpoint().at("inventory") == inventory &&
                  !world->mapTrigger(43, 2, MapTriggerKind::Interact),
              "Reload lost Huang Zhong, the post-duel route, or the claimed chest");
        world->step(InputAction::Confirm);
        settle(*world);
        check(test::inventoryQuantity(*world, chestItem) == before + 1, "Reload reopened a claimed water fort chest");
    }
    static void nextPlaythroughResetsTreasures(const Content& content) {
        struct PublishedTreasure {
            unsigned map, cell, slot;
        };
        constexpr PublishedTreasure riverCamp{ 5377, 924, 101 }, nextRiverCamp{ 5378, 139, 104 };
        // Exercise the first and last boundaries of the published eight-word bitmap.
        constexpr std::array boundaries{ PublishedTreasure{ 1281, 24, 31 }, PublishedTreasure{ 1282, 26, 32 },
                                         PublishedTreasure{ 10499, 69, 223 }, PublishedTreasure{ 10502, 51, 224 } };
        const auto collected = [](const Inventory& inventory, PublishedTreasure location) {
            const auto entries = inventory.worldTreasures(location.map);
            const auto entry = std::find_if(entries.begin(), entries.end(),
                                            [&](const auto& value) { return value.cell == location.cell; });
            check(entry != entries.end(), "Published treasure is missing from the map");
            return entry->collected;
        };

        auto checkpoint = test::stableNewGameCheckpoint(content);
        Inventory inventory(content);
        auto& counters = checkpoint.at("campaign").at("state");
        check(!counters.empty(), "Missing campaign counters");
        *counters.begin() = UINT64_MAX;
        check(WorldSession::fromCheckpoint(content, checkpoint)->checkpoint().at("campaign").at("state") == counters,
              "Campaign save lost a full-width counter");
        inventory.restore(checkpoint.at("inventory"));
        std::set<std::string> saved;
        const ResourceBundle resources(content);
        const auto& chestRows = resources.json("inventory.json").at("treasures").at("objects");
        check(inventory.snapshot().at("collected_ids").empty(), "New game inherited treasure IDs");
        const auto collect = [&](PublishedTreasure location) {
            check(!collected(inventory, location), "Another collection marked this treasure");
            check(inventory.collectWorldTreasure(location.map, location.cell), "Could not collect published treasure");
            saved.insert(chestRows.at(location.slot).at("id").get<std::string>());
            check(inventory.snapshot().at("collected_ids") == Json(saved), "Collection stored the wrong treasure ID");
            check(collected(inventory, location), "Collected treasure did not report its state");
        };
        collect(riverCamp);
        for(const auto location : boundaries) collect(location);
        check(!collected(inventory, nextRiverCamp), "Collecting one river camp treasure opened the other");
        checkpoint["inventory"] = inventory.snapshot();

        auto restored = WorldSession::fromCheckpoint(content, checkpoint);
        Inventory observed(content);
        observed.restore(restored->checkpoint().at("inventory"));
        check(observed.snapshot().at("collected_ids") == Json(saved), "Checkpoint changed collected IDs");
        check(collected(observed, riverCamp) && !collected(observed, nextRiverCamp),
              "Checkpoint restored a collected treasure to the wrong river camp");
        for(const auto location : boundaries)
            check(collected(observed, location), "Checkpoint lost a treasure next to a collection word boundary");

        action(*restored, { { "op", "ending_card" } });
        check(restored->ending() && restored->canStartNextCycle(), "Ending did not allow the next playthrough");
        restored->startNextCycle();
        for(unsigned frame = 0; frame < 8000 && !restored->canSave(); ++frame)
            restored->step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
        check(restored->canSave() && restored->playthrough() == 2, "Next playthrough did not reach a stable field");
        observed.restore(restored->checkpoint().at("inventory"));
        check(observed.snapshot().at("collected_ids").empty(), "Next playthrough did not clear treasure IDs");
        check(!collected(observed, riverCamp) && !collected(observed, nextRiverCamp),
              "Next playthrough did not reopen both river camp treasures");
        for(const auto location : boundaries)
            check(!collected(observed, location), "Next playthrough inherited a treasure at a word boundary");
    }
    static void hulaoPassChests(const Content& content) {
        // Original forest roads 700E/700F: every authored jar blocks its cell and opens from beside it.
        constexpr unsigned pass = 0x700e, width = 28;
        struct Chest {
            unsigned cell;
            std::string id;
            Reward reward;
        };
        std::map<unsigned, std::vector<Chest>> chests;
        const ResourceBundle resources(content);
        for(const auto& row : resources.json("inventory.json").at("treasures").at("objects")) {
            const auto map = row.at("map").get<unsigned>();
            if((map != pass && map != pass + 1) || !row.contains("x")) continue;
            chests[map].push_back(
                { row.at("cell").get<unsigned>(), row.at("id").get<std::string>(), decodeReward(row.at("reward")) });
        }
        check(chests.size() == 2 && chests.at(pass).size() == 3 && chests.at(pass + 1).size() == 3,
              "Hulao pass chest declarations changed");
        const auto base = test::stableNewGameCheckpoint(content);
        constexpr int dx[4] = { 0, 0, -1, 1 }, dy[4] = { -1, 1, 0, 0 };
        const InputAction keys[4] = { InputAction::North, InputAction::South, InputAction::West, InputAction::East };
        const auto place = [&](unsigned map, unsigned visual, int x, int y) {
            auto checkpoint = base;
            checkpoint.at("field")["map"] = map;
            checkpoint.at("field")["visual"] = visual;
            return WorldSession::fromCheckpoint(content, test::faceLeader(std::move(checkpoint), x * 32, y * 32, 0));
        };
        const auto settle = [](WorldSession& world) {
            for(unsigned frame = 0; frame < 60 && !world.canSave(); ++frame) world.step();
            check(world.canSave() && !world.battling(), "Hulao pass chest did not return to a stable field");
        };
        const auto gold = [](const WorldSession& world) { return world.observe().at("gold").get<GoldBalance>(); };
        for(const auto& [map, rows] : chests)
            for(const unsigned visual : { 1u, 2u })
                for(const auto& chest : rows) {
                    const int cx = int(chest.cell % width), cy = int(chest.cell / width);
                    const auto item = chest.reward.kind == RewardKind::Item ? chest.reward.id : 0;
                    const auto paid = [&](const WorldSession& world, GoldBalance before, unsigned items) {
                        return gold(world) - before ==
                                   (chest.reward.kind == RewardKind::Cash ? chest.reward.amount : 0) &&
                               test::inventoryQuantity(world, item) - items ==
                                   (chest.reward.kind == RewardKind::Item ? 1u : 0u);
                    };
                    const auto recorded = [&](const WorldSession& world) {
                        const auto ids = world.checkpoint().at("inventory").at("collected_ids");
                        return std::find(ids.begin(), ids.end(), Json(chest.id)) != ids.end();
                    };
                    bool opened = false;
                    for(unsigned side = 0; side < 4 && !opened; ++side) {
                        const int sx = cx + dx[side], sy = cy + dy[side];
                        auto world = place(map, visual, sx, sy);
                        const auto* jar = world->terrainCell(cx, cy);
                        check(jar && !jar->walkable() && world->mapTrigger(cx, cy, MapTriggerKind::Interact),
                              "Hulao pass chest cell is walkable or has no interact trigger");
                        const auto* standing = world->terrainCell(sx, sy);
                        if(!standing || !standing->walkable()) continue;
                        const auto goldBefore = gold(*world);
                        const auto itemsBefore = test::inventoryQuantity(*world, item);
                        // Turning towards the jar from the neighbour on this side must not step onto it.
                        world->step(keys[side ^ 1]);
                        settle(*world);
                        const auto& stayed = leader(*world).position;
                        check(stayed.x == sx * 32 && stayed.y == sy * 32,
                              "Hulao pass chest let the leader walk through it");
                        world->step(InputAction::Confirm);
                        for(unsigned frame = 0;
                            frame < 12 && world->interaction().kind != WorldInteractionKind::Treasure; ++frame)
                            world->step();
                        const auto& shown = world->fieldInteraction().treasureState().reward;
                        check(world->interaction().kind == WorldInteractionKind::Treasure &&
                                  shown.kind == chest.reward.kind && shown.id == chest.reward.id &&
                                  shown.amount == chest.reward.amount,
                              "Hulao pass chest did not open with its declared reward");
                        world->step();
                        world->step(InputAction::Confirm);
                        settle(*world);
                        const auto goldAfter = gold(*world);
                        const auto itemsAfter = test::inventoryQuantity(*world, item);
                        check(recorded(*world) && paid(*world, goldBefore, itemsBefore) &&
                                  !world->mapTrigger(cx, cy, MapTriggerKind::Interact) &&
                                  !world->terrainCell(cx, cy)->walkable(),
                              "Hulao pass chest did not grant and record its reward");
                        const auto saved = world->checkpoint();
                        world = WorldSession::fromCheckpoint(content, saved);
                        check(world->observe().at("map") == map && world->observe().at("visual") == visual &&
                                  world->checkpoint().at("inventory") == saved.at("inventory") &&
                                  gold(*world) == goldAfter && test::inventoryQuantity(*world, item) == itemsAfter &&
                                  recorded(*world) && !world->mapTrigger(cx, cy, MapTriggerKind::Interact),
                              "Reload lost the claimed Hulao pass chest");
                        world->step(keys[side ^ 1]);
                        world->step(InputAction::Confirm);
                        settle(*world);
                        check(world->interaction().kind == WorldInteractionKind::None && gold(*world) == goldAfter &&
                                  test::inventoryQuantity(*world, item) == itemsAfter,
                              "Claimed Hulao pass chest opened again");
                        opened = true;
                    }
                    check(opened, "Hulao pass chest has no cell to open it from");
                }
    }
    static void xuzhouCourtHasNoMessenger(const Content& content) {
        constexpr auto messengerName = u8"讨董信使";
        const auto checkpoint = test::stableNewGameCheckpoint(content);
        const auto replay = [&](const std::string& entry, bool expectBattle) {
            auto world = WorldSession::fromCheckpoint(content, checkpoint);
            test::prepareStoryVanguard(*world);
            world->startEvent({ entry });
            bool sawCourt = false, sawBattle = false;
            for(unsigned frame = 0; frame < 12000 && !world->freeToMove(); ++frame) {
                if(world->battling()) {
                    sawBattle = true;
                    if(world->battle().phase == BattlePhase::Running) {
                        for(const auto actor : world->battle().readyAllies())
                            if(const auto target = world->battle().preferredTarget(actor, {}))
                                world->battleCommand({ actor, BattleAttack{ *target } });
                    }
                }
                world->step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
                if(!world->battling()) {
                    check(!world->sceneActors().contains(messengerName), "Removed messenger appeared in Xuzhou court");
                    if(!sawCourt && frame % 8 == 0) sawCourt = world->observe().at("map") == 771;
                }
            }
            check(world->freeToMove() && sawCourt && sawBattle == expectBattle,
                  "Xuzhou court scene replay did not cover the requested sequence");
        };
        replay("主线/徐州朝堂·陈登送信与车胄拦截", true);
        replay("主线/钜鹿山·平定黄巾后曹操召见刘备/切入徐州朝堂", false);

        auto world = WorldSession::fromCheckpoint(content, checkpoint);
        scene(*world, 771, 777);
        check(world->freeToMove() && !world->sceneActors().contains(messengerName),
              "Removed messenger appeared during free movement in Xuzhou court");
        auto restored = WorldSession::fromCheckpoint(content, world->checkpoint());
        check(restored->freeToMove() && !restored->sceneActors().contains(messengerName),
              "New Xuzhou court checkpoint reintroduced the messenger");

        const auto& village = content.storyCatalog()->npcActors(256);
        const auto courier = std::find_if(village.begin(), village.end(),
                                          [](const NpcSceneActor& actor) { return actor.name == u8"幽州传令兵"; });
        check(courier != village.end(), "Missing reference for the old court messenger fixture");
        auto oldActors = world->sceneActors();
        oldActors.place({ messengerName,
                          SceneActorReference::npc(courier->graphic),
                          { 160, 128, ActorFacing::South, 0, false, ActorFacing::South, u8"交谈_讨董信使" },
                          SceneActorLifetime::Layout,
                          SceneActorSource::Map });
        oldActors.place({ "fixture-story-attendant",
                          SceneActorReference::npc(courier->graphic),
                          { 224, 160, ActorFacing::South, 0, false, ActorFacing::South, {} },
                          SceneActorLifetime::Layout,
                          SceneActorSource::Story });
        auto oldCourt = world->checkpoint();
        oldCourt["scene"] = oldActors.encode();
        restored = WorldSession::fromCheckpoint(content, test::faceLeader(std::move(oldCourt), 192, 128, 2));
        check(!restored->sceneActors().contains(messengerName) &&
                  restored->sceneActors().contains("fixture-story-attendant"),
              "Restoring an old court snapshot did not remove only the deleted map NPC");
        restored->step(InputAction::Confirm);
        check(!restored->talking(), "An old court checkpoint still started the removed dialogue");

        scene(*world, 256, 256);
        auto actors = world->sceneActors();
        constexpr auto validName = "怕黄巾的村民";
        auto position = actors.actor(validName).position;
        ++position.x;
        actors.setPosition(validName, position);
        auto moved = world->checkpoint();
        moved["scene"] = actors.encode();
        restored = WorldSession::fromCheckpoint(content, moved);
        check(restored->sceneActors().actor(validName).position.x == position.x &&
                  restored->sceneActors().encode() == actors.encode(),
              "Restoring valid map NPCs changed a saved position or other scene actor");
    }
    static void taodongOrderStillComesFromLousang(const Content& content) {
        auto world = test::stableNewGameSession(content);
        // Recreate a stable village return after the early noticeboard event and Zhang Jiao.
        for(const auto flag : { u8"进度·楼桑村-主街·告示板剧情", u8"进度·讨董·黄巾已平" })
            action(*world, { { "op", "set_progress" }, { "flag", flag } });
        scene(*world, 256, 256);
        world = WorldSession::fromCheckpoint(content, test::faceLeader(world->checkpoint(), 320, 96, 0));
        const auto* notice = world->mapTrigger(10, 2, MapTriggerKind::Interact);
        check(notice && notice->node == u8"主线/楼桑村主街·告示板募兵檄文",
              "Post-Zhang Jiao noticeboard lost its interaction entry");
        world->step(InputAction::Confirm);
        bool sawNotice = false, sawOrder = false;
        for(unsigned frame = 0; frame < 3500; ++frame) {
            if(world->talking() && !sawOrder) {
                const auto state = world->observe();
                sawNotice |= state.at("last_message") == u8"主线/dialogues/讨董对白·读讨董檄文";
                sawOrder |= state.at("last_message") == u8"主线/dialogues/讨董对白·传令兵授令";
            }
            if(sawOrder && world->freeToMove()) break;
            world->step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
        }
        const auto& progress = world->storyProgress();
        check(sawNotice && sawOrder && world->freeToMove() && progress.mapFlag(u8"进度·讨董·受邀") &&
                  progress.mapFlag(u8"进度·讨董·公孙手令"),
              "Lousang noticeboard did not complete the authored dispatch and grant both progress flags");
    }
    static void taodongTrainingRewardCanBeClaimedOnce(const Content& content) {
        constexpr auto pending = u8"进度·讨董·校场赠药待领";
        constexpr auto completed = u8"进度·讨董·切磋完成";
        constexpr auto deployed = u8"进度·讨董·已出征";
        constexpr auto giver = u8"校场公孙瓒";
        constexpr auto enter = u8"主线/讨董·进入幽州校场";
        constexpr auto leave = u8"主线/讨董·离开幽州校场";
        constexpr auto retry = u8"主线/讨董·补领校场赠药";
        constexpr auto received = u8"主线/dialogues/讨董对白·获得血神果";
        constexpr auto bagFull = u8"主线/dialogues/讨董对白·校场赠药背包已满";
        constexpr auto defeat = u8"主线/dialogues/讨董对白·校场失败";
        constexpr unsigned fruit = 47;
        const auto release = [](WorldSession& world, bool win, const char* dialogue) {
            bool sawBattle = false, sawDialogue = false;
            for(unsigned frame = 0; frame < 12000 && !world.freeToMove(); ++frame) {
                if(world.talking() && !sawDialogue && dialogue)
                    sawDialogue = world.observe().at("last_message") == dialogue;
                if(world.battling()) {
                    sawBattle = true;
                    if(world.battle().phase == BattlePhase::Running)
                        for(const auto slot : world.battle().readyAllies()) {
                            const auto target = world.battle().preferredTarget(slot, {});
                            if(win && target)
                                world.battleCommand({ slot, BattleAttack{ *target } });
                            else
                                world.battleCommand({ slot, BattleGuard{} });
                        }
                }
                world.step(frame % 17 == 0 ? InputAction::Confirm : InputActions{});
            }
            check(world.freeToMove() && (!dialogue || sawDialogue),
                  "Training reward route did not reach its expected dialogue and return");
            return sawBattle;
        };
        const auto talk = [&](std::unique_ptr<WorldSession> world) {
            const auto& npc = world->sceneActors().actor(giver);
            check(npc.visibility == SceneActorVisibility::Visible, "Training reward giver was unavailable");
            auto facing = test::faceLeader(world->checkpoint(), npc.position.x, npc.position.y + 32, 0);
            auto facingGiver = WorldSession::fromCheckpoint(content, facing);
            facingGiver->step(InputAction::Confirm);
            check(facingGiver->talking() && facingGiver->message().npcActor == giver,
                  "Training reward giver did not respond to the normal talk input");
            return facingGiver;
        };
        const auto prepare = [&](bool full, bool win) {
            auto world = test::stableNewGameSession(content);
            if(win)
                test::prepareStoryVanguard(*world);
            else {
                auto party = world->party();
                party.recruit(2);
                party.recruit(3);
                for(const auto id : { 1u, 2u, 3u }) {
                    auto record = party.character(id);
                    record.hp = 1;
                    party.replaceRecord(id, record);
                }
                world->commitParty(party.snapshot());
            }
            action(*world, { { "op", "set_progress" }, { "flag", u8"进度·讨董·约战校场" } });
            world->startEvent({ enter });
            check(!release(*world, win, nullptr), "Entering the training field unexpectedly began a fight");
            if(full) world = WorldSession::fromCheckpoint(content, test::fullBagFixture(world->checkpoint()));
            return talk(std::move(world));
        };

        auto normal = prepare(false, true);
        check(release(*normal, true, received) && normal->storyProgress().mapFlag(completed) &&
                  normal->storyProgress().mapFlag(deployed) && !normal->storyProgress().mapFlag(pending) &&
                  test::inventoryQuantity(*normal, fruit) == 1,
              "Training victory did not immediately grant the fruit when space was available");
        auto lost = prepare(false, false);
        check(release(*lost, false, defeat) && !lost->storyProgress().mapFlag(completed) &&
                  !lost->storyProgress().mapFlag(deployed) && !lost->storyProgress().mapFlag(pending) &&
                  test::inventoryQuantity(*lost, fruit) == 0,
              "Training defeat changed progression or granted a reward");

        auto full = prepare(true, true);
        check(release(*full, true, bagFull) && full->storyProgress().mapFlag(completed) &&
                  full->storyProgress().mapFlag(deployed) && full->storyProgress().mapFlag(pending) &&
                  test::inventoryQuantity(*full, fruit) == 0,
              "A full bag blocked progression or consumed the unclaimed training reward");
        full->startEvent({ leave });
        release(*full, true, nullptr);
        full->startEvent({ enter });
        release(*full, true, nullptr);
        full = talk(std::move(full));
        check(!release(*full, true, bagFull) && full->storyProgress().mapFlag(pending) &&
                  test::inventoryQuantity(*full, fruit) == 0,
              "A failed retry repeated the fight or lost the pending reward");
        full->discardBagEntry(0);
        full = talk(std::move(full));
        check(!release(*full, true, received) && !full->storyProgress().mapFlag(pending) &&
                  test::inventoryQuantity(*full, fruit) == 1 &&
                  full->sceneActors().actor(giver).visibility == SceneActorVisibility::Hidden,
              "Freeing a bag slot did not allow one claim from the original giver");
        full->startEvent({ retry });
        check(!release(*full, true, nullptr) && test::inventoryQuantity(*full, fruit) == 1,
              "A previously claimed reward could be received again");
    }
    static Json visibleNpcs(const WorldSession& w) {
        Json names = Json::array();
        for(const auto& actor : w.sceneActors().snapshot().actors)
            if(actor.source == SceneActorSource::Map && actor.reference.kind == SceneActorKind::Npc)
                names.push_back(actor.name);
        return names;
    }
    static void program(WorldSession& w, const std::string& entry) { w.startEvent({ entry }); }
    static bool running(const WorldSession& w) { return w.observe().at("event").at(0).get<bool>(); }
};
void check(bool ok, const char* text) {
    if(!ok) throw std::runtime_error(text);
}
template <class Action> void rejects(Action action) {
    bool rejected = false;
    try {
        action();
    } catch(...) { rejected = true; }
    check(rejected, "Invalid event domain action accepted");
}

tt::Json storyFixture(const tt::ResourceBundle& resources) {
    auto events = resources.json("events.json");
    const auto counter = events.at("campaign").at("state").begin().key();
    const auto& progressFlags = resources.json("progress_flags.json").at("flags");
    const auto first = progressFlags.at(0), second = progressFlags.at(1);
    auto npcDialogues = resources.json("npc_dialogues.json");
    const auto& conversations = npcDialogues.at("groups");
    events["dialogues"]["fixture.message"] = conversations.begin().value().at("profiles").begin().value();
    Json tokens = Json::array();
    for(unsigned i = 0; i < 64; ++i) tokens.push_back({ { "type", "authored_glyph" }, { "value", 0x14e00 } });
    const Json profile = { { "segments", Json::array({ { { "tokens", tokens }, { "end_action", "close" } } }) } };
    events["dialogues"]["fixture.pacing"] = profile;
    for(unsigned mask : { 1u, 2u }) {
        auto paced = profile;
        auto& sequence = paced["segments"][0]["tokens"];
        sequence.insert(sequence.begin(), Json{ { "type", "speed" }, { "value", mask } });
        events["dialogues"]["fixture.speed" + std::to_string(mask)] = std::move(paced);
    }
    events["nodes"]["component.prompt"] = {
        { "op", "message" }, { "dialogue", "fixture.pacing" }, { "choice", true }, { "next", "component.choice" }
    };
    npcDialogues["groups"]["fixture.pacing"] = { { "order", { "default" } },
                                                 { "profiles", { { "default", profile } } } };
    events["nodes"].update(tt::Json{
        { "component.condition",
          { { "op", "condition" },
            { "when", { { "state", { { "name", counter }, { "equals", 0 } } } } },
            { "yes", "component.yes" },
            { "no", "component.no" },
            { "next", "component.done" } } },
        { "component.facing",
          { { "op", "branch_facing" }, { "targets", { { "north", "component.yes" }, { "south", "component.no" } } } } },
        { "component.choice", { { "op", "branch_choice" }, { "yes", "component.yes" }, { "no", "component.no" } } },
        { "component.count",
          { { "op", "branch_flag_count" },
            { "flags", { first, second } },
            { "sound", unsigned(SoundSignal::BattleCursor) },
            { "targets", { { "0", "component.yes" }, { "1", "component.no" }, { "2", "component.many" } } } } },
        { "component.dupcount",
          { { "op", "branch_flag_count" },
            { "flags", { first, first } },
            { "sound", unsigned(SoundSignal::BattleCursor) },
            { "targets", { { "0", "component.yes" } } } } },
        { "component.loop", { { "op", "jump" }, { "next", "component.loop" } } },
        { "component.yes",
          { { "op", "set_variable" }, { "key", counter }, { "value", 1 }, { "next", "component.done" } } },
        { "component.no",
          { { "op", "set_variable" }, { "key", counter }, { "value", 2 }, { "next", "component.done" } } },
        { "component.many",
          { { "op", "set_variable" }, { "key", counter }, { "value", 3 }, { "next", "component.done" } } },
        { "component.done", { { "op", "end" } } } });
    return { { "schema", 2 },
             { "resources",
               { { "events.json", std::move(events) }, { "npc_dialogues.json", std::move(npcDialogues) } } } };
}
}
int main(int argc, char** argv) {
    try {
        check(argc == 3 || argc == 4, "Expected current compiled content, isolated output and optional screenshot");
        const auto source = tt::fs::u8path(argv[1]), output = tt::fs::u8path(argv[2]);
        const auto root =
            tt::test::sourceFixtureBundle(source, output / "content", storyFixture(tt::ResourceBundle(source)));
        tt::Content content(root);
        const tt::ResourceBundle resources(content);
        auto world = tt::test::stableNewGameSession(content);
        using Access = EventFixture;
        using Observation = tt::EventScenarioObservation;
        Access::dialoguePacing(content);
        const auto mapImage = Access::worldMapControls(content);
        if(argc == 4) {
            std::ofstream image(argv[3], std::ios::binary);
            image << "P6\n320 224\n255\n";
            for(auto pixel : mapImage) {
                const char rgb[3] = { char(pixel >> 16), char(pixel >> 8), char(pixel) };
                image.write(rgb, 3);
            }
        }
        Access::fieldFollowers(content);
        Access::regroupedPartyKeepsStagedEndpoint(content);
        Access::fieldEncounterTransition(content);
        Access::battleExitHealth(content, false);
        Access::battleExitHealth(content, true);
        Access::andingCast(content);
        Access::zhangLiaoEntrance(content);
        Access::stagedLeaderWalksOn(content);
        Access::castStandsForTheParty(content);
        Access::stagedFollowerDoesNotJoinPartyWalk(content);
        world = tt::test::stableNewGameSession(content);
        for(const auto* mode : { "grow", "shrink", "off" }) {
            Access::action(*world, { { "op", "field_wave" }, { "mode", mode } });
            check(world->observe().at("wave").at("mode") == mode,
                  "Wave action did not publish the selected domain mode");
        }
        const auto wave = world->observe();
        rejects([&] { Access::action(*world, { { "op", "field_wave" }, { "mode", "unknown" } }); });
        check(world->observe() == wave, "Bad wave action changed the world");
        Access::action(*world, { { "op", "palette_pulse" }, { "enabled", true } });
        check(world->observe().at("pulse").at("enabled").get<bool>(), "Palette pulse did not enable");
        Access::action(*world, { { "op", "toggle_palette_pulse" } });
        check(!world->observe().at("pulse").at("enabled").get<bool>(), "Palette pulse toggle did not disable");
        Access::action(*world, { { "op", "palette_pulse" }, { "enabled", false } });
        Access::action(*world, { { "op", "flash" } });
        check(world->observe().at("flash") == "queued", "Flash did not queue");
        world->step();
        check(world->observe().at("flash") == "visible", "Flash did not become visible on update");
        world->step();
        check(world->observe().at("flash") == "off", "Flash did not finish");
        for(const auto* op : { "fade_out", "fade_in", "fade_white", "fade_from_white" }) {
            Access::action(*world, { { "op", "fade_settings" }, { "mask", 15 }, { "rate", 1 } });
            Access::action(*world, { { "op", op } });
            check(Access::fade(*world) && !Access::ready(*world), "Fade did not hold its event");
            unsigned ticks = 0;
            while(Access::fade(*world) && ticks++ < 40) world->step();
            check(!Access::fade(*world) && Access::ready(*world), "Fade did not complete and release its event");
        }
        check(Access::shift(*world) == 0, "Fade from white did not restore the character palette shift");
        // Maps are actual declarations used by the corresponding authored effects.
        Access::scene(*world, 4355, 4358);
        Access::action(*world, { { "op", "screen_overlay" }, { "enabled", true } });
        check(Access::overlay(*world), "Screen overlay did not enable");
        Access::action(*world, { { "op", "toggle_screen_overlay" } });
        check(!Access::overlay(*world), "Screen overlay did not toggle off");
        std::string scenery;
        for(const auto& row : resources.json("decorations.json").at("objects")) {
            const auto name = row.at("name").get<std::string>();
            if(!content.buildingCatalog()->replacesSceneObject(name)) {
                scenery = name;
                break;
            }
        }
        check(!scenery.empty(), "No decoration object remains outside building ownership");
        Access::action(*world, { { "op", "scene_object" }, { "object", scenery }, { "visible", true } });
        auto visible = world->observe().at("visible_scene_objects");
        check(std::find(visible.begin(), visible.end(), scenery) != visible.end(),
              "Named scene object did not become visible");
        Access::action(*world, { { "op", "scene_object" }, { "object", scenery }, { "visible", false } });
        visible = world->observe().at("visible_scene_objects");
        check(std::find(visible.begin(), visible.end(), scenery) == visible.end(), "Named scene object did not hide");
        auto before = world->observe();
        rejects([&] {
            Access::action(*world, { { "op", "scene_object" }, { "object", "undeclared" }, { "visible", true } });
        });
        check(world->observe() == before, "Bad scene object changed state");
        Access::scene(*world, 1798, 1792);
        Access::action(*world, { { "op", "scene_sequence" }, { "enabled", true }, { "phase", 28 } });
        check(Observation::sequence(*world).at(1).at(2) == 0x52,
              "Scene sequence action did not display the requested phase");
        before = world->observe();
        rejects([&] { Access::action(*world, { { "op", "scene_sequence" }, { "enabled", true }, { "phase", 31 } }); });
        check(world->observe() == before, "Invalid sequence phase changed state");
        Access::action(*world, { { "op", "scene_sequence" }, { "enabled", false }, { "phase", 0 } });
        check(Observation::sequence(*world).empty(), "Disabled sequence retained commands");
        Access::scene(*world, 1800, 1792);
        Access::action(*world, { { "op", "falling_effect" } });
        check(Observation::falling(*world), "Falling action did not start");
        for(unsigned i = 0; i < 100 && Observation::falling(*world); ++i) world->step();
        check(!Observation::falling(*world), "Falling action never completed");
        world = tt::test::stableNewGameSession(content);
        const auto first = resources.json("progress_flags.json").at("flags").at(0),
                   second = resources.json("progress_flags.json").at("flags").at(1);
        const auto progressCounter = Access::variables(*world).begin().key();
        Access::action(*world, { { "op", "set_progress" }, { "flag", first } });
        Access::action(*world, { { "op", "toggle_progress" }, { "flag", second } });
        Access::action(*world, { { "op", "set_variable" }, { "key", progressCounter }, { "value", 0 } });
        Access::program(*world, "component.count");
        for(unsigned i = 0; i < 4 && Access::running(*world); ++i) world->step();
        check(Access::variables(*world).at(progressCounter) == 3, "Named progress count did not include both flags");
        check(world->observe().at("last_audio") ==
                  Json(PlaybackRequest(world->soundCommand(SoundSignal::BattleCursor))),
              "Named progress count did not play the declared sound");
        Access::action(*world, { { "op", "clear_progress" }, { "flag", first } });
        Access::action(*world, { { "op", "toggle_progress" }, { "flag", second } });
        Access::action(*world, { { "op", "set_variable" }, { "key", progressCounter }, { "value", 0 } });
        Access::program(*world, "component.count");
        for(unsigned i = 0; i < 4 && Access::running(*world); ++i) world->step();
        check(Access::variables(*world).at(progressCounter) == 1, "Named progress clear/toggle did not remove flags");
        Access::program(*world, "component.dupcount");
        const auto duplicateState = Access::variables(*world);
        rejects([&] { world->step(); });
        check(Access::variables(*world) == duplicateState, "Duplicate progress count changed state");
        for(const auto& row : resources.json("npc_dialogues.json").at("groups").items())
            if(row.value().at("order").size() > 1) {
                const auto& order = row.value().at("order");
                Access::action(*world, { { "op", "increment_conversation" }, { "group", row.key() } });
                check(world->storyProgress().conversationStage(
                          row.key(), content.storyCatalog()->npcDialogueGroup(row.key())) == order.at(1),
                      "Conversation increment did not use declared order");
                Access::action(*world,
                               { { "op", "set_conversation" }, { "group", row.key() }, { "stage", order.back() } });
                before = world->observe();
                rejects(
                    [&] { Access::action(*world, { { "op", "increment_conversation" }, { "group", row.key() } }); });
                check(world->observe() == before, "Conversation overflow changed state");
                break;
            }
        const auto npcMap = world->observe().at("map");
        const auto npcs = Access::visibleNpcs(*world);
        check(!npcs.empty(), "NPC visibility fixture has no declared NPCs");
        Access::action(*world, { { "op", "set_npc_visibility" }, { "map", npcMap }, { "visible", tt::Json::array() } });
        for(const auto& name : npcs)
            check(world->sceneActors().actor(name).visibility == tt::SceneActorVisibility::Hidden,
                  "NPC action left a layout actor visible");
        Access::action(*world, { { "op", "set_npc_visibility" }, { "map", npcMap }, { "visible", npcs } });
        before = world->observe();
        rejects([&] {
            Access::action(*world,
                           { { "op", "set_npc_visibility" }, { "map", npcMap }, { "visible", { "undeclared" } } });
        });
        check(world->observe() == before, "Bad NPC visibility changed state");
        const auto roles = resources.json("events.json").at("party_roles");
        Access::action(*world, { { "op", "grid_walk_animation" }, { "frozen", true } });
        check(world->observe().at("animation").at("frozen") == true, "Grid animation policy did not freeze");
        Access::action(*world, { { "op", "pixel_walk_animation" }, { "disabled_roles", { roles.at(0) } } });
        check(world->observe().at("animation").at("disabled") == tt::Json::array({ roles.at(0) }),
              "Pixel animation did not use named roles");
        Access::action(*world, { { "op", "grid_walk_animation" }, { "frozen", false } });
        Access::action(*world, { { "op", "pixel_walk_animation" }, { "disabled_roles", tt::Json::array() } });
        for(const auto& invalid :
            tt::Json::array({ { { "op", "stage_roles" },
                                { "actors", tt::Json::array({ { { "actor", roles.at(0) },
                                                                { "reference", { { "kind", "unknown" }, { "id", 1 } } },
                                                                { "position", { 0, 0, 0 } },
                                                                { "facing", 0 },
                                                                { "conversation", "" } } }) } },
                              { { "op", "pixel_walk_animation" }, { "disabled_roles", { "undeclared" } } },
                              { { "op", "set_hidden_party" }, { "hidden_roles", { "undeclared" } } },
                              { { "op", "set_progress" }, { "flag", "undeclared" } } })) {
            before = world->observe();
            rejects([&] { Access::action(*world, invalid); });
            check(world->observe() == before, "Rejected named-domain declaration changed world state");
        }
        Access::action(*world, { { "op", "set_hidden_party" }, { "hidden_roles", { roles.at(0) } } });
        check(Access::leader(*world).visibility == tt::SceneActorVisibility::Hidden,
              "Hidden-role policy did not apply to the active named actor");
        Access::action(*world, { { "op", "set_hidden_party" }, { "hidden_roles", tt::Json::array() } });
        world = tt::test::stableNewGameSession(content);
        const auto counter = Access::variables(*world).begin().key();
        tt::WorldSession independentSession(content);
        const auto independentState = Access::variables(independentSession);
        check(Observation::sharesStory(*world, independentSession), "Sessions copied the same static story resources");
        Access::action(*world, { { "op", "set_variable" }, { "key", counter }, { "value", 7 } });
        Access::action(*world, { { "op", "increment_variable" }, { "key", counter }, { "value", 2 } });
        check(Access::variables(*world).at(counter) == 9, "Named campaign counter did not set/increment");
        check(Access::variables(independentSession) == independentState,
              "A shared story resource leaked session progress");
        Access::action(*world, { { "op", "set_variable" }, { "key", counter }, { "value", 65535 } });
        Access::action(*world, { { "op", "increment_variable" }, { "key", counter }, { "value", 1 } });
        check(Access::variables(*world).at(counter) == 65536, "Campaign counter wrapped at 16 bits");
        Access::action(*world, { { "op", "set_variable" }, { "key", counter }, { "value", UINT64_MAX } });
        rejects(
            [&] { Access::action(*world, { { "op", "increment_variable" }, { "key", counter }, { "value", 1 } }); });
        check(Access::variables(*world).at(counter) == UINT64_MAX, "Counter overflow changed progress");
        const auto variables = Access::variables(*world);
        rejects([&] { Access::action(*world, { { "op", "set_variable" }, { "key", "undeclared" }, { "value", 1 } }); });
        check(Access::variables(*world) == variables, "Unknown variable changed declared counters");
        for(unsigned start : { 0u, 1u }) {
            Access::action(*world, { { "op", "set_variable" }, { "key", counter }, { "value", start } });
            Access::program(*world, "component.condition");
            for(unsigned i = 0; i < 4 && Access::running(*world); ++i) world->step();
            check(!Access::running(*world) && Access::variables(*world).at(counter) == (start ? 2 : 1),
                  "Scheduler did not execute the selected condition arm");
        }
        for(unsigned facing : { 0u, 1u }) {
            Access::action(*world, { { "op", "set_pose" }, { "actor", roles.at(0) }, { "pose", facing * 4 } });
            Access::program(*world, "component.facing");
            for(unsigned i = 0; i < 4 && Access::running(*world); ++i) world->step();
            check(!Access::running(*world) && Access::variables(*world).at(counter) == (facing ? 2 : 1),
                  "Facing branch did not execute its declared arm");
        }
        Access::action(*world, { { "op", "set_pose" }, { "actor", roles.at(0) }, { "pose", 8 } });
        Access::program(*world, "component.facing");
        const auto selectedState = Access::variables(*world);
        rejects([&] { world->step(); });
        check(Access::variables(*world) == selectedState, "Unknown facing arm changed named state");
        Access::program(*world, "component.loop");
        const auto loopState = Access::variables(*world);
        rejects([&] { world->step(); });
        check(Access::variables(*world) == loopState, "Instruction budget guard altered named progress");
        world = tt::test::stableNewGameSession(content);
        const tt::Json grant = {
            { "op", "grant_item" }, { "value", 1 }, { "success", "awarded" }, { "failure", "full" }
        };
        check(Access::action(*world, grant) == "awarded" && Access::quantity(*world, 1) == 1,
              "Grant did not follow its success branch");
        world = tt::WorldSession::fromCheckpoint(content, tt::test::fullBagFixture(world->checkpoint()));
        const auto full = Access::quantity(*world, 1);
        check(Access::action(*world, grant) == "full" && Access::quantity(*world, 1) == full,
              "Full bag grant changed stock or followed success");
        world = tt::test::stableNewGameSession(content);
        Access::message(*world);
        check(world->talking() && !world->canSave(), "Authored dialogue did not hold its context");
        for(unsigned i = 0; i < 2000 && world->talking(); ++i)
            world->step(i % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        check(!world->talking(), "Authored dialogue did not return cleanly");
        world = tt::test::stableNewGameSession(content);
        Access::action(*world, { { "op", "shop" }, { "shop", "shop_000" } });
        check(world->interaction().kind == tt::WorldInteractionKind::Shop && !world->canSave(),
              "Shop did not hold a stable-save gate");
        auto tap = [&](tt::InputAction key) {
            world->step(tt::InputActions{});
            world->step(key);
        };
        const unsigned item = resources.json("shops.json").at("shops").at("shop_000").at(0);
        unsigned price = 0;
        for(const auto& row : resources.json("items.json").at("items"))
            if(row.at("id").get<unsigned>() == item) {
                price = row.at("price").get<unsigned>();
                break;
            }
        const auto gold = world->observe().at("gold").get<uint64_t>();
        tap(tt::InputAction::Confirm);
        tap(tt::InputAction::Confirm);
        tap(tt::InputAction::East);
        tap(tt::InputAction::Confirm);
        check(Access::quantity(*world, item) == 1 && world->observe().at("gold") == gold - price,
              "Shop purchase did not exchange the declared price for stock");
        tap(tt::InputAction::Cancel);
        tap(tt::InputAction::Cancel);
        check(world->interaction().kind == tt::WorldInteractionKind::None && Access::ready(*world),
              "Shop exit did not release its event");
        for(const auto* operation : { "reward", "treasure" }) {
            auto checkpoint = tt::test::stableNewGameCheckpoint(content);
            checkpoint.at("field")["gold"] = UINT32_MAX;
            world = tt::WorldSession::fromCheckpoint(content, checkpoint);
            auto input = tt::Json{ { "op", operation }, { "reward", { { "kind", "cash" }, { "amount", 1000 } } } };
            if(std::string(operation) == "reward") input["from_backup"] = false;
            const auto old = world->observe().at("gold").get<uint64_t>();
            Access::action(*world, input);
            check(world->observe().at("gold") == old + 1000, "Reward action changed its declared cash amount");
            check(world->fieldInteraction().treasureState().collectWorldTreasure ==
                      (std::string(operation) == "treasure"),
                  "Source reward incorrectly collected a map treasure");
        }
        world = tt::test::stableNewGameSession(content);
        Access::action(*world, { { "op", "remember_formation" } });
        Access::action(*world,
                       { { "op", "select_party_tactic" }, { "reward", { { "kind", "tactic" }, { "id", 1 } } } });
        check(world->interaction().kind == tt::WorldInteractionKind::TacticRecipient &&
                  world->fieldInteraction().treasureState().fromBackup,
              "Party tactic selection lost remembered-party context");
        world = tt::test::stableNewGameSession(content);
        Access::fixtureMembers(*world);
        Access::action(*world, { { "op", "set_formation" }, { "members", { 1, 2, 0, 0, 0, 0, 0, 0, 0 } } });
        Access::action(*world, { { "op", "remember_formation" } });
        Access::action(*world, { { "op", "set_formation" }, { "members", { 2, 1, 0, 0, 0, 0, 0, 0, 0 } } });
        Access::action(*world, { { "op", "restore_formation" } });
        check(world->party().snapshot().formation[0] == 1 && world->party().snapshot().formation[1] == 2,
              "Formation restore did not restore remembered identities");
        Access::action(
            *world,
            { { "op", "assemble_formation" }, { "members", { 1, 0, 0, 0, 0, 0, 0, 0, 0 } }, { "retain", { 2 } } });
        check(world->party().snapshot().formation[1] == 2, "Assembled formation did not retain its declared member");
        const auto castLayout = [&] {
            auto actors = world->sceneActors().encode().at("actors");
            actors.erase(std::remove_if(actors.begin(), actors.end(),
                                        [](const auto& actor) { return actor.at("source") == "map"; }),
                         actors.end());
            return actors;
        };
        const auto base = castLayout();
        const auto at = Access::leader(*world).position;
        Access::action(*world,
                       { { "op", "cast_actors" },
                         { "operations", tt::Json::array({ { { "op", "place_actor" },
                                                             { "actor", "component.cast" },
                                                             { "reference", { { "kind", "character" }, { "id", 1 } } },
                                                             { "position", { at.x, at.y, 0 } } } }) } });
        Access::action(*world, { { "op", "move_actors" },
                                 { "space", "pixel" },
                                 { "speed", 2 },
                                 { "targets", tt::Json::array({ { { "actor", "component.cast" },
                                                                  { "position", { at.x + 4, at.y, 4 } } } }) } });
        for(unsigned i = 0; i < 100 && Access::moving(*world); ++i) world->step(tt::InputActions{});
        check(!Access::moving(*world) && world->sceneActors().actor("component.cast").position.x == at.x + 4,
              "Named actor move did not complete");
        Access::action(*world,
                       { { "op", "actor_state" },
                         { "targets", tt::Json::array({ { { "actor", "component.cast" }, { "pose", 8 } } }) } });
        check(world->sceneActors().actor("component.cast").position.pose() == 8, "Actor state action lost its pose");
        Access::action(*world, { { "op", "actor_reaction" },
                                 { "effect", "pulse" },
                                 { "targets", tt::Json::array({ { { "actor", "component.cast" } } }) } });
        for(unsigned i = 0; i < 100 && Access::moving(*world); ++i) world->step(tt::InputActions{});
        check(!Access::moving(*world), "Named actor reaction did not finish");
        Access::action(*world, { { "op", "release_actors" },
                                 { "targets", tt::Json::array({ { { "actor", "component.cast" } } }) } });
        Access::action(*world, { { "op", "release_cast" } });
        check(castLayout() == base, "Release actions did not restore displaced actors");
        Access::action(*world, { { "op", "position_actor" }, { "actor", "领队" }, { "x", at.x + 4 }, { "y", at.y } });
        check(Access::leader(*world).position.x == at.x + 4, "Position action did not address a named role");
        const auto camera = world->observe().at("camera");
        Access::action(*world, { { "op", "pan_camera" },
                                 { "x", camera.at("x").get<int>() / 32 + 1 },
                                 { "y", camera.at("y").get<int>() / 32 },
                                 { "speed", 4 },
                                 { "asynchronous", true },
                                 { "policy", "start" } });
        Access::action(*world, { { "op", "await_camera" } });
        check(!Access::ready(*world), "Await camera did not attach to the asynchronous operation");
        for(unsigned i = 0; i < 100 && Access::camera(*world); ++i) world->step(tt::InputActions{});
        check(!Access::camera(*world) && Access::ready(*world), "Awaited camera did not complete and release");
        before = world->observe();
        rejects([&] { Access::action(*world, { { "op", "undeclared_action" } }); });
        check(world->observe() == before, "Unknown action changed state");
        world = tt::test::stableNewGameSession(content);
        const auto origin = Access::leader(*world).position;
        const int destinationX = origin.x / 32 + 1, destinationY = origin.y / 32;
        const auto walkWith = [&](tt::Json followers) {
            Access::action(*world, { { "op", "walk_leader" },
                                     { "x", destinationX },
                                     { "y", destinationY },
                                     { "speed", 2 },
                                     { "await_arrival", true },
                                     { "followers", { { "kind", "selected" }, { "ids", std::move(followers) } } } });
        };
        before = world->observe();
        rejects([&] { walkWith({ 1 }); });
        check(world->observe() == before, "A leader listed as its own follower changed movement state");
        walkWith(tt::Json::array());
        check(!world->freeToMove() && !world->canSave(), "Authored walking did not hold movement/save gates");
        for(unsigned i = 0; i < 100 && !world->freeToMove(); ++i) world->step(tt::InputActions{});
        const auto& walked = Access::leader(*world).position;
        check(world->freeToMove() && walked.x == destinationX * 32 && walked.y == destinationY * 32,
              "Authored leader walk did not reach its cell");
        world = tt::test::stableNewGameSession(content);
        Access::fixtureMembers(*world);
        const auto followerStart = world->sceneActors().actor("party/2").position;
        walkWith({ 2 });
        for(unsigned i = 0; i < 100 && !world->freeToMove(); ++i) world->step(tt::InputActions{});
        const auto& followerEnd = world->sceneActors().actor("party/2").position;
        check(world->freeToMove() && followerEnd.x == followerStart.x + 32 && followerEnd.y == followerStart.y,
              "Selected walking follower did not preserve its offset");
        world->drainAudio();
        const auto music = resources.json("assets/audio/manifest.json").at("tracks").at(0).at("command");
        Access::action(*world, { { "op", "music" }, { "value", music } });
        Access::action(*world, { { "op", "sound" }, { "value", unsigned(SoundSignal::BattleCursor) } });
        check(world->drainAudio() == std::vector<tt::PlaybackRequest>{ tt::MusicId(music.get<uint16_t>()),
                                                                       world->soundCommand(SoundSignal::BattleCursor) },
              "Music/sound actions did not publish ordered domain requests");
        world = tt::test::stableNewGameSession(content);
        Access::action(*world, { { "op", "assemble_formation" },
                                 { "members", { 1, 0, 0, 0, 0, 0, 0, 0, 0 } },
                                 { "retain", tt::Json::array() } });
        const auto partyBeforeBattle = world->party().encode();
        Access::action(*world, { { "op", "battle" }, { "value", 0 } });
        check(world->battling() && !world->canSave() && world->battle().state.clock.allyCount == 1 &&
                  world->battle().state.party[0].id == 1 && world->party().encode() == partyBeforeBattle,
              "Battle did not consume the assembled team order without changing the roster");
        world = tt::test::stableNewGameSession(content);
        const auto narration = resources.json("narration.json").at("messages").begin().key();
        Access::action(*world, { { "op", "full_screen_message" }, { "value", std::stoul(narration) } });
        check(Observation::narration(*world) && !Access::ready(*world), "Narration did not hold its event");
        world = tt::test::stableNewGameSession(content);
        Access::action(*world, { { "op", "credits" } });
        check(Observation::credits(*world) && !Access::ready(*world), "Credits did not hold its event");
        world = tt::test::stableNewGameSession(content);
        Access::action(*world, { { "op", "ending_card" } });
        check(world->finished() && Observation::credits(*world) && !world->canSave(),
              "Ending action did not enter its terminal state");
        Access::nextPlaythrough(content);
        Access::nextPlaythroughResetsTreasures(content);
        Access::taodongInnAcceptsAndDeclines(content);
        Access::jiangxiaRescueAndXiangyangFort(content, output);
        Access::treasureCapacityAndTacticDuplicates(content);
        Access::hulaoPassChests(content);
        Access::xuzhouCourtHasNoMessenger(content);
        Access::taodongOrderStillComesFromLousang(content);
        Access::taodongTrainingRewardCanBeClaimedOnce(content);
        world = tt::test::stableNewGameSession(content);
        world->step(tt::InputAction::Menu);
        auto recordTap = [&](tt::InputAction key) {
            world->step(tt::InputActions{});
            world->step(key);
        };
        for(unsigned i = 0; i < 8; ++i) recordTap(tt::InputAction::South);
        recordTap(tt::InputAction::Confirm);
        check(world->fieldInteraction().menuState().page == tt::MenuPage::Records, "Three-slot save menu did not open");
        recordTap(tt::InputAction::East);
        recordTap(tt::InputAction::Confirm);
        recordTap(tt::InputAction::South);
        recordTap(tt::InputAction::South);
        recordTap(tt::InputAction::Confirm);
        const auto request = world->takeRecordRequest();
        check(request && request->action == tt::RecordAction::Load && request->slot == 2,
              "Three-slot save menu did not request the selected slot");
        check(world->fieldInteraction().menuState().stage == tt::MenuStage::Overview,
              "Save menu did not return to actions");
        std::cout << "PASS constructed event domain effects, field followers, map entry, three-slot request and "
                     "narration/end states; no natural-route or BIN claim\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
