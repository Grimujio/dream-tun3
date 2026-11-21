#include "tt/core/content.hpp"
#include "tt/economy.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_catalog.hpp"
#include <fstream>
#include <stdexcept>

namespace tt {
Json readJson(const fs::path& path) {
    std::ifstream file(path);
    if(!file) throw std::runtime_error("Cannot open: "+path.u8string());
    try { Json value; file>>value; return value; }
    catch(const Json::exception& e) { throw std::runtime_error(path.u8string()+": "+e.what()); }
}
Content::Content(const fs::path& directory):root(fs::absolute(directory)) {
    const ResourceBundle resources(root);
    resourceData=resources.data;
    readFontGlyphs(resources);
}

const Economy& Content::economy() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!economyCache)economyCache=std::make_shared<const Economy>(*this);
    return *economyCache;
}
std::shared_ptr<const OriginalCombatCatalog> Content::combatCatalog() const {
    std::call_once(*combatOnce,[&]{combatCache=std::make_shared<const OriginalCombatCatalog>(*this);});
    return combatCache;
}

std::shared_ptr<const OriginalCharacterResources> Content::characterResources() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!characterCache)characterCache=std::make_shared<OriginalCharacterResources>(*this);
    return characterCache;
}
}
