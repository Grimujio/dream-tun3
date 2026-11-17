#pragma once
#include "json.hpp"
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tt {
using Json = nlohmann::json;
namespace fs = std::filesystem;
class ResourceBundle;
struct ResourceBundleData;
Json readJson(const fs::path& path);
uint32_t checksum32(const std::string& bytes);
void writeCheckedJson(const fs::path& file,const std::string& format,const std::string& identity,const Json& state);
Json readCheckedJson(const fs::path& file,const std::string& format,const std::string& identity);
struct Content {
    Json authoredGlyphs=Json::object();
    fs::path root;
    explicit Content(const fs::path& directory);
    void loadFontGlyphs(const Json& pack);
    const Json& dialogueGlyphRows(unsigned id) const;
private:
    friend class ResourceBundle;
    std::shared_ptr<const ResourceBundleData> resourceData;
};
}
