#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include "story_checkpoint_fixture.hpp"
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
using namespace tt;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Operation>
void rejects(Operation operation,const char* message){
    try{operation();}
    catch(const std::exception&){return;}
    throw std::runtime_error(message);
}
}

int main(int argc,char** argv){try{
        check(argc == 3, "Expected compiled resource directory and isolated output");
        const tt::Content content(tt::fs::u8path(argv[1]));
        const auto output = tt::fs::absolute(tt::fs::u8path(argv[2]));
        tt::fs::create_directories(output);
        auto world = test::stableNewGameSession(content);
        const auto baseline = world->checkpoint();
        check(WorldSession::fromCheckpoint(content, baseline)->checkpoint() == baseline,
              "Current checkpoint did not round trip");

        // Unknown keys at every payload level are ignored.
        auto future = baseline;
        future["future_top"] = true;
        future["field"]["future_field"] = 1;
        check(WorldSession::fromCheckpoint(content, future)->checkpoint() == baseline,
              "Unknown keys changed restored progress");

        // Unknown keys inside every sub-document are ignored.
        auto futureSub = baseline;
        futureSub["party"]["future_party"] = true;
        futureSub["scene"]["future_scene"] = true;
        futureSub["inventory"]["future_inventory"] = true;
        futureSub["loot"]["future_loot"] = true;
        futureSub["campaign"]["future_campaign"] = true;
        if(!futureSub["party"]["records"].empty()) futureSub["party"]["records"][0]["future_record"] = true;
        if(!futureSub["scene"]["actors"].empty()) futureSub["scene"]["actors"][0]["future_actor"] = true;
        check(WorldSession::fromCheckpoint(content, futureSub)->checkpoint() == baseline,
              "Unknown sub-document keys changed restored progress");

        // Campaign variables default from the definition when absent; unknown names remain content errors.
        auto missingVariable = baseline;
        auto& variables = missingVariable["campaign"]["state"];
        check(!variables.empty(), "Campaign fixture has no variables");
        variables.erase(variables.begin());
        check(WorldSession::fromCheckpoint(content, missingVariable)->checkpoint() == baseline,
              "Missing campaign variable did not use its definition default");
        auto unknownVariable = baseline;
        unknownVariable["campaign"]["state"]["__unknown__"] = 1;
        rejects([&] { WorldSession::fromCheckpoint(content, unknownVariable); },
                "Unknown campaign variable was accepted");
        auto missingConsumed = baseline;
        missingConsumed["campaign"].erase("consumed");
        check(WorldSession::fromCheckpoint(content, missingConsumed)->checkpoint() == baseline,
              "Missing consumed trigger list changed progress");
        auto unknownConsumed = baseline;
        unknownConsumed["campaign"]["consumed"].push_back("__unknown__");
        rejects([&] { WorldSession::fromCheckpoint(content, unknownConsumed); },
                "Unknown consumed trigger was accepted");

        // World progress keys default to empty; unknown content references stay rejected.
        auto noWorld = baseline;
        for(const auto* key : { "progress_flags", "conversation_stages", "npc_visibility" })
            noWorld["field"].erase(key);
        auto expectedWorld = baseline;
        expectedWorld["field"]["progress_flags"] = Json::array();
        expectedWorld["field"]["conversation_stages"] = Json::object();
        expectedWorld["field"]["npc_visibility"] = Json::object();
        check(WorldSession::fromCheckpoint(content, noWorld)->checkpoint() == expectedWorld,
              "Missing world progress did not default to empty");
        auto unknownFlag = baseline;
        unknownFlag["field"]["progress_flags"] = Json::array({ "__unknown__" });
        rejects([&] { WorldSession::fromCheckpoint(content, unknownFlag); },
                "Unknown world progress flag was accepted");

        // Required sub-document fields are still required.
        const std::pair<const char*, const char*> requiredSubdocuments[]{ { "party", "formation" },
                                                                          { "scene", "actors" },
                                                                          { "inventory", "bag" } };
        for(const auto& [parent, key] : requiredSubdocuments) {
            auto broken = baseline;
            broken[parent].erase(key);
            rejects([&] { WorldSession::fromCheckpoint(content, broken); },
                    "Missing required sub-document field was accepted");
        }

    // Missing optional progress falls back to the documented defaults.
    auto expected=baseline;
    expected["field"]["frame"]=0;
    expected["field"]["gold"]=0;
    expected["field"]["role_visibility"]=Json::object();
    expected["field"]["visible_scene_objects"]=Json::array();
    expected["field"]["remembered_formation"]=Json::array({0,0,0,0,0,0,0,0});
    auto minimal=expected;
    for(const auto* key:{"frame","gold","role_visibility","visible_scene_objects","remembered_formation","presented_party_roles"})
        minimal["field"].erase(key);
    check(WorldSession::fromCheckpoint(content,minimal)->checkpoint()==expected,"Missing optional progress did not use defaults");

    // Missing required roots and map identity are rejected.
    for(const auto* key:{"party","scene","inventory","field","campaign","loot"}){
        auto broken=baseline;broken.erase(key);
        rejects([&]{WorldSession::fromCheckpoint(content,broken);},"Missing required root was accepted");
    }
    auto noMap=baseline;noMap["field"].erase("map");
    rejects([&]{WorldSession::fromCheckpoint(content,noMap);},"Missing map identity was accepted");

    // The v10 field shape carries presentation keys; they are ignored, progress is not.
    auto v10=baseline;
    v10["version"]=oldestWorldSaveVersion;
    auto& field=v10["field"];
    field["node"]="";field["commands"]=0;field["transitions"]=0;field["last_operation"]="";field["last_event"]=0;field["last_message"]="";
    field["current_music"]=nullptr;field["camera"]=Json::object();field["walk_speed"]=2;field["freeze_walk_animation"]=false;
    field["disabled_animation_roles"]=Json::array();field["fade_parameters"]=Json::array({15,1});field["fade_step"]=0;
    field["flash"]=Json::object();field["text_ink"]=15;field["selector"]=0;field["battle_display"]=0;
    field["palette"]=Json::array();field["target_palette"]=Json::array();field["character_palette_shift"]=0;field["screen_overlay"]=false;
    field["field_state"]=Json::object();field["field_wave"]=Json::object();field["palette_pulse"]=Json::object();
    field["falling_effect"]=Json::object();field["scene_sequence"]=Json::object();field["reaction"]=Json::object();
    field["overlay"]=nullptr;field["pending_event"]=nullptr;field["delay"]=0;field["event_ready"]=true;field["interaction_cell"]=0;
    check(WorldSession::fromCheckpoint(content,v10)->checkpoint()==baseline,"v10 presentation keys changed restored progress");

    // The same v10 payload goes through the slot preview and load path without migration.
    tt::WorldSaveSlots slots(content, output);
    tt::writeCheckedJson(slots.path(0), tt::worldSaveEnvelope, "test-bundle", v10);
    const auto previews = slots.previews();
    check(previews[0].valid && previews[0].frames == baseline.at("field").at("frame").get<unsigned>(),
          "v10 slot preview was rejected");
    check(slots.load(0)->checkpoint() == baseline, "v10 slot load did not preserve progress");

    // The supported version window is bounded; a missing version means the oldest supported save.
    auto older=baseline;older["version"]=oldestWorldSaveVersion-1;
    rejects([&]{WorldSession::fromCheckpoint(content,older);},"Save older than the supported window was accepted");
    auto newer=baseline;newer["version"]=worldSaveVersion+1;
    rejects([&]{WorldSession::fromCheckpoint(content,newer);},"Future save version was accepted");
    auto noVersion=baseline;noVersion.erase("version");
    check(WorldSession::fromCheckpoint(content,noVersion)->checkpoint()==baseline,"Missing version was not treated as the oldest supported save");

    auto olderSlot = baseline;
    olderSlot["version"] = oldestWorldSaveVersion - 1;
    tt::writeCheckedJson(slots.path(1), tt::worldSaveEnvelope, "test-bundle", olderSlot);
    auto newerSlot = baseline;
    newerSlot["version"] = worldSaveVersion + 1;
    tt::writeCheckedJson(slots.path(2), tt::worldSaveEnvelope, "test-bundle", newerSlot);
    const auto boundedPreviews = slots.previews();
    check(!boundedPreviews[1].valid && !boundedPreviews[2].valid, "Out-of-window slot was previewed as current");
    rejects([&] { slots.load(1); }, "Save older than the supported window was loaded");
    rejects([&] { slots.load(2); }, "Future save was loaded");

    std::cout<<"PASS tolerant save schema: unknown keys, optional defaults, v10 shape, version window\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
