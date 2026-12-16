#pragma once
#include "tt/core/content.hpp"
#include "tt/content/interface_assets.hpp"
#include "tt/ui/menu_model.hpp"
#include "tt/ui/shop_model.hpp"
#include "tt/ui/treasure_model.hpp"
#include "tt/ui/battle_hud_model.hpp"
#include "tt/render/sprite_bank.hpp"
#include <array>
#include <map>
#include <string>
#include <vector>

namespace tt {
class WorldSession;
class BattleRuntime;
class Inventory;
struct BattleMenuState;
class InterfaceView {
public:
    explicit InterfaceView(const Content& content);
    std::vector<uint32_t> menu(const MenuPresentation& presentation) const;
    std::vector<uint32_t> shop(const ShopPresentation& presentation) const;
    std::vector<uint32_t> crafting(const ShopPresentation& presentation) const;
    std::vector<uint32_t> upgrading(const ShopPresentation& presentation) const;
    std::vector<uint32_t> battle(const BattleHudPresentation& hud,std::vector<uint32_t>& background,bool withCursors=true) const;
    void treasure(const TreasurePresentation& presentation, std::vector<uint32_t>& pixels, const TileAtlas& frame,
                  const TileAtlas& cursor) const;

private:
    const Content& content;
    std::shared_ptr<const InterfaceAssets> assets;
    // Character portraits are decoded once per file and kept beside the panel
    // that draws them; the content layer only publishes their definitions.
    mutable std::map<std::string,SpriteBank> characterImages;
    // The static tile atlas of each panel, built once so a frame only copies it.
    std::vector<uint8_t> menuTiles{}, shopTiles{};
    std::vector<uint8_t> buildTiles(bool shop) const;
    const CharacterInterface& uiForWorld(unsigned actor) const;
    const CharacterInterface& uiForCharacter(unsigned id) const;
    const SpriteBank* imagesForWorld(unsigned actor) const;
    unsigned imageSpacing(const std::vector<unsigned>& actors, bool record) const;
};
}
