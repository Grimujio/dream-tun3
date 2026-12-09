#include "tt/audio/audio.hpp"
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

bool endsWith(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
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
        const auto catalog = content.worldMapCatalog();
        const auto manifest = tt::readJson(content.root / "build-manifest.json");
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
        for(const auto& file : manifest.at("files").items()) {
            const std::string name = file.key();
            const std::string suffix = "/scene.ttsc";
            if(name.rfind("assets/scenes/", 0) != 0 || !endsWith(name, suffix)) continue;
            const std::string directory = name.substr(0, name.size() - suffix.size());
            const std::string key = directory.substr(directory.size() - 9);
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
        for(const auto& file : manifest.at("files").items()) {
            const std::string name = file.key();
            if(name.rfind("characters/", 0) == 0 && endsWith(name, "/battle.json")) {
                const auto& battle = resources.json(name);
                if(battle.contains("clips") && battle.at("clips").contains("attack_sound")) {
                    audio.play(tt::PsgCommand{ uint16_t(battle.at("clips").at("attack_sound").get<int>()) });
                    ++sounds;
                }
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
