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
};
enum class ShopComparison : uint8_t {Same,Increase,Decrease};
struct ShopActor {
    bool present=false,highlighted=false;
    uint8_t sprite=0;
    std::optional<ShopComparison> comparison;
};
struct ShopLabels {
    std::vector<uint32_t> forge, cost, materialOne, materialTwo, result;
    std::vector<uint32_t> attack, defense, intelligence, speed;
    std::vector<uint32_t> execute, cancel, craftHint;
    std::vector<uint32_t> confirm, success, missing, poor, full, invalid;
    const std::vector<uint32_t>& notice(const std::string& name) const {
        if(name == "confirm") return confirm;
        if(name == "success") return success;
        if(name == "missing") return missing;
        if(name == "poor") return poor;
        if(name == "full") return full;
        if(name == "invalid") return invalid;
        throw std::runtime_error("Unknown shop notice: " + name);
    }
};
struct ShopPresentation {
    ShopState state;
    uint32_t gold=0,frame=0;
    std::vector<ShopItemRow> rows;
    unsigned selected=0,price=0,selectedQuantity=0;
    std::optional<ItemDefinition> selectedDefinition;
    std::vector<ShopActor> actors;
    ShopLabels labels;
    std::vector<unsigned> firstMaterials,secondMaterials;
    std::vector<unsigned> firstQuantities,secondQuantities;
    std::optional<CraftRecipe> recipe;
    std::optional<ItemDefinition> recipeProduct;
};
}
