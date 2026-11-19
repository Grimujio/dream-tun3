#pragma once
#include "tt/core/content.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include <array>

namespace tt {
class WorldSession;
class OriginalBattle;
class OriginalInventory;
struct BattleMenuState;
class InterfaceView {
public:
    explicit InterfaceView(const Content& content);
    std::vector<uint32_t> menu(const WorldSession& world) const;
    std::vector<uint32_t> shop(const WorldSession& world) const;
    std::vector<uint32_t> crafting(const WorldSession& world) const;
    std::vector<uint32_t> battle(const OriginalBattle& runtime,const BattleMenuState& menu,const OriginalInventory& inventory,bool withCursors=true) const;
    void treasure(const WorldSession& world,std::vector<uint32_t>& pixels,const std::vector<uint8_t>& frame,const std::vector<uint8_t>& cursor) const;
private:
    const Content& content;
    Json definitions;
    std::shared_ptr<const OriginalCharacterResources> characterResources;
    std::map<std::string,SpriteBank> characterImages;
    std::map<unsigned,Json> menuNames,partyNames;
    std::map<std::string,std::vector<uint8_t>> banks;
    const Json& uiForWorld(unsigned actor) const;
    const SpriteBank* imagesForWorld(unsigned actor) const;
    unsigned imageSpacing(const std::array<uint8_t,8>& actors,const char* field="shop_spacing") const;
};
}
