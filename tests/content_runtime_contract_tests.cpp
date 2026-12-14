#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include "tt/audio/audio.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/content/interface_assets.hpp"
#include "tt/content/world_map_catalog.hpp"
#include "tt/render/battle_view.hpp"
#include "tt/render/scene.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/rules/combat.hpp"
#include "tt/story/campaign.hpp"
#include "tt/world/building_system.hpp"
#include "tt/world/map_progress.hpp"
#include "tt/world/session.hpp"
#include "tt/world/terrain.hpp"
#include <chrono>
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

void spritePartBudgets(const tt::Content& content, const tt::ResourceBundle& resources) {
    const InterfaceFixtureDirectory fixture;
    const auto bank = content.characterResources()->worldAssets()->characterFiles.at(1);
    auto descriptor = resources.json(bank);
    const auto pixels = descriptor.at("pixels").get<std::string>();
    auto manifest = tt::readJson(content.root / "build-manifest.json");
    const auto originalFiles = manifest.at("files");
    manifest["files"] = tt::Json::object();
    manifest["inputs"] = tt::Json::object();
    std::vector<std::string> files{ "font_glyphs.json", "character_packages.json", pixels };
    if(descriptor.contains("bindings")) files.push_back(descriptor.at("bindings").get<std::string>());
    for(const auto& file : files) {
        tt::test::writeSourceFixtureFile(fixture.path / tt::fs::u8path(file), resources.bytes(file));
        manifest["files"][file] = originalFiles.at(file);
    }
    const auto publish = [&](unsigned width, unsigned height, size_t count) {
        const tt::Json part{ { "width", width }, { "height", height }, { "x", 0 },
                             { "y", 0 },         { "offset", 0 },      { "priority", false } };
        auto parts = tt::Json::array();
        parts.get_ref<tt::Json::array_t&>().assign(count, part);
        descriptor["frames"] = { { "fixture", { { "parts", std::move(parts) } } } };
        tt::test::installSourceFixtureResources(fixture.path, manifest,
                                                { { "schema", 2 }, { "resources", { { bank, descriptor } } } });
    };
    for(const auto count : { 79u, 80u, 81u }) {
        publish(1, 1, count);
        const tt::Content isolated(fixture.path);
        const tt::SpriteBank sprites(*isolated.characterResources(), bank);
        check(sprites.frame("fixture").parts.size() == count, "Sprite parts were truncated at a former part limit");
    }
    const auto pixelsInBank = tt::decompressResourceShared(resources.bytes(pixels))->size() / 4;
    check(pixelsInBank >= 512, "Sprite budget fixture needs a populated pixel bank");
    const unsigned width = unsigned(std::min<size_t>(512, pixelsInBank));
    const unsigned height = unsigned(std::min<size_t>(512, pixelsInBank / width));
    publish(width, height, (64u * 1024u * 1024u / 4) / (width * height) + 1);
    try {
        const tt::Content isolated(fixture.path);
        const tt::SpriteBank rejected(*isolated.characterResources(), bank);
    } catch(const std::runtime_error& error) {
        check(std::string(error.what()).find("frame pixel budget") != std::string::npos,
              "Oversized sprite frame was rejected for the wrong reason");
        return;
    }
    throw std::runtime_error("Oversized sprite frame exceeded the pixel budget without rejection");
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

void sharedSceneLoading(const tt::Content& content) {
    using Clock = std::chrono::steady_clock;
    const tt::ResourceBundle pack(content);
    const tt::ResourceBundle anotherReader(content);
    const auto sample = [&](const char* label, const auto& load, uint64_t reads, uint64_t decodes) {
        const auto before = pack.statistics();
        const auto start = Clock::now();
        auto scene = load();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
        const auto after = pack.statistics();
        check(after.fileReads - before.fileReads == reads, "Unexpected scene file read count");
        check(after.sceneBodyDecodes - before.sceneBodyDecodes == decodes, "Unexpected scene body decode count");
        std::cout << "Scene " << label << " bytes=" << after.bytesRead - before.bytesRead << " decodes=" << decodes
                  << " microseconds=" << elapsed << '\n';
        return scene;
    };
    const auto first = sample("cold", [&] { return loadScene(pack, "0000_0000"); }, 2, 1);
    const auto revisited = sample("revisit", [&] { return loadScene(anotherReader, "0000_0000"); }, 0, 0);
    const auto other = sample("other entry", [&] { return loadScene(anotherReader, "0000_0001"); }, 1, 0);
    check(&first.body() == &revisited.body() && &first.body() == &other.body(),
          "Same bundle did not reuse the decoded scene body");
    check(first.entryX != other.entryX && first.entryY != other.entryY && first.cameraX != other.cameraX &&
              first.cameraY != other.cameraY,
          "Shared body replaced independent entry placement");
    check(first.render(0, 0, 320, 224) == other.render(0, 0, 320, 224),
          "Shared scene entries rendered different body pixels");
    const auto& body = first.body();
    const auto retainedBytes =
        sizeof(body) + body.cells.capacity() * sizeof(tt::TileCell) + body.passage.capacity() * sizeof(tt::Passage) +
        body.tilePixels.capacity() +
        (body.palette.size() > tt::Palette::standardSize ? body.palette.size() * sizeof(uint32_t) : 0);
    std::cout << "Scene decoded body retained bytes=" << retainedBytes << '\n';

    const tt::Content independent(content.root);
    const tt::ResourceBundle independentPack(independent);
    const auto separate = loadScene(independentPack, "0000_0000");
    check(&separate.body() != &body && independentPack.statistics().sceneBodyDecodes == 1,
          "Different Content instances share a scene cache");
}

bool walkable(const tt::Scene& scene, const std::vector<tt::Passage>& passage, int x, int y) {
    tt::MapTerrain terrain(scene.width, scene.height, passage);
    const auto* cell = terrain.at(x, y);
    return cell && cell->walkable(tt::TravelMode::Normal);
}

std::string fixtureSceneContainer(unsigned width, unsigned height) {
    const unsigned area = width * height;
    std::string scene(36 + 64 * 4 + area + area * 16 * 4 + 64, '\0');
    scene.replace(0, 4, "TTSC");
    const auto write = [&](size_t offset, unsigned value, unsigned bytes) {
        for(unsigned index = 0; index < bytes; ++index) scene[offset + index] = char(value >> (index * 8));
    };
    write(4, 2, 2);
    write(6, 36, 2);
    write(8, width, 2);
    write(10, height, 2);
    write(16, width * 32 - 1, 2);
    write(18, height * 32 - 1, 2);
    write(22, 1, 2);
    write(24, 64, 2);
    write(28, area * 16, 4);
    write(32, area, 4);
    std::fill_n(scene.begin() + 36 + 64 * 4, area, char(tt::Passage::Open));
    scene[36 + 64 * 4 + area - 1] = char(tt::Passage::Blocked);
    return scene;
}

std::string storedSceneBody(const std::string& body) {
    std::string packed("TTZ1");
    for(unsigned shift = 0; shift < 32; shift += 8) packed.push_back(char(body.size() >> shift));
    packed.append("\x78\x01", 2);
    for(size_t offset = 0; offset < body.size();) {
        const auto block = unsigned(std::min<size_t>(65535, body.size() - offset));
        packed.push_back(char(offset + block == body.size()));
        for(const unsigned field : { block, block ^ 65535u }) {
            packed.push_back(char(field));
            packed.push_back(char(field >> 8));
        }
        packed.append(body, offset, block);
        offset += block;
    }
    const uint32_t adler = tt::compressed_resource_detail::adler32({ body.begin(), body.end() });
    for(int shift = 24; shift >= 0; shift -= 8) packed.push_back(char(adler >> shift));
    return packed;
}

void namedOpening(const tt::Content& content, const tt::ResourceBundle& resources) {
    constexpr auto opening = u8"主线/刘备宅·刘母勉励刘备出门";
    const auto& graph = resources.json("events.json");
    check(graph.at("schema") == 7 && !graph.contains("entries") && graph.at("start").at("node") == opening,
          "Published story does not declare the named opening");
    tt::WorldSession world(content);
    check(world.observe().at("last_event") == "", "A new session reports a story event before it starts");
    world.newGame();
    const auto initial = world.observe();
    check(world.eventNode() == opening && initial.at("last_event") == opening &&
              initial.at("event").at(0).get<bool>() && initial.at("event").at(3) == "",
          "New game did not start the declared opening node");
    for(unsigned frame = 0; frame < 1000 && !world.talking(); ++frame) world.step();
    const auto dialogue = world.observe();
    check(world.talking() && dialogue.at("dialogue").at("speaker") == u8"刘母" && dialogue.at("last_event") == opening,
          "The opening node did not begin Liu Bei's conversation with his mother");
    for(unsigned frame = 0; frame < 8000 && !world.freeToMove(); ++frame)
        world.step(frame % 17 ? tt::InputActions{} : tt::InputAction::Confirm);
    check(world.canSave() && world.observe().at("map") == 256, "Named opening did not release control in Lousang");
}

void mapCapacity(const tt::Content& content, const tt::ResourceBundle& resources) {
    const InterfaceFixtureDirectory fixture;
    constexpr int width = 2048, height = 8;
    constexpr int lastX = width - 1, lastY = height - 1;
    const std::string flag = "capacity-fixture-last-cell";
    const std::string target = "capacity-fixture/mark";
    const std::string end = "capacity-fixture/end";
    const tt::Json trigger{ { "on", "step" }, { "target", target } };
    auto flags = resources.json("progress_flags.json");
    flags["flags"].push_back(flag);
    auto events = resources.json("events.json");
    events["nodes"][target] = { { "op", "set_progress" }, { "flag", flag }, { "next", end } };
    events["nodes"][end] = { { "op", "end" } };
    events["map_music"]["65535"] = content.storyCatalog()->mapMusic(0);
    events["map_regions"]["65535"] = content.storyCatalog()->mapRegion(0);
    auto field = resources.json("field.json");
    field["maps"]["65535"] = { { "objects", tt::Json::array() }, { "graphics", tt::Json::array() } };
    auto progress = resources.json("map_progress.json");
    progress["maps"]["65535"] = tt::Json::array(
        { { { "when", true }, { "cell", width * height - 1 }, { "passage", "open" }, { "trigger", trigger } } });
    const tt::Json overrides{ { "schema", 2 },
                              { "resources",
                                { { "progress_flags.json", flags },
                                  { "events.json", events },
                                  { "field.json", field },
                                  { "map_progress.json", progress } } } };
    const auto root = tt::test::sourceFixtureBundle(content.root, fixture.path, overrides);
    auto manifest = tt::readJson(root / "build-manifest.json");
    const auto put = [&](const std::string& name, const std::string& bytes) {
        tt::test::writeSourceFixtureFile(root / tt::fs::u8path(name), bytes);
        manifest["files"][name] = { { "bytes", bytes.size() }, { "sha256", tt::sha256(bytes) } };
    };
    const auto putScene = [&](const std::string& key, unsigned columns, unsigned rows) {
        auto bytes = fixtureSceneContainer(columns, rows);
        auto entry = std::string("TTSC\x03\0\x52\0", 8) + bytes.substr(12, 10);
        std::fill_n(bytes.begin() + 12, 10, '\0');
        const auto digest = tt::sha256(bytes);
        put("assets/scene_bodies/" + digest + ".ttsc", storedSceneBody(bytes));
        put("assets/scenes/" + key + "/scene.ttsc", entry + digest);
    };
    putScene("FFFF_FFFF", width, height);
    putScene("FFFF_FFFE", 128, 64);
    putScene("FFFF_FFFD", 128, 65);
    putScene("FFFF_FFFC", 256, 16);
    putScene("FFFF_FFFB", 145, 113);
    tt::test::installSourceFixtureResources(root, std::move(manifest), overrides);
    const tt::Content isolated(root);
    const tt::ResourceBundle bundle(isolated);
    const auto largest = loadScene(bundle, "FFFF_FFFF");
    check(largest.body().passage.size() == 16384 && largest.entryX == 65535,
          "A maximum-sized scene lost its last pixel");
    check(loadScene(bundle, "FFFF_FFFE").body().passage.size() == 128 * 64, "8,192 cells did not load");
    check(loadScene(bundle, "FFFF_FFFD").body().passage.size() == 128 * 65, "More than 8,192 cells did not load");
    check(loadScene(bundle, "FFFF_FFFC").width == 256, "A 256-wide scene did not load");
    bool rejected = false;
    try {
        loadScene(bundle, "FFFF_FFFB");
    } catch(const tt::ResourceError& error) {
        rejected = std::string(error.what()).find("Invalid scene dimensions") != std::string::npos;
    }
    check(rejected, "A scene one cell beyond the budget was accepted");

    auto checkpoint = tt::test::faceLeader(tt::test::stableNewGameCheckpoint(content), (lastX - 1) * 32, lastY * 32, 3);
    checkpoint["field"]["map"] = checkpoint["field"]["visual"] = 65535;
    auto world = tt::WorldSession::fromCheckpoint(isolated, checkpoint);
    check(world->observe().at("last_event") == "", "A restored checkpoint reports an event before a trigger runs");
    const auto* cell = world->terrainCell(lastX, lastY);
    const auto* onStep = world->mapTrigger(lastX, lastY, tt::MapTriggerKind::Step);
    check(cell && cell->walkable() && onStep && onStep->node == target, "The final map cell lost passage or trigger");
    world->step(tt::InputAction::East);
    for(unsigned frame = 0; frame < 500 && !world->canSave(); ++frame) world->step({});
    check(world->observe().at("last_event") == target, "The final-cell trigger did not report its named event");
    const auto saved = world->checkpoint();
    const auto& savedFlags = saved.at("field").at("progress_flags");
    check(std::find(savedFlags.begin(), savedFlags.end(), flag) != savedFlags.end(),
          "The final cell trigger did not run");
    const auto restored = tt::WorldSession::fromCheckpoint(isolated, saved);
    const auto again = restored->checkpoint();
    check(again.at("field").at("map") == 65535 && again.at("field").at("visual") == 65535 &&
              again.at("field").at("progress_flags") == savedFlags && again.at("scene") == saved.at("scene"),
          "The final cell or its trigger state did not survive checkpoint restore");
    for(const auto* key : { "map", "visual" }) {
        auto invalid = saved;
        invalid["field"][key] = 65536;
        rejected = false;
        try {
            tt::WorldSession::fromCheckpoint(isolated, invalid);
        } catch(const std::runtime_error&) { rejected = true; }
        check(rejected, "Checkpoint accepted a map or visual ID of 65536");
    }
}

void walkSounds(const tt::Json& node, tt::AudioEngine& audio, unsigned& count) {
    if(node.is_object()) {
        for(const auto& item : node.items()) {
            if((item.key() == "sound" || item.key() == "impact_sound" || item.key() == "start_sound" ||
                item.key() == "attack_sound") &&
               item.value().is_number_integer()) {
                audio.play(tt::SoundCommand{ uint16_t(item.value().get<int>()) });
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
        sharedSceneLoading(content);
        rejectInvalidInterfaceAssets(content, resources);
        spritePartBudgets(content, resources);
        retryFailedCatalogLoads(content, resources);
        namedOpening(content, resources);
        mapCapacity(content, resources);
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
                auto passage = scene.body().passage;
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
                audio.play(tt::SoundCommand{ uint16_t(battle.at("clips").at("attack_sound").get<int>()) });
                ++sounds;
            }
        }
        walkSounds(resources.json("battle_art.json"), audio, sounds);
        const auto& events = resources.json("events.json");
        for(const auto& node : events.at("nodes").items()) {
            if(node.value().value("op", "") == "sound") {
                audio.play(tt::SoundCommand{ uint16_t(node.value().at("value").get<int>()) });
                ++sounds;
            }
        }

        auto mechanismScene = loadScene(resources, "2804_2811");
        tt::Campaign mechanisms(*content.storyCatalog());
        for(const char* flag : { "进度·四机关迷宫-机关室一·音效", "进度·四机关迷宫-机关室二·音效",
                                 "进度·四机关迷宫-机关室五·音效", "进度·四机关迷宫-机关室四·音效" })
            check(mechanisms.setMapFlag(flag, true), "Missing four-mechanism progress flag");
        auto mechanismPassage = mechanismScene.body().passage;
        auto mechanismTriggers = tt::sceneTriggers(*catalog, 10244, 0x2811, mechanismPassage.size());
        tt::applyMapProgress(*catalog, 10244, mechanisms, mechanismPassage, mechanismTriggers);
        for(int y = 4; y <= 7; ++y)
            check(walkable(mechanismScene, mechanismPassage, 4, y), "Four-mechanism progress did not open its cell");

        auto switchScene = loadScene(resources, "1601_1604");
        tt::Campaign switchOne(*content.storyCatalog());
        check(switchOne.setMapFlag("进度·左慈洞府-内府·音效·其二", true), "Missing switch progress flag");
        auto switchPassage = switchScene.body().passage;
        auto switchTriggers = tt::sceneTriggers(*catalog, 5633, 0x1604, switchPassage.size());
        tt::applyMapProgress(*catalog, 5633, switchOne, switchPassage, switchTriggers);
        check(!walkable(switchScene, switchPassage, 12, 9) && walkable(switchScene, switchPassage, 15, 12),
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
