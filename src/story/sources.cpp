#include "tt/story/sources.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/core/resource_bundle.hpp"
#include <set>

namespace tt {
std::vector<StorySource> storySources(const Content& content){
    std::vector<StorySource> result;std::set<fs::path> stories;std::set<std::string> names;
    // This resolver checks canonical containment and file existence, including links.
    const ResourceBundle resources(content);
    const auto add=[&](const Json& row,const std::string& program){
        const auto story=resources.path(row.at("story_file").get<std::string>());
        const auto font=resources.path(row.at("font_file").get<std::string>());
        if(!stories.insert(story).second)throw std::runtime_error("Duplicate story source");
        result.push_back({story,font,program});
    };
    if(resources.contains("story_programs.json")){
        const auto registry=resources.json("story_programs.json");
        std::set<std::string> fields={"schema","programs"};if(registry.contains("source_dependencies"))fields.insert("source_dependencies");
        json_checks::fields(registry,fields);
        if(registry.at("schema")!=1||!registry.at("programs").is_array())throw std::runtime_error("Invalid story source registry");
        for(const auto& row:registry.at("programs")){
            json_checks::fields(row,{"program","story_file","font_file"});const auto name=row.at("program").get<std::string>();
            if(name.empty()||name.size()>100||!names.insert(name).second)throw std::runtime_error("Invalid/duplicate story source name");
            add(row,name);
        }
    }
    return result;
}
}
