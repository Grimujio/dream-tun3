#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include <fstream>
#include <iostream>
#include <utility>

namespace {
void check(bool value, const char* message) {
    if(!value) throw std::runtime_error(message);
}
template <class Operation> void invalidSave(Operation operation, const tt::fs::path& file) {
    try {
        operation();
    } catch(const tt::SaveError& error) {
        check(error.reason() == tt::SaveFailure::InvalidData, "Save rejection used the wrong failure reason");
        check(std::string(error.what()).find(file.filename().u8string()) != std::string::npos,
              "Save rejection lost the slot filename");
        return;
    }
    throw std::runtime_error("Invalid save was accepted");
}
template <class Operation> void rejects(Operation operation, const char* message) {
    try {
        operation();
    } catch(const std::exception&) { return; }
    throw std::runtime_error(message);
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 3, "Expected compiled content and isolated output");
        const tt::Content content(tt::fs::u8path(argv[1]));
        const tt::WorldSaveSlots slots(content, tt::fs::u8path(argv[2]));
        tt::WorldSession world(content);
        world.newGame();
        for(unsigned frame = 0; frame < 8000 && !world.canSave(); ++frame)
            world.step(frame % 17 ? tt::InputActions{} : tt::InputAction::Confirm);
        check(world.canSave(), "Opening did not reach a save point");
        const auto checkpoint = world.checkpoint();
        check(checkpoint.at("playthrough") == 1, "New game did not start in playthrough 1");
        check(world.observe().at("playthrough") == 1, "World observation omitted playthrough");

        auto input = checkpoint;
        input["content"]["bundle"] = "other-resource-bundle";
        input["party"]["content"]["bundle"] = "other-resource-bundle";
        tt::writeCheckedJson(slots.path(0), tt::worldSaveEnvelope, "other-resource-bundle", input);
        check(slots.previews()[0].valid, "Different resource identity hid the slot preview");
        const auto restored = slots.load(0);
        check(restored->checkpoint() == checkpoint, "Resource identity was treated as a save compatibility gate");
        check(restored->render().size() == 320 * 224, "Loaded session did not render");
        slots.save(1, *restored);
        check(slots.load(1)->checkpoint() == checkpoint, "Current save did not round-trip");
        const auto envelope = tt::readJson(slots.path(1));
        check(envelope.at("version") == 2 && envelope.at("build").at("revision").is_string(),
              "Current save lost the v2 build metadata");
        check(envelope.at("saved_at").is_number_unsigned(), "Current save lost the save timestamp");
        check(slots.previews()[0].playthrough == 1, "Playthrough 1 slot preview was not read");

        for(const unsigned playthrough : { 1u, 3u, 5u }) {
            auto cycle = checkpoint;
            cycle["playthrough"] = playthrough;
            const auto restoredCycle = tt::WorldSession::fromCheckpoint(content, cycle);
            check(restoredCycle->playthrough() == playthrough &&
                      restoredCycle->checkpoint().at("playthrough") == playthrough,
                  "Playthrough did not round-trip");
            check(restoredCycle->observe().at("playthrough") == playthrough,
                  "Observation lost the restored playthrough");
        }
        auto noPlaythrough = checkpoint;
        noPlaythrough.erase("playthrough");
        const auto defaultedPlaythrough = tt::WorldSession::fromCheckpoint(content, noPlaythrough);
        check(defaultedPlaythrough->playthrough() == 1 && defaultedPlaythrough->checkpoint() == checkpoint,
              "Missing playthrough did not default to 1");
        for(const unsigned playthrough : { 0u, 6u }) {
            auto invalidCycle = checkpoint;
            invalidCycle["playthrough"] = playthrough;
            rejects([&] { tt::WorldSession::fromCheckpoint(content, invalidCycle); },
                    "Out-of-range playthrough was accepted");
        }

        auto cycleThree = checkpoint;
        cycleThree["playthrough"] = 3;
        tt::writeCheckedJson(slots.path(1), tt::worldSaveEnvelope, "test-bundle", cycleThree);
        check(slots.previews()[1].playthrough == 3, "Slot preview lost playthrough 3");
        check(slots.load(1)->playthrough() == 3, "Slot load lost playthrough 3");
        auto cycleFive = checkpoint;
        cycleFive["playthrough"] = 5;
        const auto five = tt::WorldSession::fromCheckpoint(content, cycleFive);
        slots.save(2, *five);
        check(slots.previews()[2].playthrough == 5, "Slot preview lost playthrough 5");
        check(slots.load(2)->checkpoint() == cycleFive, "Slot load lost playthrough 5");
        for(const unsigned invalid : { 3u, UINT32_MAX }) {
            rejects([&] { slots.path(invalid); }, "An invalid slot number was mapped to a path");
            rejects([&] { slots.save(invalid, *five); }, "An invalid slot number accepted a save");
            rejects([&] { slots.load(invalid, true); }, "An invalid slot number started or loaded a game");
        }
        const auto previews = slots.previews();
        check(previews[0].valid && previews[1].valid && previews[2].valid && previews[0].playthrough == 1 &&
                  previews[1].playthrough == 3 && previews[2].playthrough == 5,
              "Writing a later slot changed another slot's preview");
        check(slots.load(0)->checkpoint() == checkpoint && slots.load(1)->checkpoint() == cycleThree &&
                  slots.load(2)->checkpoint() == cycleFive,
              "The three save slots did not preserve independent records");

        auto legacy = envelope;
        legacy["version"] = 1;
        legacy.erase("saved_at");
        legacy.erase("build");
        {
            std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
            output << legacy.dump(2);
        }
        invalidSave([&] { slots.load(2); }, slots.path(2));
        check(!slots.previews()[2].valid, "Version 1 save was previewed as current");

        input["version"] = 7;
        tt::writeCheckedJson(slots.path(2), "tunshi-world-v7", "older-format", input);
        invalidSave([&] { slots.load(2); }, slots.path(2));
        check(!slots.previews()[2].valid, "Older save format was previewed as current");

        auto future = envelope;
        future["version"] = 3;
        {
            std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
            output << future.dump(2);
        }
        invalidSave([&] { slots.load(2); }, slots.path(2));

        auto broken = envelope;
        broken["build"]["revision"] = "";
        {
            std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
            output << broken.dump(2);
        }
        invalidSave([&] { slots.load(2); }, slots.path(2));

        broken = envelope;
        broken["saved_at"] = -1;
        {
            std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
            output << broken.dump(2);
        }
        invalidSave([&] { slots.load(2); }, slots.path(2));

        input = checkpoint;
        input["field"]["gold"] = -1;
        tt::writeCheckedJson(slots.path(2), tt::worldSaveEnvelope, "current-format", input);
        invalidSave([&] { slots.load(2); }, slots.path(2));
        check(world.checkpoint() == checkpoint, "Rejected save changed the existing session");

        // The payload is additive: unknown keys are ignored and optional progress defaults.
        auto tolerant = checkpoint;
        tolerant["future_top"] = true;
        tolerant["field"]["future_field"] = 1;
        tolerant["party"]["future_party"] = true;
        tolerant["scene"]["future_scene"] = true;
        tolerant["inventory"]["future_inventory"] = true;
        tolerant["loot"]["future_loot"] = true;
        tolerant["campaign"]["future_campaign"] = true;
        if(!tolerant["party"]["records"].empty()) tolerant["party"]["records"][0]["future_record"] = true;
        if(!tolerant["scene"]["actors"].empty()) tolerant["scene"]["actors"][0]["future_actor"] = true;
        check(tt::WorldSession::fromCheckpoint(content, tolerant)->checkpoint() == checkpoint,
              "Unknown save keys changed restored progress");

        auto expected = checkpoint;
        expected["field"]["frame"] = 0;
        expected["field"]["gold"] = 0;
        expected["field"]["visible_scene_objects"] = tt::Json::array();
        expected["field"]["remembered_formation"] = tt::Json::array({ 0, 0, 0, 0, 0, 0, 0, 0, 0 });
        auto minimal = expected;
        for(const auto* key : { "frame", "gold", "visible_scene_objects", "remembered_formation" })
            minimal["field"].erase(key);
        check(tt::WorldSession::fromCheckpoint(content, minimal)->checkpoint() == expected,
              "Missing optional progress did not use defaults");

        // Old saves carrying legacy role_visibility / presented_party_roles decode cleanly and drop them on re-save.
        auto legacyPresentation = checkpoint;
        legacyPresentation["field"]["role_visibility"] = tt::Json::object({ { u8"领队", "visible" } });
        legacyPresentation["field"]["presented_party_roles"] = tt::Json::array({ u8"领队" });
        check(tt::WorldSession::fromCheckpoint(content, legacyPresentation)->checkpoint() == checkpoint,
              "Legacy presentation save fields did not decode cleanly");

        for(const auto* key : { "party", "scene", "inventory", "field", "campaign", "loot" }) {
            auto broken = checkpoint;
            broken.erase(key);
            rejects([&] { tt::WorldSession::fromCheckpoint(content, broken); }, "Missing required root was accepted");
        }
        auto noMap = checkpoint;
        noMap["field"].erase("map");
        rejects([&] { tt::WorldSession::fromCheckpoint(content, noMap); }, "Missing map identity was accepted");
        const std::pair<const char*, const char*> requiredSubdocuments[]{ { "party", "formation" },
                                                                          { "scene", "actors" },
                                                                          { "inventory", "bag" } };
        for(const auto& [parent, key] : requiredSubdocuments) {
            auto broken = checkpoint;
            broken[parent].erase(key);
            rejects([&] { tt::WorldSession::fromCheckpoint(content, broken); },
                    "Missing required sub-document field was accepted");
        }

        auto missingVariable = checkpoint;
        auto& variables = missingVariable["campaign"]["state"];
        check(!variables.empty(), "Campaign fixture has no variables");
        variables.erase(variables.begin());
        check(tt::WorldSession::fromCheckpoint(content, missingVariable)->checkpoint() == checkpoint,
              "Missing campaign variable did not use its definition default");
        auto unknownVariable = checkpoint;
        unknownVariable["campaign"]["state"]["__unknown__"] = 1;
        rejects([&] { tt::WorldSession::fromCheckpoint(content, unknownVariable); },
                "Unknown campaign variable was accepted");
        auto missingConsumed = checkpoint;
        missingConsumed["campaign"].erase("consumed");
        check(tt::WorldSession::fromCheckpoint(content, missingConsumed)->checkpoint() == checkpoint,
              "Missing consumed trigger list changed progress");
        auto unknownConsumed = checkpoint;
        unknownConsumed["campaign"]["consumed"].push_back("__unknown__");
        rejects([&] { tt::WorldSession::fromCheckpoint(content, unknownConsumed); },
                "Unknown consumed trigger was accepted");
        auto noWorld = checkpoint;
        for(const auto* key : { "progress_flags", "conversation_stages", "npc_visibility" })
            noWorld["field"].erase(key);
        auto expectedWorld = checkpoint;
        expectedWorld["field"]["progress_flags"] = tt::Json::array();
        expectedWorld["field"]["conversation_stages"] = tt::Json::object();
        expectedWorld["field"]["npc_visibility"] = tt::Json::object();
        check(tt::WorldSession::fromCheckpoint(content, noWorld)->checkpoint() == expectedWorld,
              "Missing world progress did not default to empty");
        auto unknownFlag = checkpoint;
        unknownFlag["field"]["progress_flags"] = tt::Json::array({ "__unknown__" });
        rejects([&] { tt::WorldSession::fromCheckpoint(content, unknownFlag); },
                "Unknown world progress flag was accepted");

        auto unversioned = checkpoint;
        unversioned.erase("version");
        tt::writeCheckedJson(slots.path(0), tt::worldSaveEnvelope, "test-bundle", unversioned);
        check(!slots.previews()[0].valid, "Unversioned save slot was previewed");
        rejects([&] { slots.load(0); }, "Unversioned save slot was loaded");
        auto older = checkpoint;
        older["version"] = tt::worldSaveVersion - 1;
        tt::writeCheckedJson(slots.path(1), tt::worldSaveEnvelope, "test-bundle", older);
        auto newer = checkpoint;
        newer["version"] = tt::worldSaveVersion + 1;
        tt::writeCheckedJson(slots.path(2), tt::worldSaveEnvelope, "test-bundle", newer);
        const auto boundedPreviews = slots.previews();
        check(!boundedPreviews[1].valid && !boundedPreviews[2].valid, "Out-of-window slot was previewed as current");
        rejects([&] { slots.load(1); }, "Save older than the supported window was loaded");
        rejects([&] { slots.load(2); }, "Future save was loaded");
        std::cout << "PASS save metadata, current schema, resource identity and obsolete version rejection\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
