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
#include <limits>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
void applyPlaythroughOverrides(CombatCatalog& catalog, const Json& document, unsigned playthrough) {
    if(!document.is_object() || document.at("schema") != 3 || !document.contains("enemies") ||
       !document.at("enemies").is_array())
        throw std::runtime_error("Invalid compiled playthrough enemy table");
    std::set<unsigned> seen;
    for(const auto& row : document.at("enemies")) {
        if(!row.is_object() || json_checks::bounded(row.at("playthrough"), 5) != playthrough) continue;
        const auto id = unsigned(json_checks::positive(row.at("id"), 65535));
        if(!catalog.hasEnemy(id)) throw std::runtime_error("Unknown playthrough enemy ID");
        auto& enemy = catalog.enemy(id);
        if(!seen.insert(id).second) throw std::runtime_error("Duplicate playthrough enemy override");
        const bool storySpecial = enemy.category == EnemyCategory::StorySpecial;
        const auto hp = json_checks::positive(row.at("hp"), 0xffffffffu);
        const auto attack = json_checks::positive(row.at("attack"), 0xffffffffu);
        const auto defense = json_checks::positive(row.at("defense"), 0xffffffffu);
        const auto magicDefense = json_checks::bounded(row.at("magic_defense"), 0xffffffffu);
        const auto intelligence = json_checks::bounded(row.at("intelligence"), 0xffffffffu);
        const auto speed = json_checks::positive(row.at("speed"), 0xffffffffu);
        const auto targetLevel = json_checks::positive(row.at("target_level"), UINT32_MAX);
        const auto xpReward = json_checks::bounded(row.at("xp_reward"), 0xffffffff);
        const auto goldReward = json_checks::bounded(row.at("gold_reward"), UINT64_MAX);
        if(storySpecial && (xpReward || goldReward))
            throw std::runtime_error("Story special enemy must keep zero reward overrides");
        if(!storySpecial && (!xpReward || goldReward != enemy.goldReward))
            throw std::runtime_error("Invalid playthrough enemy rewards");
        enemy.hp = unsigned(hp);
        enemy.attack = unsigned(attack);
        enemy.defense = unsigned(defense);
        enemy.magicDefense = unsigned(magicDefense);
        enemy.intelligence = unsigned(intelligence);
        enemy.speed = unsigned(speed);
        enemy.targetLevel = unsigned(targetLevel);
        enemy.xpReward = unsigned(xpReward);
        enemy.goldReward = goldReward;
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
SoundCommand Content::soundCommand(SoundSignal signal) const {
    const std::lock_guard<std::mutex> lock(*soundMutex);
    if(!soundCache) {
        const ResourceBundle resources(*this);
        const auto& sfx = resources.json("sfx.json");
        const auto& sounds = sfx.at("sounds");
        const auto& declared = sfx.at("signals");
        if(sfx.at("schema") != 1 || !sounds.is_array() || sounds.empty() || !declared.is_array() ||
           declared.size() != soundSignalCount)
            throw std::runtime_error("sfx.json: invalid sound table");
        // Event and building sound values index this list, so it must be the
        // runtime's own signal order.
        for(std::size_t i = 0; i < soundSignalCount; ++i)
            if(declared[i] != soundSignalNames[i])
                throw std::runtime_error(std::string("sfx.json: signal order differs from the runtime at ") +
                                         soundSignalNames[i]);
        std::map<std::string, unsigned> signals;
        for(const auto& row : sounds) {
            const auto signal = row.find("signal");
            if(signal != row.end() && signal->is_string()) {
                const auto& idField = row.at("id");
                if(!idField.is_number_unsigned()) throw std::runtime_error("sfx.json: invalid sound ID");
                const auto id = idField.get<unsigned>();
                if(id > std::numeric_limits<uint16_t>::max()) throw std::runtime_error("sfx.json: sound ID too large");
                const auto name = signal->get<std::string>();
                if(!signals.emplace(name, id).second) throw std::runtime_error("sfx.json: duplicate signal " + name);
            }
        }
        auto commands = std::make_shared<std::array<SoundCommand, soundSignalCount>>();
        for(std::size_t i = 0; i < soundSignalCount; ++i) {
            const auto found = signals.find(soundSignalNames[i]);
            if(found == signals.end() || found->second >= sounds.size())
                throw std::runtime_error(std::string("sfx.json: unknown signal ") + soundSignalNames[i]);
            commands->at(i).id = uint16_t(found->second);
        }
        soundCache = commands;
    }
    const auto index = std::size_t(signal);
    if(index >= soundSignalCount) throw std::invalid_argument("Sound signal outside range");
    return soundCache->at(index);
}

std::shared_ptr<const StoryCatalog> Content::storyCatalog() const {
    const std::lock_guard<std::mutex> lock(*storyMutex);
    if(!storyCache) storyCache = std::make_shared<const StoryCatalog>(*this);
    return storyCache;
}
std::shared_ptr<const WorldMapCatalog> Content::worldMapCatalog() const {
    const std::lock_guard<std::mutex> lock(*worldMapMutex);
    if(!worldMapCache) worldMapCache = std::make_shared<const WorldMapCatalog>(*this);
    return worldMapCache;
}
uint16_t Content::mapRegion(uint16_t map) const { return storyCatalog()->mapRegion(map); }
std::shared_ptr<const CombatCatalog> Content::combatCatalog() const {
    const std::lock_guard<std::mutex> lock(*combatMutex);
    if(!combatCache) combatCache = std::make_shared<const CombatCatalog>(*this);
    return combatCache;
}
std::shared_ptr<const CombatCatalog> Content::combatCatalog(unsigned playthrough) const {
    if(playthrough < 1 || playthrough > 5) throw std::invalid_argument("Playthrough outside 1..5");
    if(playthrough == 1) return combatCatalog();
    const std::lock_guard<std::mutex> lock(*playthroughMutex);
    if(!playthroughCaches.front()) {
        const auto base = combatCatalog();
        const ResourceBundle resources(*this);
        const auto& document = resources.json("ngplus.json");
        decltype(playthroughCaches) catalogs{};
        for(unsigned cycle = 2; cycle <= 5; ++cycle) {
            auto catalog = std::make_shared<CombatCatalog>(*base);
            applyPlaythroughOverrides(*catalog, document, cycle);
            if(cycle > 2)
                for(const auto& enemy : catalog->enemies)
                    if(enemy.targetLevel <= catalogs[cycle - 3]->enemy(enemy.id).targetLevel)
                        throw std::runtime_error("Enemy target level must increase each playthrough");
            catalogs[cycle - 2] = std::move(catalog);
        }
        playthroughCaches = std::move(catalogs);
    }
    return playthroughCaches[playthrough - 2];
}
std::shared_ptr<const BuildingCatalog> Content::buildingCatalog() const {
    const std::lock_guard<std::mutex> lock(*buildingMutex);
    if(!buildingCache) buildingCache = std::make_shared<const BuildingCatalog>(*this);
    return buildingCache;
}

std::shared_ptr<const CharacterResources> Content::characterResources() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!characterCache) characterCache = std::make_shared<CharacterResources>(*this);
    return characterCache;
}
std::shared_ptr<const BattleArtCatalog> Content::battleArtCatalog() const {
    const std::lock_guard<std::mutex> lock(*battleArtMutex);
    if(!battleArtCache) battleArtCache = std::make_shared<const BattleArtCatalog>(*this);
    return battleArtCache;
}
}
