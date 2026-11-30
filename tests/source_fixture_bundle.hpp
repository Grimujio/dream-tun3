#pragma once
#include "tt/core/resource_bundle.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace tt::test {
inline void writeSourceFixtureFile(const fs::path& path,const std::string& bytes){
    fs::create_directories(path.parent_path());std::ofstream output(path,std::ios::binary);
    output.write(bytes.data(),std::streamsize(bytes.size()));
    if(!output)throw std::runtime_error("Cannot write isolated source fixture");
}
inline void installSourceFixtureResources(const fs::path& root,Json manifest,const Json& fixture){
    if(fixture.at("schema")!=2||!fixture.at("resources").is_object())throw std::runtime_error("Unsupported source fixture schema");
    for(const auto& entry:fixture.at("resources").items()){
        const auto& name=entry.key();const auto path=fs::u8path(name);
        if(name.empty()||path.is_absolute()||name.find('\\')!=std::string::npos||name.find(':')!=std::string::npos||path.generic_u8string()!=name)
            throw std::runtime_error("Invalid fixture resource path");
        for(const auto& part:path)if(part==".."||part==".")throw std::runtime_error("Invalid fixture resource path");
        const auto bytes=entry.value().dump(2);writeSourceFixtureFile(root/path,bytes);
        manifest["files"][name]={{"bytes",bytes.size()},{"sha256",sha256(bytes)}};
    }
    manifest["inputs"]["fixtures/source-scenario.json"]=sha256(fixture.dump());
    manifest["source_id"]=sha256(manifest.at("inputs").dump(-1,' ',true));
    manifest["content_id"]=sha256(manifest.at("files").dump(-1,' ',true));
    writeSourceFixtureFile(root/"build-manifest.json",manifest.dump(2));
    ResourceBundle verified(root);
}
inline fs::path sourceFixtureBundle(const fs::path& source,const fs::path& destination,const Json& fixture){
    const auto base=fs::weakly_canonical(source),root=fs::weakly_canonical(fs::absolute(destination));
    bool isolated=false;for(const auto& part:root)if(part=="test-output")isolated=true;
    if(!isolated||root==base||root.lexically_relative(base).empty()
       ||*root.lexically_relative(base).begin()!="..")throw std::runtime_error("Fixture resources must be under isolated test-output outside the source bundle");
    const ResourceBundle bundle(base);auto manifest=readJson(base/"build-manifest.json");
    for(const auto& entry:manifest.at("files").items())writeSourceFixtureFile(root/fs::u8path(entry.key()),bundle.bytes(entry.key()));
    installSourceFixtureResources(root,std::move(manifest),fixture);return root;
}
inline void updateSourceFixtureResources(const fs::path& destination,const Json& fixture){
    const auto root=fs::weakly_canonical(fs::absolute(destination));
    bool isolated=false;for(const auto& part:root)if(part=="test-output")isolated=true;
    const ResourceBundle current(root);auto manifest=readJson(root/"build-manifest.json");
    if(!isolated||!manifest.at("inputs").contains("fixtures/source-scenario.json"))throw std::runtime_error("Only an existing isolated source fixture can be updated");
    installSourceFixtureResources(root,std::move(manifest),fixture);
}
}
