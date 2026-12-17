#pragma once
#include "tt/ui/field_state.hpp"
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt {
struct ShopItemRow {
    unsigned item=0;
    std::optional<ItemDefinition> definition;
    // CharacterId of the party member wearing it; zero for a bag item.
    unsigned wearer = 0;
};
enum class ShopComparison : uint8_t {Same,Increase,Decrease};
struct ShopActor {
    bool present=false,highlighted=false;
    uint32_t sprite = 0;
    std::optional<ShopComparison> comparison;
};
struct ShopPresentation {
    ShopState state;
    GoldBalance gold = 0;
    uint32_t frame = 0;
    std::vector<ShopItemRow> rows;
    unsigned selected = 0, selectedQuantity = 0;
    GoldBalance price = 0;
    std::optional<ItemDefinition> selectedDefinition;
    std::vector<ShopActor> actors;
    const ShopLabels* labels = nullptr;
    std::vector<unsigned> firstMaterials,secondMaterials;
    std::vector<unsigned> firstQuantities,secondQuantities;
    std::optional<CraftRecipe> recipe;
    std::optional<ItemDefinition> recipeProduct;
    // Silver tier flow: worn candidates first, then the bag.
    std::vector<ShopItemRow> upgradeRows;
    std::optional<ItemDefinition> upgradeCurrent, upgradeNext, upgradeDestination;
    std::optional<UpgradeQuote> upgradeQuote, inheritQuote;
    std::vector<unsigned> donors;
    unsigned donor = 0;
    unsigned upgradeTierCap = kMaxEquipmentTier;
};
}
