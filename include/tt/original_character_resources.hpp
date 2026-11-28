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
    const Json& characters() const {return (*document).at("characters");}
    const Json& experience() const {return document->at("experience");}
    const Json& presentations() const {return (*document).at("presentations");}
    const Json* forCharacter(unsigned id) const;
    const Json* forWorldActor(unsigned id) const;
    const Json* forBattleActor(unsigned id) const;
    const Json* traitEffect(unsigned characterId,uint16_t traitId) const;
    std::string statusIconsFile() const;
    std::shared_ptr<const Json> json(const std::string& name) const {return bundle.jsonDocument(name);}
    std::shared_ptr<const std::string> bytes(const std::string& name) const {return bundle.byteData(name);}
private:
    ResourceBundle bundle;
    std::shared_ptr<const Json> document;
    std::map<unsigned,std::string> characterKeys,worldKeys,battleKeys;
    const Json* lookup(const std::map<unsigned,std::string>& keys,unsigned id) const;
};
}
