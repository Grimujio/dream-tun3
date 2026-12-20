#include "story_checkpoint_fixture.hpp"
#include "story_test_fixture.hpp"
#include "tt/world/session.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace tt;

struct EventSpec {
    std::string eventKey;
    std::string entryNode;
    unsigned map = 0;
    unsigned visual = 0;
    bool hasExplicitMap = false;
    std::set<unsigned> recruitedCharacters;
    bool hasJiangWeiCondition = false;
    bool hasStageOrFormationOrBattle = false;
    bool isEnding = false;
    bool isSystemBattle = false;
};

std::string eventKeyOf(const std::string& node) {
    const auto first = node.find('/');
    if(first == std::string::npos) return node;
    const auto second = node.find('/', first + 1);
    return second == std::string::npos ? node : node.substr(0, second);
}

std::vector<EventSpec> discoverEvents(const Content& content) {
    const ResourceBundle resources(content);
    const auto& eventsDoc = resources.json("events.json");
    const auto& nodes = eventsDoc.at("nodes");
    const std::string systemBattle = eventsDoc.value("system_battle", std::string{});

    // Map entry node -> (map, visual) from triggers/progress/buildings/npcs.
    std::map<std::string, std::pair<unsigned, unsigned>> nodeMap;
    std::map<std::string, std::string> eventEntry;

    auto registerEntry = [&](const std::string& target, std::optional<std::pair<unsigned, unsigned>> scene) {
        if(!nodes.contains(target)) return;
        const auto ev = eventKeyOf(target);
        if(!eventEntry.count(ev)) eventEntry[ev] = target;
        if(scene && !nodeMap.count(ev)) nodeMap[ev] = *scene;
    };

    if(eventsDoc.contains("start") && eventsDoc.at("start").contains("node")) {
        const auto& st = eventsDoc.at("start");
        registerEntry(st.at("node").get<std::string>(),
                      std::make_pair(st.value("map", 0u), st.value("visual", 0u)));
    }
    if(resources.contains("map_triggers.json")) {
        const auto& triggers = resources.json("map_triggers.json");
        if(triggers.contains("scenes")) {
            for(const auto& sceneEntry : triggers.at("scenes").items()) {
                const auto key = sceneEntry.key();
                const auto colon = key.find(':');
                unsigned m = 0, v = 0;
                if(colon != std::string::npos) {
                    m = static_cast<unsigned>(std::stoul(key.substr(0, colon)));
                    v = static_cast<unsigned>(std::stoul(key.substr(colon + 1)));
                }
                for(const auto& cell : sceneEntry.value().items()) {
                    if(cell.value().contains("target"))
                        registerEntry(cell.value().at("target").get<std::string>(), std::make_pair(m, v));
                }
            }
        }
    }
    if(resources.contains("map_progress.json")) {
        const auto& prog = resources.json("map_progress.json");
        if(prog.contains("maps")) {
            for(const auto& mapEntry : prog.at("maps").items()) {
                const unsigned m = static_cast<unsigned>(std::stoul(mapEntry.key()));
                for(const auto& rule : mapEntry.value()) {
                    if(rule.contains("trigger") && rule.at("trigger").contains("target"))
                        registerEntry(rule.at("trigger").at("target").get<std::string>(), std::make_pair(m, m));
                }
            }
        }
    }
    if(resources.contains("buildings.json")) {
        const auto& bld = resources.json("buildings.json");
        if(bld.contains("instances")) {
            for(const auto& inst : bld.at("instances")) {
                const unsigned m = inst.value("map", 0u);
                const unsigned v = inst.value("visual", m);
                if(inst.contains("parts")) {
                    for(const auto& part : inst.at("parts")) {
                        if(part.contains("target") && part.at("target").is_string() &&
                           !part.at("target").get<std::string>().empty())
                            registerEntry(part.at("target").get<std::string>(), std::make_pair(m, v));
                    }
                }
            }
        }
    }
    if(eventsDoc.contains("campaign") && eventsDoc.at("campaign").contains("triggers")) {
        for(const auto& trig : eventsDoc.at("campaign").at("triggers")) {
            if(trig.contains("entry")) {
                const unsigned m = trig.value("map", 0u);
                registerEntry(trig.at("entry").get<std::string>(), std::make_pair(m, m));
            }
        }
    }
    if(resources.contains("npc_dialogues.json")) {
        const auto& nd = resources.json("npc_dialogues.json");
        if(nd.contains("groups")) {
            for(const auto& grp : nd.at("groups").items()) {
                if(!grp.value().contains("profiles")) continue;
                for(const auto& prof : grp.value().at("profiles").items()) {
                    if(!prof.value().contains("continuation") || prof.value().at("continuation").is_null()) continue;
                    const auto& cont = prof.value().at("continuation");
                    for(const auto& kv : cont.items()) {
                        if(kv.value().is_string()) {
                            registerEntry(kv.value().get<std::string>(), std::nullopt);
                        } else if(kv.value().is_object() && kv.value().contains("regions")) {
                            for(const auto& reg : kv.value().at("regions").items())
                                if(reg.value().is_string())
                                    registerEntry(reg.value().get<std::string>(), std::nullopt);
                        }
                    }
                }
            }
        }
    }

    // Group all nodes by event key to ensure every single authored event is covered.
    std::map<std::string, EventSpec> specs;
    for(const auto& item : nodes.items()) {
        const std::string& nodeKey = item.key();
        const auto& node = item.value();
        const std::string ev = eventKeyOf(nodeKey);
        auto& spec = specs[ev];
        if(spec.eventKey.empty()) {
            spec.eventKey = ev;
            if(eventEntry.count(ev)) {
                spec.entryNode = eventEntry[ev];
            } else {
                const std::string candidateEntry = ev + "/entry";
                spec.entryNode = nodes.contains(candidateEntry) ? candidateEntry : nodeKey;
            }
            if(nodeMap.count(ev)) {
                spec.map = nodeMap[ev].first;
                spec.visual = nodeMap[ev].second;
                spec.hasExplicitMap = true;
            }
        }
        const std::string op = node.value("op", std::string{});
        if(op == "recruit_character" && node.contains("value"))
            spec.recruitedCharacters.insert(node.at("value").get<unsigned>());
        if(op == "stage_roles" || op == "end_stage" || op == "assemble_formation" || op == "set_formation" ||
           op == "restore_formation" || op == "recruit_character" || op == "battle")
            spec.hasStageOrFormationOrBattle = true;
        if(op == "ending_card" || op == "credits") spec.isEnding = true;
        if(nodeKey == systemBattle) spec.isSystemBattle = true;
        if(node.contains("participants") && !node.at("participants").empty()) spec.hasJiangWeiCondition = true;
    }

    std::vector<EventSpec> result;
    result.reserve(specs.size());
    for(auto& kv : specs) result.push_back(std::move(kv.second));
    return result;
}

Json visibleActorsSignature(const WorldSession& world) {
    const auto& actors = world.sceneActors().snapshot().actors;
    const auto& mask = world.presentationMask();
    if(mask.size() != actors.size()) throw std::runtime_error("presentationMask size mismatch");
    std::vector<Json> rows;
    rows.reserve(actors.size());
    for(size_t i = 0; i < actors.size(); ++i) {
        if(!mask[i]) continue;
        const auto& a = actors[i];
        if(a.visibility == SceneActorVisibility::Hidden) continue;
        rows.push_back(Json::array({ a.reference.kind == SceneActorKind::Character ? 0 : 1, a.reference.id,
                                     a.position.x, a.position.y, static_cast<unsigned>(a.position.pose()),
                                     static_cast<unsigned>(a.visibility) }));
    }
    std::sort(rows.begin(), rows.end());
    Json arr = Json::array();
    for(auto& r : rows) arr.push_back(std::move(r));
    return arr;
}

Json leaderSignature(const WorldSession& world) {
    const auto& actors = world.sceneActors().snapshot().actors;
    for(const auto& a : actors) {
        if(a.source == SceneActorSource::Party && a.role == u8"领队") {
            return Json{ { "id", a.reference.id },
                         { "x", a.position.x },
                         { "y", a.position.y },
                         { "facing", static_cast<unsigned>(a.position.facing) } };
        }
    }
    return nullptr;
}

std::unique_ptr<WorldSession> makeReplaySession(const Content& content, const Json& baseCheckpoint,
                                                const EventSpec& spec, const std::vector<CharacterId>& members,
                                                unsigned playthrough = 1) {
    auto world = WorldSession::fromCheckpoint(content, baseCheckpoint);
    if(playthrough >= 2) {
        // Set up NG+ via checkpoint playthrough field + all characters carried.
        auto cp = baseCheckpoint;
        cp["playthrough"] = playthrough;
        world = WorldSession::fromCheckpoint(content, cp);
    }
    // Build requested party with level-5000 members so battles resolve cleanly.
    auto party = world->party();
    PartySnapshot snap = party.snapshot();
    std::fill(snap.formation.begin(), snap.formation.end(), 0);
    std::fill(snap.barracks.begin(), snap.barracks.end(), 0);
    snap.rear.clear();
    size_t seat = 0;
    for(const auto id : members) {
        if(seat >= snap.formation.size()) break;
        if(playthrough == 1 && spec.recruitedCharacters.count(id)) continue;
        auto record = party.characterAtLevel(id, 5000);
        record.equipment = party.character(id).equipment;
        snap.records[id] = record;
        snap.formation[seat++] = id;
    }
    if(seat == 0) {
        const CharacterId fallback = spec.recruitedCharacters.count(1u) ? 2u : 1u;
        auto record = party.characterAtLevel(fallback, 5000);
        record.equipment = party.character(fallback).equipment;
        snap.records[fallback] = record;
        snap.formation[0] = fallback;
    }
    world->commitParty(std::move(snap));

    // Move session to event's triggering map if known and different from current map.
    if(spec.hasExplicitMap) {
        std::string next;
        try {
            auto prep = tt::test::instruction(
                { { "op", "prepare_scene" }, { "map", spec.map }, { "visual", spec.visual } });
            world->executeEventAction(std::get<EventInstruction>(prep), next);
            auto commit = tt::test::instruction({ { "op", "commit_scene" } });
            world->executeEventAction(std::get<EventInstruction>(commit), next);
        } catch(const std::exception&) {
            // Some map_progress/building entries use map id as visual fallback; ignore if not a playable scene.
        }
    }
    // Ensure leader starts at a clean deterministic spot on the triggering map.
    return world;
}

struct ReplayResult {
    Json trace;
    bool completed = false;
    bool hitEnding = false;
    std::string error;
};

ReplayResult runEventReplay(WorldSession& world, const EventSpec& spec, bool checkStrictPostRefactor) {
    ReplayResult result;
    Json keyframes = Json::array();
    Json battles = Json::array();
    Json dialogues = Json::array();

    const auto formationBefore = world.party().snapshot().formation;
    const auto barracksBefore = world.party().snapshot().barracks;

    std::string lastDialogue;
    std::string lastNode;
    bool inBattle = false;

    auto recordKeyframe = [&](const char* kind) {
        const auto obs = world.observe();
        const unsigned m = obs.at("map").get<unsigned>();
        const unsigned v = obs.at("visual").get<unsigned>();
        const auto vis = visibleActorsSignature(world);
        const auto camX = obs.at("camera").at("x").get<int>();
        const auto camY = obs.at("camera").at("y").get<int>();
        keyframes.push_back(Json{ { "k", kind },
                                  { "m", m },
                                  { "v", v },
                                  { "cx", camX },
                                  { "cy", camY },
                                  { "vis", vis } });
    };

    try {
        world.startEvent({ spec.entryNode });
        constexpr unsigned maxFrames = 30000;
        for(unsigned frame = 0; frame < maxFrames; ++frame) {
            if(checkStrictPostRefactor) {
                // Hard invariant: no Story actor may use a party role name, and no duplicate
                // visible CharacterId across Party and Story simultaneously.
                const auto& actors = world.sceneActors().snapshot().actors;
                const auto& mask = world.presentationMask();
                std::set<unsigned> visiblePartyChars, visibleStoryChars;
                for(size_t i = 0; i < actors.size(); ++i) {
                    const auto& a = actors[i];
                    if(a.source == SceneActorSource::Story) {
                        if(a.role == u8"领队" || a.role.rfind(u8"同伴", 0) == 0)
                            throw std::runtime_error("Story actor occupied party role: " + a.role);
                    }
                    if(mask[i] && a.visibility != SceneActorVisibility::Hidden &&
                       a.reference.kind == SceneActorKind::Character) {
                        if(a.source == SceneActorSource::Party) visiblePartyChars.insert(a.reference.id);
                        if(a.source == SceneActorSource::Story) visibleStoryChars.insert(a.reference.id);
                    }
                }
                for(const auto id : visiblePartyChars) {
                    if(visibleStoryChars.count(id))
                        throw std::runtime_error("Duplicate visible character across Party and Story: " +
                                                 std::to_string(id));
                }
            }

            if(world.ending()) {
                result.hitEnding = true;
                result.completed = true;
                recordKeyframe("ending");
                break;
            }
            if(world.finished()) {
                result.completed = true;
                recordKeyframe("finished");
                break;
            }
            if(world.freeToMove() && frame > 0) {
                WorldLayeredFrame layered;
                world.buildLayeredFrame(layered, 1.0);
                result.completed = true;
                recordKeyframe("end");
                break;
            }

            if(world.battling()) {
                const auto& b = world.battle();
                if(!inBattle) {
                    inBattle = true;
                    battles.push_back(Json{ { "kind", b.state.kind }, { "party", world.activePartyMembers() } });
                    recordKeyframe("battle");
                }
                if(b.phase == BattlePhase::Running) {
                    for(const auto slot : b.readyAllies()) {
                        if(const auto target = b.preferredTarget(slot, {}))
                            world.battleCommand({ slot, BattleAttack{ *target } });
                    }
                }
                world.step(frame % 5 == 0 ? InputAction::Confirm : InputActions{});
                continue;
            }
            inBattle = false;

            if(world.talking()) {
                const auto msg = world.observe().value("last_message", std::string{});
                if(msg != lastDialogue) {
                    lastDialogue = msg;
                    dialogues.push_back(msg);
                    recordKeyframe("dialogue");
                }
                world.step(frame % 3 == 0 ? InputAction::Confirm : InputActions{});
                continue;
            }

            const auto interactionKind = world.interaction().kind;
            if(interactionKind == WorldInteractionKind::Shop || interactionKind == WorldInteractionKind::Menu) {
                world.step(frame % 2 == 1 ? InputAction::Cancel : InputActions{});
                continue;
            }
            if(interactionKind == WorldInteractionKind::Treasure) {
                const InputActions act = (frame % 4 == 1) ? InputActions{ InputAction::Confirm }
                                         : (frame % 4 == 3) ? InputActions{ InputAction::Cancel }
                                                            : InputActions{};
                world.step(act);
                continue;
            }

            const auto curNode = world.eventNode();
            if(curNode != lastNode) {
                lastNode = curNode;
                // Record a keyframe when visible actors change at step boundaries.
                const auto vis = visibleActorsSignature(world);
                if(keyframes.empty() || keyframes.back().at("vis") != vis) recordKeyframe("step");
            }

            world.step(frame % 11 == 0 ? InputAction::Confirm : InputActions{});
        }

        if(!result.completed) {
            result.error = "Event did not finish within frame budget: " + spec.eventKey + " at " + world.eventNode();
            return result;
        }

        const auto endObs = world.observe();
        result.trace = Json{
            { "event", spec.eventKey },
            { "entry", spec.entryNode },
            { "end_map", endObs.at("map") },
            { "end_visual", endObs.at("visual") },
            { "leader", leaderSignature(world) },
            { "formation", world.party().snapshot().formation },
            { "barracks", world.party().snapshot().barracks },
            { "can_save", world.canSave() },
            { "ending", result.hitEnding },
            { "dialogues", std::move(dialogues) },
            { "battles", std::move(battles) },
            { "keyframes", std::move(keyframes) },
        };

        if(world.playthrough() >= 2) {
            if(world.party().snapshot().formation != formationBefore ||
               world.party().snapshot().barracks != barracksBefore) {
                result.error = "NG+ party was mutated by event: " + spec.eventKey;
            }
        }
    } catch(const std::exception& ex) {
        result.error = std::string(ex.what()) + " (event=" + spec.eventKey + ", node=" + world.eventNode() + ")";
    }
    return result;
}

} // namespace

int main(int argc, char** argv) try {
    if(argc < 2) {
        std::cerr << "Usage: story_full_replay_tests <content_dir> [--record <path> | --verify <path>]\n";
        return 2;
    }
    const std::string contentDir = argv[1];
    std::string mode = "check";
    std::string tracePath;
    std::string filterEvent;
    if(argc >= 4) {
        mode = argv[2];
        tracePath = argv[3];
    }
    if(argc >= 5) filterEvent = argv[4];

    const Content content(contentDir);
    const auto baseCheckpoint = tt::test::stableNewGameCheckpoint(content);
    const auto events = discoverEvents(content);
    std::cout << "Discovered " << events.size() << " events.\n";

    std::map<std::string, Json> baseline;
    if(mode == "--verify") {
        std::ifstream in(tracePath);
        if(!in) {
            std::cerr << "Cannot open baseline trace: " << tracePath << "\n";
            return 2;
        }
        std::string line;
        while(std::getline(in, line)) {
            if(line.empty()) continue;
            auto row = Json::parse(line);
            auto key = row.at("event").get<std::string>();
            baseline[std::move(key)] = std::move(row);
        }
        std::cout << "Loaded " << baseline.size() << " baseline traces.\n" << std::flush;
    }

    std::ofstream out;
    if(mode == "--record") {
        out.open(tracePath, std::ios::binary | std::ios::trunc);
        if(!out) {
            std::cerr << "Cannot open output trace: " << tracePath << "\n";
            return 2;
        }
    }

    const std::vector<CharacterId> defaultP1 = { 1u, 2u, 3u, 4u };
    const std::vector<CharacterId> permutedP1 = { 9u, 3u, 2u, 5u, 6u, 7u };
    const std::vector<CharacterId> ngPlusFull = { 8u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 9u };
    unsigned passed = 0, failed = 0, skipped = 0;

    auto verifyRun = [&](const EventSpec& spec, const std::vector<CharacterId>& members, unsigned playthrough,
                         const char* label) -> bool {
        auto world = makeReplaySession(content, baseCheckpoint, spec, members, playthrough);
        auto res = runEventReplay(*world, spec, true);
        if(!res.error.empty()) {
            std::cerr << "[FAIL][" << label << "] " << res.error << "\n";
            return false;
        }
        const auto& actors = world->sceneActors().snapshot().actors;
        for(const auto& a : actors) {
            if(a.source == SceneActorSource::Story) {
                std::cerr << "[FAIL][" << label << "] Leaked Story actor after " << spec.eventKey << ": " << a.name
                          << "\n";
                return false;
            }
        }
        if(!res.hitEnding && !world->finished()) {
            if(!world->canSave()) {
                std::cerr << "[FAIL][" << label << "] Cannot save after " << spec.eventKey << "\n";
                return false;
            }
            const auto cp = world->checkpoint();
            auto restored = WorldSession::fromCheckpoint(content, cp);
            if(!restored->canSave()) {
                std::cerr << "[FAIL][" << label << "] Restored checkpoint not saveable after " << spec.eventKey << "\n";
                return false;
            }
        }
        return true;
    };

    if(mode == "check") {
        // Default ctest mode: verify every staged/formation/battle/recruitment event under
        // Playthrough 1 (default + Wei Yan leader permuted) and Playthrough 2 (NG+ nobody leaves).
        for(const auto& spec : events) {
            if(spec.isSystemBattle || !spec.hasStageOrFormationOrBattle ||
               (!filterEvent.empty() && spec.eventKey != filterEvent)) {
                ++skipped;
                continue;
            }
            if(!verifyRun(spec, defaultP1, 1, "P1-default") || !verifyRun(spec, permutedP1, 1, "P1-permuted") ||
               !verifyRun(spec, ngPlusFull, 2, "NG+-frozen")) {
                ++failed;
                continue;
            }
            ++passed;
        }
        std::cout << "Summary (check P1-default + P1-permuted + NG+): passed=" << passed << ", failed=" << failed
                  << ", skipped=" << skipped << "\n";
        return failed == 0 ? 0 : 1;
    }

    for(const auto& spec : events) {
        if(spec.isSystemBattle || (!filterEvent.empty() && spec.eventKey != filterEvent)) {
            ++skipped;
            continue;
        }
        auto world = makeReplaySession(content, baseCheckpoint, spec, defaultP1, 1);
        const bool strict = (mode != "--record");
        auto res = runEventReplay(*world, spec, strict);
        if(!res.error.empty()) {
            std::cerr << "[FAIL] " << res.error << "\n";
            ++failed;
            continue;
        }
        if(strict) {
            // Post-refactor strict checks
            const auto& actors = world->sceneActors().snapshot().actors;
            for(const auto& a : actors) {
                if(a.source == SceneActorSource::Story) {
                    std::cerr << "[FAIL] Leaked Story actor after " << spec.eventKey << ": " << a.name << "\n";
                    ++failed;
                    goto next_event;
                }
            }
            if(!res.hitEnding && !world->finished()) {
                if(!world->canSave()) {
                    std::cerr << "[FAIL] Cannot save after " << spec.eventKey << "\n";
                    ++failed;
                    goto next_event;
                }
                const auto cp = world->checkpoint();
                auto restored = WorldSession::fromCheckpoint(content, cp);
                if(!restored->canSave()) {
                    std::cerr << "[FAIL] Restored checkpoint not saveable after " << spec.eventKey << "\n";
                    ++failed;
                    goto next_event;
                }
            }
        }
        if(mode == "--record") {
            out << res.trace.dump() << "\n";
        } else if(mode == "--verify") {
            const auto it = baseline.find(spec.eventKey);
            if(it == baseline.end()) {
                std::cerr << "[DIFF] New event missing from baseline: " << spec.eventKey << "\n";
                ++failed;
                goto next_event;
            }
            const auto& expected = it->second;
            // Compare end state, dialogues, battles, and keyframes (ignoring entry node key string).
            bool match = true;
            auto normDialogues = [](const Json& arr) {
                Json out = Json::array();
                for(const auto& item : arr) {
                    auto s = item.get<std::string>();
                    const auto pos = s.rfind("/@");
                    if(pos != std::string::npos) s = s.substr(0, pos);
                    out.push_back(std::move(s));
                }
                return out;
            };
            for(const char* field :
                { "end_map", "end_visual", "leader", "formation", "barracks", "can_save", "ending", "dialogues",
                  "battles", "keyframes" }) {
                const Json actualVal =
                    std::string(field) == "dialogues" ? normDialogues(res.trace.at(field)) : res.trace.at(field);
                const Json expectedVal =
                    std::string(field) == "dialogues" ? normDialogues(expected.at(field)) : expected.at(field);
                if(actualVal != expectedVal) {
                    std::cerr << "[DIFF] " << spec.eventKey << " field=" << field << "\n";
                    if(std::string(field) == "keyframes") {
                        const size_t n = std::min(expectedVal.size(), actualVal.size());
                        size_t firstDiff = n;
                        for(size_t i = 0; i < n; ++i) {
                            if(expectedVal[i] != actualVal[i]) {
                                firstDiff = i;
                                break;
                            }
                        }
                        std::cerr << "  len expected=" << expectedVal.size() << " actual=" << actualVal.size()
                                  << " firstDiff=" << firstDiff << "\n";
                        if(firstDiff < expectedVal.size())
                            std::cerr << "  expected[" << firstDiff << "]: " << expectedVal[firstDiff].dump() << "\n";
                        if(firstDiff < actualVal.size())
                            std::cerr << "  actual[" << firstDiff << "]:   " << actualVal[firstDiff].dump() << "\n";
                    } else {
                        std::cerr << "  expected: " << expectedVal.dump().substr(0, 300) << "\n"
                                  << "  actual:   " << actualVal.dump().substr(0, 300) << "\n";
                    }
                    match = false;
                    break;
                }
            }
            if(!match) {
                ++failed;
                goto next_event;
            }
        }
        ++passed;
    next_event:;
    }

    std::cout << "Summary: passed=" << passed << ", failed=" << failed << ", skipped=" << skipped << "\n";
    return failed == 0 ? 0 : 1;
} catch(const std::exception& ex) {
    std::cerr << "Fatal error: " << ex.what() << "\n";
    return 1;
}
