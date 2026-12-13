#include "tt/content/building_catalog.hpp"
#include "tt/core/content.hpp"
#include "tt/audio/requests.hpp"
#include "tt/world/building_system.hpp"
#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition, const std::string& message) {
    if(!condition) {
        std::cerr << "building_system_tests: " << message << '\n';
        throw std::runtime_error("building_system_tests: " + message);
    }
}

template <class Fn> void expectThrows(Fn&& fn, const std::string& message) {
    bool threw = false;
    try {
        fn();
    } catch(const std::exception&) { threw = true; }
    check(threw, message);
}
} // namespace

int main(int argc, char** argv) {
    if(argc < 2) {
        std::cerr << "Usage: building_system_tests <resources_dir>\n";
        return 2;
    }
    const tt::Content content(argv[1]);
    const auto catalog = content.buildingCatalog();
    check(!catalog->empty(), "BuildingCatalog should load compiled buildings.json");
    check(catalog->replacesSceneObject("map-5633-object-384-288-frame-71"),
          "presentation scenery must claim its replaced scene object");
    check(!catalog->replacesSceneObject("map-1797-object-152-160-frame-58"),
          "unmigrated decoration must stay outside building ownership");

    {
        // The inner-mansion spike overlay is the retracted frame (71), drawn
        // only while the cell is open. Closed cells hide it and reveal the
        // protruding spikes baked into the scene tilemap.
        tt::BuildingSystem spikes(catalog);
        const auto visible = [&](const std::string& id) {
            const auto* instance = catalog->instance(id);
            const auto* part = catalog->part(id, "object_71");
            check(instance && part && !instance->visuals.empty() && part->frame == 71 &&
                      part->visibleWhen == tt::BuildingPartState::Open,
                  "spike overlay must be configured to render only while open: " + id);
            const auto commands =
                spikes.sceneryCommands(instance->map, instance->visuals.front(), uint16_t(instance->originX * 32),
                                       uint16_t(instance->originY * 32));
            return std::any_of(commands.begin(), commands.end(),
                               [](const auto& row) { return row[0] == 0 && row[1] == 0 && row[2] == 71; });
        };
        const std::string first = "表现物件·左慈洞府-内府·12_9", second = "表现物件·左慈洞府-内府·15_12",
                          third = "表现物件·左慈洞府-内府·24_9", fourth = "表现物件·左慈洞府-内府·27_12";
        check(visible(first) && !visible(second) && visible(third) && !visible(fourth),
              "initial spike visibility must follow the open/closed passage state");
        for(const auto& id : { first, second, third, fourth })
            spikes.applyCommand({ id, "object_71", tt::BuildingAction::Toggle });
        check(!visible(first) && visible(second) && !visible(third) && visible(fourth),
              "toggled spike visibility must invert with the passage state");
    }

    // 1. Catalog lookup: instances, numeric IDs, anchors, overlays.
    const auto* hulao = catalog->instance("gate.hulao");
    check(hulao != nullptr, "gate.hulao must exist");
    check(hulao->numericId > 0 && hulao->map == 28681, "gate.hulao numericId and map mismatch");
    const auto* gateUnder = catalog->anchor("gate.hulao", "gate_under");
    check(gateUnder != nullptr && gateUnder->x == 160 && gateUnder->y == 192, "gate.hulao gate_under anchor mismatch");
    const auto* gateInside = catalog->anchor("gate.hulao", "gate_inside");
    check(gateInside != nullptr && gateInside->x == 160 && gateInside->y == 160,
          "gate.hulao gate_inside anchor mismatch");

    // 2. State machine, transition consistency, atomic rollback on invalid commands.
    tt::BuildingSystem system(catalog);
    check(system.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Closed, "gate.hulao starts closed");
    check(!system.inTransition(), "initial state must not be transitioning");

    // Closed state derives conditional passage, no pass-through trigger, and closed gate leaf frame 58.
    std::vector<tt::Passage> passage(11 * 10, tt::Passage::Open);
    tt::MapTriggers triggers;
    system.applyTerrain(28681, 1792, 11, 10, passage, triggers);
    check(passage[5 * 11 + 5] == tt::Passage::Conditional, "closed gate cell (5,5) must be conditional");
    check(triggers.count(5 * 11 + 5) == 0, "closed gate cell (5,5) must not have pass-through trigger");
    check(triggers.count(9 * 11 + 5) == 1, "gate exit cell (5,9) must have exit trigger");
    auto closedScenery = system.sceneryCommands(28681, 1792, 32, 96);
    check(closedScenery.size() == 1 && closedScenery[0][2] == 58, "closed gate must render frame 58 leaf");

    // Failed command leaves state untouched.
    expectThrows([&] { system.applyCommand({ "gate.unknown", "main_gate", tt::BuildingAction::Open }); },
                 "unknown building command must throw");
    check(!system.inTransition() && system.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Closed,
          "failed command must not mutate building state");

    // Open command enters 12-tick transition, emits sound, keeps collision closed until finished.
    const auto openEvents = system.applyCommand({ "gate.hulao", "main_gate", tt::BuildingAction::Open });
    check(system.inTransition(), "open command must start transition");
    bool sawSound = false;
    for(const auto& ev : openEvents) {
        if(ev.kind == tt::BuildingEventKind::PlaySound && ev.soundId == unsigned(tt::SoundSignal::Progress))
            sawSound = true;
    }
    check(sawSound, "opening gate must emit its declared progress sound");

    // Reject duplicate command during active transition without mutating remaining ticks.
    expectThrows([&] { system.applyCommand({ "gate.hulao", "main_gate", tt::BuildingAction::Close }); },
                 "command during active transition must throw");
    check(system.partRuntime("gate.hulao", "main_gate").remainingTicks == 12,
          "rejected command during transition must not change timer");

    // During transition, collision stays blocked and trigger stays inactive.
    passage.assign(11 * 10, tt::Passage::Open);
    triggers.clear();
    system.applyTerrain(28681, 1792, 11, 10, passage, triggers);
    check(passage[5 * 11 + 5] == tt::Passage::Conditional, "transitioning gate must keep cell (5,5) conditional");
    check(triggers.count(5 * 11 + 5) == 0, "transitioning gate must suppress open-only trigger");

    // Advance 12 ticks to complete transition.
    bool sawFinished = false;
    for(int i = 0; i < 12; ++i) {
        for(const auto& ev : system.step()) {
            if(ev.kind == tt::BuildingEventKind::TransitionFinished) sawFinished = true;
        }
    }
    check(sawFinished && !system.inTransition(), "transition must finish after 12 ticks");
    check(system.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Open, "gate.hulao must become open");

    passage.assign(11 * 10, tt::Passage::Open);
    triggers.clear();
    system.applyTerrain(28681, 1792, 11, 10, passage, triggers);
    check(passage[5 * 11 + 5] == tt::Passage::Open, "open gate cell (5,5) must be walkable");
    check(triggers.count(5 * 11 + 5) == 1 && triggers.at(5 * 11 + 5).on == tt::MapTriggerKind::Step,
          "open gate cell (5,5) must activate step trigger");
    check(triggers.at(5 * 11 + 5).source == tt::MapTriggerSource::Building,
          "gate trigger must retain its building source");
    auto openScenery = system.sceneryCommands(28681, 1792, 32, 96);
    check(openScenery.empty(), "open gate must hide frame 58 leaf");

    // Toggle flips the stable state through the same transition path.
    system.applyCommand({ "gate.hulao", "main_gate", tt::BuildingAction::Toggle });
    check(system.inTransition(), "toggle from open must start closing transition");
    for(int i = 0; i < 12; ++i) system.step();
    check(system.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Closed,
          "toggle from open must finish closed");
    system.applyCommand({ "gate.hulao", "main_gate", tt::BuildingAction::Toggle });
    check(system.inTransition(), "toggle from closed must start opening transition");
    for(int i = 0; i < 12; ++i) system.step();
    check(system.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Open,
          "toggle from closed must finish open");

    // 3. Overlay presentation: city building entry uses door overlay; city exit, indoor exits and Meiwu exit have none.
    const auto innOverlay = system.overlayForTrigger(28672, 0x0300, 3, 8);
    check(innOverlay.has_value() && *innOverlay == tt::OverlayKind::Door, "Beiping inn door must derive door overlay");
    check(!system.overlayForTrigger(28672, 0x0300, 7, 24).has_value(), "Beiping city exit must have no overlay");
    check(!system.overlayForTrigger(28674, 0x030C, 4, 9).has_value(), "Inn indoor exit must have no overlay");
    check(!system.overlayForTrigger(28682, 1792, 5, 9).has_value(), "Meiwu exit must have no overlay");

    // 4. Save/restore: only stable non-default states serialize; missing field restores defaults.
    const auto saved = system.encode();
    check(saved.contains("gate.hulao") && saved.at("gate.hulao").at("main_gate") == "open",
          "encode must serialize non-default stable state");
    check(!saved.contains("gate.sishui"), "default closed gate must not bloat save");

    tt::BuildingSystem restored(catalog);
    restored.restore(saved);
    check(restored.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Open,
          "restore must recover open gate state");
    restored.restore(tt::Json::object());
    check(restored.partState("gate.hulao", "main_gate") == tt::BuildingPartState::Closed,
          "empty save must restore default closed state");
    expectThrows([&] { restored.restore(tt::Json{ { "gate.missing", { { "main_gate", "open" } } } }); },
                 "unknown building in save must throw");

    // 5. WorldSession integration: transitioning building blocks saving; stable building command persists across
    // save/load.
    tt::WorldSession world(content);
    world.newGame();
    const auto initialObserved = world.observe();
    for(const auto& name : initialObserved.at("visible_scene_objects"))
        check(!catalog->replacesSceneObject(name.get<std::string>()),
              "new game must not expose building-managed scene objects as decorations");
    expectThrows(
        [&] {
            std::string next;
            world.executeEventAction(tt::test::event(tt::Json{ { "op", "scene_object" },
                                                               { "object", "map-5633-object-384-288-frame-71" },
                                                               { "visible", true } }),
                                     next);
        },
        "scene_object must reject a building-managed decoration");
    // Advance until opening fade finishes or test executeSceneAction directly on stable state.
    for(int i = 0; i < 60 && !world.freeToMove(); ++i) {
        world.step(tt::InputAction::Confirm);
        world.step();
    }
    bool immediate = false;
    world.executeSceneAction(tt::test::scene(tt::Json{ { "op", "building_command" },
                                                       { "building", "gate.hulao" },
                                                       { "part", "main_gate" },
                                                       { "action", "open" },
                                                       { "await", false } }),
                             immediate);
    check(world.buildingSystem().inTransition(), "WorldSession building_command must start transition");
    check(!world.canSave(), "WorldSession must reject saving during building transition");
    for(int i = 0; i < 12; ++i) world.step();
    check(!world.buildingSystem().inTransition(), "WorldSession step must finish building transition");
    check(world.buildingSystem().partState("gate.hulao", "main_gate") == tt::BuildingPartState::Open,
          "WorldSession gate.hulao must be open after transition");
    if(world.canSave()) {
        auto cp = world.checkpoint();
        check(cp.at("field").at("buildings").at("gate.hulao").at("main_gate") == "open",
              "WorldSession checkpoint must contain stable building state");
        cp["field"]["visible_scene_objects"].push_back("map-5633-object-384-288-frame-71");
        auto reloaded = tt::WorldSession::fromCheckpoint(content, cp);
        check(reloaded->buildingSystem().partState("gate.hulao", "main_gate") == tt::BuildingPartState::Open,
              "WorldSession::fromCheckpoint must restore building state");
        const auto reloadedObserved = reloaded->observe();
        for(const auto& name : reloadedObserved.at("visible_scene_objects"))
            check(name != "map-5633-object-384-288-frame-71",
                  "checkpoint restore must drop building-managed scene objects");
    }

    return 0;
}
