#pragma once
#include "tt/inventory/inventory.hpp"
#include <set>

namespace tt {
class PartyRoster;
struct CraftRecipe {std::string id;ItemAmount product;std::vector<ItemAmount> materials;uint32_t gold=0;unsigned equippedMaterial=0;};
struct DropEntry {ItemAmount item;unsigned chance=0;};
struct LootProgress {
    uint32_t random=0x6d2b79f5;
    std::vector<ItemAmount> pending;
    std::set<unsigned> firstWins;
    Json encode() const;
    void restore(const Json& value,const OriginalInventory& inventory);
    void defer(ItemAmount item);
private:
    friend class Economy;
    std::vector<LootLine> claim(OriginalInventory& inventory);
};
class VictoryLootPlan {
    friend class Economy;
    friend class BattleSession;
    VictoryLootPlan(const OriginalInventory& inventory,const LootProgress& loot);
    void verify(const OriginalInventory& inventory,const LootProgress& loot) const;
    void publish(OriginalInventory& inventory,LootProgress& loot) && noexcept;

    const OriginalInventory* source;
    uint64_t revision;
    Json previousProgress;
    OriginalInventory stock;
    LootProgress progress;
    std::vector<LootLine> receipt;
};
class Economy {
public:
    explicit Economy(const Content& content);
    const std::vector<CraftRecipe>& recipes() const {return crafting;}
    std::vector<unsigned> selectableMaterials(const OriginalInventory& inventory,const PartyRoster* party=nullptr,unsigned first=0) const;
    const CraftRecipe* recipeForPair(unsigned first,unsigned second) const;
    InventoryResult craftPair(unsigned first,unsigned second,OriginalInventory& inventory,uint32_t& gold,PartyRoster* party=nullptr) const;
    const std::vector<unsigned>& shopShelf(const std::string& id) const;
    const Json& labels() const {return text;}
    InventoryResult craft(const std::string& recipe,OriginalInventory& inventory,uint32_t& gold,PartyRoster* party=nullptr) const;
    unsigned materialQuantity(unsigned item,const OriginalInventory& inventory,const PartyRoster* party=nullptr,unsigned other=0) const;
    std::vector<ItemAmount> roll(const std::vector<unsigned>& defeated,uint32_t& random) const;
    std::vector<ItemAmount> awardFirstWins(const std::vector<unsigned>& defeated,LootProgress& progress) const;
    VictoryLootPlan prepareVictoryLoot(const std::vector<unsigned>& defeated,const OriginalInventory& inventory,
                                       const LootProgress& loot) const;
private:
    std::vector<CraftRecipe> crafting;
    std::set<unsigned> equippedMaterials;
    std::map<unsigned,std::vector<DropEntry>> drops;
    std::map<unsigned,ItemAmount> firstWinRewards;
    Json text;
    std::map<std::string,std::vector<unsigned>> shopShelves;
};
}
