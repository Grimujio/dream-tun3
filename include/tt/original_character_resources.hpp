#pragma once
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include <map>

namespace tt {
// Immutable resource references. Persistent/world/battle identities remain
// separate; a presentation and its local frame bank may be reused by characters.
class OriginalCharacterResources {
public:
    explicit OriginalCharacterResources(const Content& content);
    const Json& characters() const {return document.at("characters");}
    const Json& presentations() const {return document.at("presentations");}
    const Json* forCharacter(unsigned id) const;
    const Json* forWorldActor(unsigned id) const;
    const Json* forBattleActor(unsigned id) const;
    Json json(const std::string& name) const {return bundle.json(name);}
    std::string bytes(const std::string& name) const {return bundle.bytes(name);}
private:
    ResourceBundle bundle;
    Json document;
    std::map<unsigned,std::string> characterKeys,worldKeys,battleKeys;
    const Json* lookup(const std::map<unsigned,std::string>& keys,unsigned id) const;
};
}
