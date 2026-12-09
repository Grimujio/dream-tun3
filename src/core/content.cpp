#include "tt/core/content.hpp"
#include "tt/content/building_catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/story/event_schema.hpp"
#include <fstream>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
void applyPlaythroughOverrides(OriginalCombatCatalog& catalog, const Json& document, unsigned playthrough) {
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
        const auto hp = json_checks::positive(row.at("hp"), 65535);
        const auto attack = json_checks::positive(row.at("attack"), 65535);
        const auto defense = json_checks::positive(row.at("defense"), 65535);
        const auto intelligence = json_checks::bounded(row.at("intelligence"), 65535);
        const auto speed = json_checks::positive(row.at("speed"), 65535);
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

const Json& Content::storyEvents() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!storyEventsCache) {
        auto events = ResourceBundle(*this).jsonDocument("original_events.json");
        if(events->at("schema") != compiledStorySchema || events->contains("source_rom_sha256") ||
           events->contains("source_bank_sha256"))
            throw std::runtime_error("Unsupported world event schema");
        const auto& progress = events->at("campaign");
        json_checks::fields(progress, { "state", "triggers" });
        if(!progress.at("state").is_object() || !progress.at("triggers").is_array())
            throw std::runtime_error("Invalid chapter progress declaration");
        if(!events->contains("map_regions") || !events->at("map_regions").is_object() ||
           events->at("map_regions").empty())
            throw std::runtime_error("Invalid map region declaration");
        for(const auto& entry : events->at("map_regions").items()) {
            const auto& key = entry.key();
            if(key.empty() || key.size() > 5) throw std::runtime_error("Invalid map region identity");
            for(char digit : key)
                if(digit < '0' || digit > '9') throw std::runtime_error("Invalid map region identity");
            const auto map = std::stoul(key);
            if(map > 65535 || std::to_string(map) != key) throw std::runtime_error("Noncanonical map region identity");
            json_checks::bounded(entry.value(), 255);
        }
        storyEventsCache = std::move(events);
    }
    return *storyEventsCache;
}
uint16_t Content::mapRegion(uint16_t map) const {
    const auto key = std::to_string(map);
    const auto& regions = storyEvents().at("map_regions");
    if(!regions.contains(key)) throw std::runtime_error("Unknown map region: " + key);
    return uint16_t(json_checks::bounded(regions.at(key), 255));
}
std::shared_ptr<const OriginalCombatCatalog> Content::combatCatalog() const {
    std::call_once(*combatOnce, [&] { combatCache = std::make_shared<const OriginalCombatCatalog>(*this); });
    return combatCache;
}
std::shared_ptr<const OriginalCombatCatalog> Content::combatCatalog(unsigned playthrough) const {
    if(playthrough < 1 || playthrough > 5) throw std::invalid_argument("Playthrough outside 1..5");
    if(playthrough == 1) return combatCatalog();
    std::call_once(*playthroughOnce, [&] {
        const auto base = combatCatalog();
        const auto document = ResourceBundle(*this).json("ngplus.json");
        for(unsigned cycle = 2; cycle <= 5; ++cycle) {
            auto catalog = std::make_shared<OriginalCombatCatalog>(*base);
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

std::shared_ptr<const OriginalCharacterResources> Content::characterResources() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!characterCache) characterCache = std::make_shared<OriginalCharacterResources>(*this);
    return characterCache;
}
}
