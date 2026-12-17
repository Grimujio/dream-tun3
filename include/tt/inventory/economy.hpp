#pragma once
#include "tt/inventory/inventory.hpp"
#include <cstdint>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt {
class PartyRoster;
// Predecoded shop text: each label is a glyph sequence from the compiled font.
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
struct CraftRecipe {
    std::string id;
    ItemAmount product;
    std::vector<ItemAmount> materials;
    GoldBalance gold = 0;
    unsigned equippedMaterial = 0;
};
struct DropEntry {ItemAmount item;unsigned chance=0;};
// One piece of equipment an upgrade acts on: a bag entry, or an upgradeable
// slot worn by a party member (a CharacterId; zero for a bag entry).
struct EquipmentUpgradeTarget {
    std::optional<InventoryEntryReference> bagEntry;
    unsigned wearer = 0;
    EquipmentSlot slot = EquipmentSlot::Weapon;
};
struct UpgradeQuote {
    unsigned item = 0, currentTier = 0, destTier = 0;
    GoldBalance rawCost = 0, credit = 0, netGold = 0;
    unsigned tierCap = 0;
};
struct UpgradeAccess {
    unsigned tierCap = 0;
    unsigned nextTier = 0, nextRequiredLevel = 0;
};
struct LootProgress {
    uint32_t random=0x6d2b79f5;
    std::vector<ItemAmount> pending;
    std::set<unsigned> firstWins;
    bool operator==(const LootProgress& other) const {
        return random == other.random && pending == other.pending && firstWins == other.firstWins;
    }
    bool operator!=(const LootProgress& other) const { return !(*this == other); }
    Json encode() const;
    void restore(const Json& value,const Inventory& inventory);
    void defer(ItemAmount item);
private:
    friend class Economy;
    std::vector<LootLine> claim(Inventory& inventory);
};
class VictoryLootPlan {
    friend class Economy;
    friend class BattleSession;
    VictoryLootPlan(const Inventory& inventory,const LootProgress& loot);
    void verify(const Inventory& inventory,const LootProgress& loot) const;
    void publish(Inventory& inventory,LootProgress& loot) && noexcept;

    const Inventory* source;
    uint64_t revision;
    LootProgress previousProgress;
    Inventory stock;
    LootProgress progress;
    std::vector<LootLine> receipt;
};
class Economy {
public:
    explicit Economy(const Content& content);
    const std::vector<CraftRecipe>& recipes() const {return crafting;}
    std::vector<unsigned> selectableMaterials(const Inventory& inventory,const PartyRoster* party=nullptr,unsigned first=0) const;
    const CraftRecipe* recipeForPair(unsigned first,unsigned second) const;
    InventoryResult craftPair(unsigned first, unsigned second, Inventory& inventory, GoldBalance& gold,
                              PartyRoster* party = nullptr) const;
    const std::vector<unsigned>& shopShelf(const std::string& id) const;
    const ShopLabels& labels() const { return text; }
    InventoryResult craft(const std::string& recipe, Inventory& inventory, GoldBalance& gold,
                          PartyRoster* party = nullptr) const;
    unsigned materialQuantity(unsigned item,const Inventory& inventory,const PartyRoster* party=nullptr,unsigned other=0) const;
    // Silver tier transactions. Both are atomic: any failure leaves gold, bag
    // and roster exactly as they were. A worn target needs the party roster.
    InventoryResult upgradeEquipment(const EquipmentUpgradeTarget& target, Inventory& inventory, GoldBalance& gold,
                                     PartyRoster* party = nullptr) const;
    // Pays for destTier with 70% of what a higher-tier idle bag donor spent.
    InventoryResult inheritUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem, unsigned destTier,
                                   Inventory& inventory, GoldBalance& gold, PartyRoster* party = nullptr) const;
    std::optional<UpgradeAccess> upgradeAccess(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                                               const PartyRoster* party) const;
    // Pricing preview; destTier 0 quotes the next single step. nullopt when the
    // target or requested tier is unavailable.
    std::optional<UpgradeQuote> quoteUpgrade(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                                             const PartyRoster* party, unsigned donorItem = 0,
                                             unsigned destTier = 0) const;
    // Highest tier the donor's credit covers in full (at least the next step).
    unsigned coveredTier(const EquipmentUpgradeTarget& target, const Inventory& inventory, const PartyRoster* party,
                         unsigned donorItem) const;
    // Idle +1 and higher equipment in the bag, best inheritance credit first.
    // A bag target that is its own identity is left out while it has no second copy.
    std::vector<unsigned> idleUpgrades(const Inventory& inventory, const EquipmentUpgradeTarget& target = {},
                                       const PartyRoster* party = nullptr) const;
    std::vector<ItemAmount> roll(const std::vector<unsigned>& defeated,uint32_t& random) const;
    std::vector<ItemAmount> awardFirstWins(const std::vector<unsigned>& defeated,LootProgress& progress) const;
    VictoryLootPlan prepareVictoryLoot(const std::vector<unsigned>& defeated,const Inventory& inventory,
                                       const LootProgress& loot) const;
private:
    static InventoryResult settleUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem, bool inherit,
                                         unsigned destTier, Inventory& inventory, GoldBalance& gold,
                                         PartyRoster* party);
    std::vector<CraftRecipe> crafting;
    ItemAmount forgeFailure{};
    std::set<unsigned> equippedMaterials;
    std::map<unsigned,std::vector<DropEntry>> drops;
    std::map<unsigned,ItemAmount> firstWinRewards;
    ShopLabels text;
    std::map<std::string,std::vector<unsigned>> shopShelves;
};
}
