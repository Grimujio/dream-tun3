#pragma once

#include "story_checkpoint_fixture.hpp"
#include "story_test_fixture.hpp"
#include "tt/render/world_view.hpp"
#include <algorithm>
#include <stdexcept>
#include <type_traits>

namespace render_capture {
template <class Emit> void world(const tt::Content& content, Emit& emit) {
    auto session = tt::test::stableNewGameSession(content);
    const auto action = [&](const tt::Json& input) {
        bool handled = false, immediate = false;
        std::string next;
        const auto instruction = tt::test::instruction(input);
        std::visit(
            [&](const auto& operation) {
                using Type = std::decay_t<decltype(operation)>;
                if constexpr(std::is_same_v<Type, tt::EventInstruction>)
                    handled = session->executeEventAction(operation, next);
                else if constexpr(std::is_same_v<Type, tt::SceneInstruction>)
                    handled = session->executeSceneAction(operation, immediate);
            },
            instruction);
        if(!handled) throw std::runtime_error("Unsupported world capture action: " + input.dump());
    };
    const auto enter = [&](unsigned map, unsigned visual) {
        action({ { "op", "prepare_scene" }, { "map", map }, { "visual", visual } });
        action({ { "op", "commit_scene" } });
    };
    const auto capture = [&](const char* name, const char* command) {
        const auto state = session->observe();
        tt::Json observed = { { "input", command } };
        for(const char* field : { "map", "visual", "frame", "camera", "actors", "motion", "event", "reaction", "fade",
                                  "live_palette", "flash", "wave", "passage_crc32" })
            observed[field] = state.at(field);
        emit(name, session->render(), observed.dump());
    };

    capture("world-opening-field", "opening stabilized");
    enter(0x0106, 0x010c);
    capture("world-interior-entrances", "enter 0106/010c");
    enter(0x0106, 0x010d);
    capture("world-interior-entrances", "enter 0106/010d");

    // The same town artwork has several entrances with independent camera and player positions.
    enter(0x7000, 0x0300);
    capture("world-town-entrances", "enter 7000/0300");
    enter(0x7000, 0x0301);
    capture("world-town-entrances", "enter 7000/0301");

    // Exercise the roof and door foreground at the exact positions verified by world_view_tests.
    const tt::ResourceBundle resources(content);
    tt::Scene town;
    town.load(resources, "assets/scenes/7000_0300");
    tt::WorldView view(content);
    tt::CombatRules rules(content.combatCatalog());
    tt::SceneActors actors(rules.characterCatalog());
    tt::WorldViewOptions options;
    options.cameraY = 288;
    options.palette = tt::WorldView::palette(town);
    for(int y : { 351, 470 }) {
        if(actors.contains("hero")) actors.erase("hero");
        actors.place({ "hero",
                       tt::SceneActorReference::character(1),
                       { 160, y, tt::ActorFacing::North, 0, false, std::nullopt, {} } });
        emit("world-town-foreground", view.render(town, actors, options),
             tt::Json{ { "map", "7000/0300" }, { "camera", { 0, 288 } }, { "actors", actors.encode() } }.dump());
    }
    actors.clear();
    for(const auto& [x, y] :
        { std::pair{ 0, 0 }, std::pair{ std::max(0, town.width * 32 - 320), std::max(0, town.height * 32 - 224) } }) {
        options.cameraX = x;
        options.cameraY = y;
        emit("world-town-camera-edges", view.render(town, actors, options),
             tt::Json{ { "map", "7000/0300" }, { "camera", { x, y } } }.dump());
    }

    enter(0x7000, 0x0300);
    const auto leader = session->sceneActors().actor("party/1").position;
    const int moveX = leader.x < session->map().width * 16 ? leader.x + 40 : leader.x - 40;
    action({ { "op", "move_actors" },
             { "space", "pixel" },
             { "speed", 2 },
             { "targets", tt::Json::array({ { { "actor", "party/1" }, { "position", { moveX, leader.y, 16 } } } }) } });
    for(unsigned frame = 0; frame <= 24; ++frame) {
        capture("world-walk-and-jump", frame == 0 ? "move leader by 40px and end in jump pose" : "step");
        if(frame < 24) session->step();
    }
    const auto& arrived = session->sceneActors().actor("party/1").position;
    if(arrived.x != moveX || !arrived.jump) throw std::runtime_error("World capture walk did not reach its jump pose");

    action({ { "op", "cast_actors" },
             { "operations", tt::Json::array({ { { "op", "place_actor" },
                                                 { "actor", "capture.drift" },
                                                 { "reference", { { "kind", "character" }, { "id", 2 } } },
                                                 { "position", { arrived.x, arrived.y, 0 } } } }) } });
    action({ { "op", "actor_reaction" },
             { "effect", "drift" },
             { "targets", tt::Json::array({ { { "actor", "capture.drift" } } }) } });
    for(unsigned frame = 0; frame <= 33; ++frame) {
        capture("world-drift", frame == 0 ? "drift reaction" : "step");
        if(frame < 33) session->step();
    }
    if(session->observe().at("reaction").at("kind") != "none")
        throw std::runtime_error("World capture drift did not finish");
    action({ { "op", "release_cast" } });

    for(const char* operation : { "fade_out", "fade_in", "fade_white", "fade_from_white" }) {
        action({ { "op", "fade_settings" }, { "mask", 15 }, { "rate", 1 } });
        action({ { "op", operation } });
        capture("world-fades", operation);
        unsigned steps = 0;
        do {
            session->step();
            capture("world-fades", "step");
            if(++steps == 40) throw std::runtime_error("World capture fade did not finish");
        } while(session->observe().at("fade").at(0) != 0);
    }

    action({ { "op", "flash" } });
    capture("world-flash", "queue flash");
    session->step();
    capture("world-flash", "display flash");
    session->step();
    capture("world-flash", "finish flash");

    for(const char* mode : { "grow", "shrink", "off" }) {
        action({ { "op", "field_wave" }, { "mode", mode } });
        capture("world-wave", mode);
        for(unsigned frame = 0; frame < 16; ++frame) {
            session->step();
            capture("world-wave", "step");
        }
    }
}
} // namespace render_capture
