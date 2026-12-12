#include "tt/core/content.hpp"
#include "tt/content/building_catalog.hpp"
#include "tt/content/battle_art_catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/content/story_catalog.hpp"
#include "tt/content/world_map_catalog.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/rules/combat_catalog.hpp"
#include <fstream>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
void applyPlaythroughOverrides(CombatCatalog& catalog, const Json& document, unsigned playthrough) {
    if(!document.is_object() || document.at("schema") != 2 || !document.contains("enemies") ||
       !document.at("enemies").is_array())
        throw std::runtime_error("Invalid compiled playthrough enemy table");
    std::set<unsigned> seen;
    std::map<unsigned, unsigned> stagePools;
    for(const auto& row : document.at("enemies")) {
        if(!row.is_object() || json_checks::bounded(row.at("playthrough"), 5) != playthrough) continue;
        const auto id = unsigned(json_checks::positive(row.at("id"), 65535));
        if(!id || id > catalog.enemies.size()) throw std::runtime_error("Playthrough enemy ID is out of range");
        auto& enemy = catalog.enemies[id - 1];
        if(!seen.insert(id).second) throw std::runtime_error("Duplicate playthrough enemy override");
        const bool storySpecial = enemy.category == EnemyCategory::StorySpecial;
        const auto hp = json_checks::positive(row.at("hp"), 0xffffffffu);
        const auto attack = json_checks::positive(row.at("attack"), 0xffffffffu);
        const auto defense = json_checks::positive(row.at("defense"), 0xffffffffu);
        const auto intelligence = json_checks::bounded(row.at("intelligence"), 0xffffffffu);
        const auto speed = json_checks::positive(row.at("speed"), 0xffffffffu);
        const auto targetLevel = json_checks::bounded(row.at("target_level"), 270);
        const auto poolXp = json_checks::bounded(row.at("pool_xp"), 0xffffffff);
        if(targetLevel < 70 || targetLevel % 10)
            throw std::runtime_error("Playthrough target level is outside the ten-level stages");
        const auto xpReward = json_checks::bounded(row.at("xp_reward"), 0xffffffff);
        const auto goldReward = json_checks::bounded(row.at("gold_reward"), 0xffffffff);
        if(storySpecial) {
            if(poolXp || xpReward || goldReward)
                throw std::runtime_error("Story special enemy must keep zero reward overrides");
        } else {
            const auto [stage, inserted] = stagePools.emplace(unsigned(targetLevel), unsigned(poolXp));
            if(!inserted && stage->second != unsigned(poolXp))
                throw std::runtime_error("Inconsistent playthrough experience pool");
        }
        enemy.hp = unsigned(hp);
        enemy.attack = unsigned(attack);
        enemy.defense = unsigned(defense);
        enemy.intelligence = unsigned(intelligence);
        enemy.speed = unsigned(speed);
        enemy.targetLevel = unsigned(targetLevel);
        enemy.xpPool = storySpecial ? 0 : unsigned(poolXp);
        enemy.xpReward = storySpecial ? 0 : unsigned(xpReward);
        enemy.goldReward = storySpecial ? 0 : unsigned(goldReward);
    }
    for(const auto& enemy : catalog.enemies)
        if(seen.find(enemy.id) == seen.end()) throw std::runtime_error("Playthrough table does not cover every enemy");
}
} // namespace

Json readJson(const fs::path& path) {
    std::ifstream file(path);
    if(!file) throw std::runtime_error("Cannot open: " + path.u8string());
    try {
        Json value;
        file >> value;
        return value;
    } catch(const Json::exception& e) { throw std::runtime_error(path.u8string() + ": " + e.what()); }
}
Content::Content(const fs::path& directory) : root(fs::absolute(directory)) {
    const ResourceBundle resources(root);
    resourceData = resources.data;
    readFontGlyphs(resources);
}
PsgCommand Content::soundCommand(SoundSignal signal) const {
    std::call_once(*soundOnce, [&] {
        const ResourceBundle resources(*this);
        const auto& psg = resources.json("psg.json");
        if(psg.at("schema") != 2 || !psg.at("commands").is_array() || psg.at("commands").empty() ||
           !psg.at("signals").is_object())
            throw std::runtime_error("psg.json: invalid signal table");
        auto commands = std::make_shared<std::array<PsgCommand, soundSignalCount>>();
        const auto commandLimit = unsigned(psg.at("commands").size() - 1);
        for(std::size_t i = 0; i < soundSignalCount; ++i)
            commands->at(i).id =
                uint16_t(json_checks::bounded(psg.at("signals").at(soundSignalNames[i]), commandLimit));
        soundCache = commands;
    });
    const auto index = std::size_t(signal);
    if(index >= soundSignalCount) throw std::invalid_argument("Sound signal outside range");
    return soundCache->at(index);
}

std::shared_ptr<const StoryCatalog> Content::storyCatalog() const {
    std::call_once(*storyOnce, [&] { storyCache = std::make_shared<const StoryCatalog>(*this); });
    return storyCache;
}
std::shared_ptr<const WorldMapCatalog> Content::worldMapCatalog() const {
    std::call_once(*worldMapOnce, [&] { worldMapCache = std::make_shared<const WorldMapCatalog>(*this); });
    return worldMapCache;
}
uint16_t Content::mapRegion(uint16_t map) const { return storyCatalog()->mapRegion(map); }
std::shared_ptr<const CombatCatalog> Content::combatCatalog() const {
    std::call_once(*combatOnce, [&] { combatCache = std::make_shared<const CombatCatalog>(*this); });
    return combatCache;
}
std::shared_ptr<const CombatCatalog> Content::combatCatalog(unsigned playthrough) const {
    if(playthrough < 1 || playthrough > 5) throw std::invalid_argument("Playthrough outside 1..5");
    if(playthrough == 1) return combatCatalog();
    std::call_once(*playthroughOnce, [&] {
        const auto base = combatCatalog();
        const ResourceBundle resources(*this);
        const auto& document = resources.json("ngplus.json");
        for(unsigned cycle = 2; cycle <= 5; ++cycle) {
            auto catalog = std::make_shared<CombatCatalog>(*base);
            catalog->playthrough = cycle;
            applyPlaythroughOverrides(*catalog, document, cycle);
            playthroughCaches[cycle - 2] = catalog;
        }
    });
    return playthroughCaches[playthrough - 2];
}
std::shared_ptr<const BuildingCatalog> Content::buildingCatalog() const {
    std::call_once(*buildingOnce, [&] { buildingCache = std::make_shared<const BuildingCatalog>(*this); });
    return buildingCache;
}

std::shared_ptr<const CharacterResources> Content::characterResources() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!characterCache) characterCache = std::make_shared<CharacterResources>(*this);
    return characterCache;
}
std::shared_ptr<const BattleArtCatalog> Content::battleArtCatalog() const {
    std::call_once(*battleArtOnce, [&] { battleArtCache = std::make_shared<BattleArtCatalog>(*this); });
    return battleArtCache;
}
}
