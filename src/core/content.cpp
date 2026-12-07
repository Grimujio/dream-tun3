#include "tt/core/content.hpp"
#include "tt/content/building_catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/story/event_schema.hpp"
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

const Json& Content::storyEvents() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!storyEventsCache){
        auto events=ResourceBundle(*this).jsonDocument("original_events.json");
        if(events->at("schema")!=compiledStorySchema||events->contains("source_rom_sha256")||events->contains("source_bank_sha256"))
            throw std::runtime_error("Unsupported world event schema");
        const auto& progress=events->at("campaign");
        json_checks::fields(progress,{"state","triggers"});
        if(!progress.at("state").is_object()||!progress.at("triggers").is_array())
            throw std::runtime_error("Invalid chapter progress declaration");
        storyEventsCache=std::move(events);
    }
    return *storyEventsCache;
}
std::shared_ptr<const OriginalCombatCatalog> Content::combatCatalog() const {
    std::call_once(*combatOnce,[&]{combatCache=std::make_shared<const OriginalCombatCatalog>(*this);});
    return combatCache;
}
std::shared_ptr<const BuildingCatalog> Content::buildingCatalog() const {
    std::call_once(*buildingOnce, [&] { buildingCache = std::make_shared<const BuildingCatalog>(*this); });
    return buildingCache;
}

std::shared_ptr<const OriginalCharacterResources> Content::characterResources() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!characterCache)characterCache=std::make_shared<OriginalCharacterResources>(*this);
    return characterCache;
}
}
