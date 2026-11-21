#include "tt/core/content.hpp"
#include "tt/economy.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/story/sources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_catalog.hpp"
#include <fstream>
#include <set>
#include <stdexcept>

namespace tt {
Json readJson(const fs::path& path) {
    std::ifstream file(path);
    if(!file) throw std::runtime_error("Cannot open: "+path.u8string());
    try { Json value; file>>value; return value; }
    catch(const std::exception& e) { throw std::runtime_error(path.u8string()+": "+e.what()); }
}
Content::Content(const fs::path& directory):root(fs::absolute(directory)) {
    const ResourceBundle resources(root);
    resourceData=resources.data;
    loadFontGlyphs(resources.json("font_glyphs.json"));
    std::set<fs::path> applied;
    for(const auto& story:storySources(*this))if(applied.insert(story.font).second)
        loadFontGlyphs(resources.json(fs::relative(story.font,root).generic_u8string()));
    if(resources.contains("story_campaign.json")){
        const auto campaign=resources.json("story_campaign.json");
        loadFontGlyphs(campaign.at("font"));
    }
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
