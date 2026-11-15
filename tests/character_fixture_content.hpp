#pragma once
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <vector>
namespace tt::test {
inline void copyCharacterDefinitions(const fs::path& source,const fs::path& destination){
    fs::create_directories(destination/"npcs");
    fs::copy(source/"npcs",destination/"npcs",fs::copy_options::recursive|fs::copy_options::overwrite_existing);
    fs::create_directories(destination/"characters");
    fs::copy(source/"characters",destination/"characters",fs::copy_options::recursive|fs::copy_options::overwrite_existing);
}
inline void writeFixtureJson(const fs::path& path,const Json& value){
    fs::create_directories(path.parent_path());
    std::ofstream output(path,std::ios::binary);
    output<<value.dump(2);
    if(!output)throw std::runtime_error("Could not write character fixture: "+path.u8string());
}
inline void refreshCharacterFixture(const fs::path& root,const std::vector<std::string>& changed){
    auto manifest=readJson(root/"build-manifest.json");
    for(const auto& name:changed){
        const auto path=root/fs::u8path(name);
        std::ifstream input(path,std::ios::binary);
        if(!input)throw std::runtime_error("Missing character fixture resource: "+name);
        const std::string bytes{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
        manifest["files"][name]={{"bytes",bytes.size()},{"sha256",sha256(bytes)}};
    }
    manifest["inputs"]["fixtures/character-content.json"]=sha256(manifest.at("files").dump(-1,' ',true));
    manifest["source_id"]=sha256(manifest.at("inputs").dump(-1,' ',true));
    manifest["content_id"]=sha256(manifest.at("files").dump(-1,' ',true));
    writeFixtureJson(root/"build-manifest.json",manifest);
    ResourceBundle verified(root);
    for(const auto& name:changed)verified.bytes(name);
}
inline fs::path withCharacterDefinition(const fs::path& source,const fs::path& output,Json definition,Json entry){
    fs::create_directories(output);
    for(const auto& file:fs::directory_iterator(source))if(file.is_regular_file())
        fs::copy_file(file.path(),output/file.path().filename(),fs::copy_options::overwrite_existing);
    copyCharacterDefinitions(source,output);
    auto registry=readJson(output/"character_packages.json");
    const auto id=entry.at("id").get<unsigned>();
    definition["actor_id"]=id;
    definition["initial"]["identity_byte"]=id;
    entry["definition_file"]="characters/fixture/definition.json";
    entry.erase("story_file");entry.erase("font_file");
    const std::string presentation=entry.at("presentation");
    if(!registry.at("presentations").contains(presentation)){
        auto visuals=registry.at("presentations").at("jiangwei");
        visuals["battle"]["library"]=presentation;
        registry["presentations"][presentation]=std::move(visuals);
    }
    registry["characters"].push_back(entry);
    writeFixtureJson(output/"characters/fixture/definition.json",definition);
    writeFixtureJson(output/"character_packages.json",registry);
    refreshCharacterFixture(output,{"characters/fixture/definition.json","character_packages.json"});
    return output;
}
}
