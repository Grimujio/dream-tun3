#pragma once
#include "../../../third_party/json.hpp"
#include "tt/audio/requests.hpp"
#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace tt {
using Json = nlohmann::json;
namespace fs = std::filesystem;
inline constexpr size_t glyphScanlines = 16;
// A decoded glyph: sixteen scanlines of sixteen pixels, most significant bit leftmost.
using GlyphBitmap = std::array<uint16_t, glyphScanlines>;
class ResourceBundle;
class Economy;
struct InventoryCatalog;
struct InterfaceAssets;
struct StoryCatalog;
class WorldMapCatalog;
class CharacterResources;
class BattleArtCatalog;
struct CombatCatalog;
class BuildingCatalog;
struct ResourceBundleData;
Json readJson(const fs::path& path);
uint32_t checksum32(const std::string& bytes);
void writeCheckedJson(const fs::path& file, const std::string& format, const std::string& identity, const Json& state);
Json readCheckedJson(const fs::path& file, const std::string& format, const std::string& identity);
struct Content {
    fs::path root;
    explicit Content(const fs::path& directory);
    const GlyphBitmap& dialogueGlyph(unsigned id) const;
    std::shared_ptr<const CharacterResources> characterResources() const;
    std::shared_ptr<const BattleArtCatalog> battleArtCatalog() const;
    std::shared_ptr<const InventoryCatalog> inventoryCatalog() const;
    std::shared_ptr<const InterfaceAssets> interfaceAssets() const;
    const Economy& economy() const;
    std::shared_ptr<const StoryCatalog> storyCatalog() const;
    std::shared_ptr<const WorldMapCatalog> worldMapCatalog() const;
    uint16_t mapRegion(uint16_t map) const;
    std::shared_ptr<const CombatCatalog> combatCatalog() const;
    std::shared_ptr<const CombatCatalog> combatCatalog(unsigned playthrough) const;
    std::shared_ptr<const BuildingCatalog> buildingCatalog() const;
    PsgCommand soundCommand(SoundSignal signal) const;

private:
    friend class ResourceBundle;
    void readFontGlyphs(const ResourceBundle& resources);
    std::shared_ptr<const std::unordered_map<unsigned, GlyphBitmap>> fontGlyphs;
    std::shared_ptr<const ResourceBundleData> resourceData;
    mutable std::unique_ptr<std::mutex> catalogMutex = std::make_unique<std::mutex>();
    mutable std::shared_ptr<const CharacterResources> characterCache;
    mutable std::unique_ptr<std::once_flag> battleArtOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const BattleArtCatalog> battleArtCache;
    mutable std::unique_ptr<std::once_flag> inventoryOnce = std::make_unique<std::once_flag>();
    mutable std::unique_ptr<std::once_flag> interfaceOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const InventoryCatalog> inventoryCache;
    mutable std::shared_ptr<const InterfaceAssets> interfaceCache;
    mutable std::shared_ptr<const Economy> economyCache;
    mutable std::unique_ptr<std::once_flag> storyOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const StoryCatalog> storyCache;
    mutable std::unique_ptr<std::once_flag> worldMapOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const WorldMapCatalog> worldMapCache;
    mutable std::unique_ptr<std::once_flag> combatOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const CombatCatalog> combatCache;
    mutable std::unique_ptr<std::once_flag> playthroughOnce = std::make_unique<std::once_flag>();
    mutable std::array<std::shared_ptr<const CombatCatalog>, 4> playthroughCaches{};
    mutable std::unique_ptr<std::once_flag> buildingOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const BuildingCatalog> buildingCache;
    mutable std::unique_ptr<std::once_flag> soundOnce = std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const std::array<PsgCommand, soundSignalCount>> soundCache;
};
}
