#include "source_fixture_bundle.hpp"
#include "tt/audio/audio.hpp"
#include "tt/content/interface_assets.hpp"
#include "tt/content/world_map_catalog.hpp"
#include "tt/render/battle_view.hpp"
#include "tt/render/scene.hpp"
#include "tt/rules/combat.hpp"
#include "tt/story/campaign.hpp"
#include "tt/world/building_system.hpp"
#include "tt/world/map_progress.hpp"
#include "tt/world/session.hpp"
#include "tt/world/terrain.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace {
void check(bool value, const char* message) {
    if(!value) throw std::runtime_error(message);
}

struct InterfaceFixtureDirectory {
    tt::fs::path path;

    InterfaceFixtureDirectory() {
        const auto parent = tt::fs::current_path() / "test-output";
        tt::fs::create_directories(parent);
        for(unsigned suffix = 0;; ++suffix) {
            path = parent / ("content-runtime-interface-" + std::to_string(suffix));
            if(tt::fs::create_directory(path)) break;
        }
    }

    ~InterfaceFixtureDirectory() {
        std::error_code error;
        tt::fs::remove_all(path, error);
    }
};

void rejectInvalidInterfaceAssets(const tt::Content& content, const tt::ResourceBundle& resources) {
    const auto& original = resources.json("interface.json");
    const InterfaceFixtureDirectory fixture;
    const auto& root = fixture.path;
    auto manifest = tt::readJson(content.root / "build-manifest.json");
    const auto originalFiles = manifest.at("files");
    manifest["files"] = tt::Json::object();
    manifest["inputs"] = tt::Json::object();
    const auto& shop = original.at("shop");
    for(const auto& name :
        { std::string("font_glyphs.json"), std::string("character_packages.json"), std::string("items.json"),
          std::string("skills.json"), shop.at("ui_tiles").at("file").get<std::string>(),
          shop.at("back_tiles").at("file").get<std::string>() }) {
        tt::test::writeSourceFixtureFile(root / tt::fs::u8path(name), resources.bytes(name));
        manifest["files"][name] = originalFiles.at(name);
    }

    const auto publish = [&](const tt::Json& document) {
        tt::test::installSourceFixtureResources(
            root, manifest, { { "schema", 2 }, { "resources", { { "interface.json", document } } } });
    };
    publish(original);
    const tt::InterfaceAssets valid{ tt::Content(root) };
    const auto reject = [&](const char* path, const tt::Json& value, const char* expected) {
        auto modified = original;
        modified.at(tt::Json::json_pointer(path)) = value;
        publish(modified);
        try {
            const tt::InterfaceAssets invalid{ tt::Content(root) };
        } catch(const std::runtime_error& error) {
            if(std::string(error.what()).find(expected) != std::string::npos) return;
            throw std::runtime_error(std::string("Wrong failure for interface field ") + path + ": " + error.what());
        }
        throw std::runtime_error(std::string("Invalid interface field accepted: ") + path);
    };
    reject("/menu/root_map/0/0", tt::interfaceTileCapacity, "menu root map");
    reject("/battle/party_tiles/0", tt::interfaceTileCapacity - 3, "battle party tiles");
    reject("/battle/command_fonts/1", tt::interfaceTileCapacity - 3, "battle command tiles");
    reject("/battle/number_tiles/0", tt::interfaceTileCapacity - 9, "battle number tiles");
    reject("/battle/meter_tiles/2", tt::interfaceTileCapacity - 7, "battle partial meter tiles");
    reject("/battle/number_offsets/0", -2, "battle number offset");
    reject("/battle/number_offsets/1", (81 - 2) * 2, "battle compact number offset");
    reject("/battle/level_offsets/0", 1, "battle level offset");
    reject("/battle/meter_offsets/0", (198 - 5) * 2, "battle meter offset");
    reject("/battle/list_digit_tile_base", tt::interfaceTileCapacity - 6 * 4 + 1, "battle list digit tile base");
    reject("/battle/list_digit_tile_base", original.at("battle").at("list_text_tile_base"), "battle list tile ranges");
    reject("/battle/list_digits", std::string(19 * tt::tilePixelCount * 2, '0'), "battle digit sheet");
    auto badPixels = original.at("battle").at("list_digits").get<std::string>();
    badPixels.replace(0, 2, "10");
    reject("/battle/list_digits", badPixels, "Invalid palette index in battle digit sheet");
}

void retryFailedCatalogLoads(const tt::Content& content, const tt::ResourceBundle& resources) {
    const InterfaceFixtureDirectory fixture;
    auto inventory = resources.json("inventory.json");
    auto interface = resources.json("interface.json");
    inventory["schema"] = 0;
    interface["schema"] = 0;
    const auto root = tt::test::sourceFixtureBundle(
        content.root, fixture.path,
        { { "schema", 2 },
          { "resources",
            { { "inventory.json", std::move(inventory) }, { "interface.json", std::move(interface) } } } });
    const tt::Content invalid(root);
    const auto failsTwice = [&](const auto& load, const char* message) {
        for(unsigned attempt = 0; attempt < 2; ++attempt) {
            bool rejected = false;
            try {
                load(invalid);
            } catch(const std::runtime_error& error) {
                check(std::string(error.what()).find(message) != std::string::npos,
                      "Catalog retry failed with the wrong diagnostic");
                rejected = true;
            }
            check(rejected, "Invalid catalog was published after failed initialization");
        }
    };
    failsTwice([](const auto& source) { source.inventoryCatalog(); }, "Invalid inventory resource schema");
    failsTwice([](const auto& source) { source.interfaceAssets(); }, "Unsupported interface schema");
    const auto loadedInventory = content.inventoryCatalog();
    const auto loadedInterface = content.interfaceAssets();
    check(loadedInventory && loadedInventory == content.inventoryCatalog() && loadedInterface &&
              loadedInterface == content.interfaceAssets(),
          "Successful catalog initialization did not share one immutable result");
}

tt::Scene loadScene(const tt::ResourceBundle& resources, const std::string& key) {
    tt::Scene scene;
    scene.load(resources, "assets/scenes/" + key);
    return scene;
}

bool walkable(const tt::Scene& scene, int x, int y) {
    tt::MapTerrain terrain(scene.width, scene.height, scene.passage);
    const auto* cell = terrain.at(x, y);
    return cell && cell->walkable(tt::TravelMode::Normal);
}

void walkSounds(const tt::Json& node, tt::AudioEngine& audio, unsigned& count) {
    if(node.is_object()) {
        for(const auto& item : node.items()) {
            if((item.key() == "sound" || item.key() == "impact_sound" || item.key() == "start_sound" ||
                item.key() == "attack_sound") &&
               item.value().is_number_integer()) {
                audio.play(tt::PsgCommand{ uint16_t(item.value().get<int>()) });
                ++count;
            } else {
                walkSounds(item.value(), audio, count);
            }
        }
    } else if(node.is_array()) {
        for(const auto& item : node) walkSounds(item, audio, count);
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        check(argc == 2, "Expected current compiled resources");
        tt::Content content(tt::fs::u8path(argv[1]));
        tt::ResourceBundle resources(content);
        rejectInvalidInterfaceAssets(content, resources);
        retryFailedCatalogLoads(content, resources);
        const auto catalog = content.worldMapCatalog();
        tt::BuildingSystem buildings(content.buildingCatalog());
        tt::Campaign noFlags(*content.storyCatalog());
        tt::Campaign allFlags(*content.storyCatalog());
        for(const auto& flag : content.storyCatalog()->progressFlags()) allFlags.setMapFlag(flag, true);
        tt::WorldSession world(content);

        unsigned scenes = 0;
        unsigned sounds = 0;
        unsigned progressTriggers = 0;
        unsigned buildingTriggers = 0;
        std::set<unsigned> maps;
        for(const auto& entry : tt::fs::directory_iterator(content.root / "assets/scenes")) {
            if(!entry.is_directory()) continue;
            const std::string key = entry.path().filename().u8string();
            check(key.size() == 9 && key[4] == '_', "Invalid published scene directory");
            const unsigned map = unsigned(std::stoul(key.substr(0, 4), nullptr, 16));
            const unsigned visual = unsigned(std::stoul(key.substr(5, 4), nullptr, 16));
            auto scene = loadScene(resources, key);
            for(tt::Campaign* campaign : { &noFlags, &allFlags }) {
                auto passage = scene.passage;
                auto triggers = tt::sceneTriggers(*catalog, map, visual, passage.size());
                for(const auto& row : triggers)
                    check(row.second.source == tt::MapTriggerSource::Scene, "Scene trigger lost its declared source");
                tt::applyMapProgress(*catalog, uint16_t(map), *campaign, passage, triggers);
                buildings.applyTerrain(map, visual, unsigned(scene.width), unsigned(scene.height), passage, triggers);
                for(const auto& row : triggers) {
                    if(row.second.source == tt::MapTriggerSource::Progress) ++progressTriggers;
                    if(row.second.source == tt::MapTriggerSource::Building) ++buildingTriggers;
                }
            }
            if(maps.insert(map).second) {
                for(const auto& actor : content.storyCatalog()->npcActors(uint16_t(map))) {
                    check(actor.facing <= 3 && actor.frame <= 3, "Compiled NPC has an invalid facing or frame");
                    check(!actor.specialPose || actor.facing <= 3, "Compiled NPC has an invalid special pose");
                    if(actor.heading) check(*actor.heading <= 3, "Compiled NPC has an invalid heading");
                }
            }
            ++scenes;
        }
        check(scenes > 0, "No published scenes were traversed");
        check(progressTriggers > 0 && buildingTriggers > 0, "Progress and building triggers lost their source labels");
        for(const auto map : maps) {
            const auto& declared = content.storyCatalog()->npcActors(uint16_t(map));
            const auto rows = world.npcLayoutSnapshot(map, noFlags);
            check(rows.size() == declared.size(), "NPC layout query returned a different actor count");
            std::vector<std::string> shown;
            for(size_t index = 0; index < declared.size(); ++index) {
                const auto& actor = declared[index];
                const unsigned pose = actor.specialPose ? 16u : unsigned(actor.facing) * 4 + actor.frame;
                check(rows.at(index).at("name") == actor.name, "NPC layout query reordered actors");
                check(rows.at(index).at("pose") == pose, "NPC layout query lost the authored pose");
                if(actor.heading)
                    check(rows.at(index).at("heading") == *actor.heading, "NPC heading did not reach the scene layout");
                else
                    check(rows.at(index).at("heading").is_null(), "Static NPC invented a movement heading");
                check(rows.at(index).at("visible") == actor.visible, "NPC default story visibility was lost");
                if(!actor.visible) shown.push_back(actor.name);
            }
            if(!declared.empty()) {
                tt::Campaign storyVisibility(*content.storyCatalog());
                storyVisibility.setMapNpcVisibility(map, shown, declared);
                const auto overridden = world.npcLayoutSnapshot(map, storyVisibility);
                for(size_t index = 0; index < declared.size(); ++index)
                    check(overridden.at(index).at("visible") == !declared[index].visible,
                          "NPC story visibility override was not reflected by the layout query");
            }
        }

        tt::AudioEngine audio(resources);
        bool buildingSound = false;
        for(const auto& instance : resources.json("buildings.json").at("instances")) {
            for(const auto& part : instance.at("parts")) {
                if(!part.at("visual").contains("sound_open_id")) continue;
                const auto events =
                    buildings.applyCommand({ instance.at("id").get<std::string>(), part.at("name").get<std::string>(),
                                             tt::BuildingAction::Open });
                for(const auto& event : events) {
                    if(event.kind != tt::BuildingEventKind::PlaySound) continue;
                    audio.play(content.soundCommand(tt::SoundSignal(uint16_t(event.soundId))));
                    ++sounds;
                    buildingSound = true;
                }
                break;
            }
            if(buildingSound) break;
        }
        check(buildingSound, "BuildingSystem never delivered an opening sound");
        for(const auto& entry : tt::fs::recursive_directory_iterator(content.root / "characters")) {
            if(!entry.is_regular_file() || entry.path().filename() != "battle.json") continue;
            const auto name = entry.path().lexically_relative(content.root).generic_u8string();
            const auto& battle = resources.json(name);
            if(battle.contains("clips") && battle.at("clips").contains("attack_sound")) {
                audio.play(tt::PsgCommand{ uint16_t(battle.at("clips").at("attack_sound").get<int>()) });
                ++sounds;
            }
        }
        walkSounds(resources.json("battle_art.json"), audio, sounds);
        const auto& events = resources.json("events.json");
        for(const auto& node : events.at("nodes").items()) {
            if(node.value().value("op", "") == "sound") {
                audio.play(tt::PsgCommand{ uint16_t(node.value().at("value").get<int>()) });
                ++sounds;
            }
        }

        auto mechanismScene = loadScene(resources, "2804_2811");
        tt::Campaign mechanisms(*content.storyCatalog());
        for(const char* flag : { "进度·四机关迷宫-机关室一·音效", "进度·四机关迷宫-机关室二·音效",
                                 "进度·四机关迷宫-机关室五·音效", "进度·四机关迷宫-机关室四·音效" })
            check(mechanisms.setMapFlag(flag, true), "Missing four-mechanism progress flag");
        auto mechanismTriggers = tt::sceneTriggers(*catalog, 10244, 0x2811, mechanismScene.passage.size());
        tt::applyMapProgress(*catalog, 10244, mechanisms, mechanismScene.passage, mechanismTriggers);
        for(int y = 4; y <= 7; ++y)
            check(walkable(mechanismScene, 4, y), "Four-mechanism progress did not open its cell");

        auto switchScene = loadScene(resources, "1601_1604");
        tt::Campaign switchOne(*content.storyCatalog());
        check(switchOne.setMapFlag("进度·左慈洞府-内府·音效·其二", true), "Missing switch progress flag");
        auto switchTriggers = tt::sceneTriggers(*catalog, 5633, 0x1604, switchScene.passage.size());
        tt::applyMapProgress(*catalog, 5633, switchOne, switchScene.passage, switchTriggers);
        check(!walkable(switchScene, 12, 9) && walkable(switchScene, 15, 12),
              "Switch progress changed the wrong door cells");

        tt::CombatRules rules(content.combatCatalog());
        tt::PartyRoster party(rules);
        for(unsigned id = 1; id <= 4; ++id) {
            party.recruit(id);
            party.replaceRecord(id, rules.createCharacter(id, 5000));
        }
        party.setFormation({ 1, 2, 3, 4, 0, 0, 0, 0 });
        std::vector<tt::BattleParticipant> participants;
        for(unsigned id = 1; id <= 4; ++id) participants.push_back({ party.character(id), id - 1, false });
        tt::CombatRandom random;
        const auto boss = rules.prepareBattle(0, tt::FormationBattle{ 76 }, participants, random);
        check(boss.x[4] == -4 && boss.y[4] == 8, "Taodong boss negative anchor was not preserved");
        tt::BattleView battleView(content);
        check(battleView.unitBounds(boss, 4)[0] == -4, "Battle view lost the boss negative anchor");
        check(battleView.targetCursorPosition(boss, 4) == std::array<int, 2>{ 80, 64 },
              "Battle target cursor wrapped a negative anchor");

        std::cout << "PASS " << scenes << " scenes, " << maps.size() << " maps, " << sounds
                  << " sound requests, key doors and Taodong boss anchor\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
