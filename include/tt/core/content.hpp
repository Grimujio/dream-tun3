#pragma once
#include "../../../third_party/json.hpp"
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace tt {
using Json = nlohmann::json;
namespace fs = std::filesystem;
class ResourceBundle;
class Economy;
class OriginalCharacterResources;
struct OriginalCombatCatalog;
struct ResourceBundleData;
Json readJson(const fs::path& path);
uint32_t checksum32(const std::string& bytes);
void writeCheckedJson(const fs::path& file,const std::string& format,const std::string& identity,const Json& state);
Json readCheckedJson(const fs::path& file,const std::string& format,const std::string& identity);
struct Content {
    fs::path root;
    explicit Content(const fs::path& directory);
    const Json& dialogueGlyphRows(unsigned id) const;
    std::shared_ptr<const OriginalCharacterResources> characterResources() const;
    const Economy& economy() const;
    const Json& storyEvents() const;
    std::shared_ptr<const OriginalCombatCatalog> combatCatalog() const;
private:
    friend class ResourceBundle;
    void readFontGlyphs(const ResourceBundle& resources);
    std::shared_ptr<const Json> fontGlyphs;
    std::shared_ptr<const ResourceBundleData> resourceData;
    mutable std::unique_ptr<std::mutex> catalogMutex=std::make_unique<std::mutex>();
    mutable std::shared_ptr<const OriginalCharacterResources> characterCache;
    mutable std::shared_ptr<const Economy> economyCache;
    mutable std::shared_ptr<const Json> storyEventsCache;
    mutable std::unique_ptr<std::once_flag> combatOnce=std::make_unique<std::once_flag>();
    mutable std::shared_ptr<const OriginalCombatCatalog> combatCache;
};
}
