#include "tt/content/character_resources.hpp"

namespace tt {

CharacterResources::CharacterResources(const Content& content)
    :bundle(content),document(bundle.jsonDocument("character_packages.json")){
    if(document->at("schema")!=3)throw std::runtime_error("Unsupported character registry schema");
}
std::string CharacterResources::statusIconsFile() const {
    return document->value("status_icons",std::string{});
}
}
