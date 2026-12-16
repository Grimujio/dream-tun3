#pragma once
#include "tt/rules/combat.hpp"
#include "tt/core/content.hpp"
#include "tt/inventory/equipment_upgrade.hpp"
#include <limits>
#include <optional>
#include <memory>
#include <map>
#include <set>
#include <string>

namespace tt {
using GoldBalance = uint64_t;
constexpr GoldBalance goldHeadroom(GoldBalance balance) { return std::numeric_limits<GoldBalance>::max() - balance; }

struct GoldTransfer {
    enum class Direction { Debit, Credit };
    Direction direction = Direction::Debit;
    GoldBalance amount = 0;
    static GoldTransfer debit(GoldBalance amount) { return { Direction::Debit, amount }; }
    static GoldTransfer credit(GoldBalance amount) { return { Direction::Credit, amount }; }
};
inline std::optional<GoldBalance> tradeTotal(GoldBalance price, unsigned quantity) {
    if(quantity && price > std::numeric_limits<GoldBalance>::max() / quantity) return std::nullopt;
    return price * quantity;
}

struct ItemStack {uint16_t id=0;uint8_t quantity=0;};
struct ItemAmount {
    unsigned item = 0, quantity = 0;
    bool operator==(const ItemAmount& other) const { return item == other.item && quantity == other.quantity; }
    bool operator!=(const ItemAmount& other) const { return !(*this == other); }
};
struct ItemUseEffect {
    enum class Kind {Restore,IncreaseMaximum};
    Kind kind=Kind::Restore;
    uint32_t hp = 0, mp = 0;
    uint64_t maxHp = 0, maxMp = 0;
    bool allTargets=false;
    bool fullHp = false, fullMp = false;
};
struct FieldTacticEffect {
    unsigned hp=0;
    unsigned mpCost=0;
    bool allTargets=false;
};
enum class RewardKind {Item,Tactic,Cash,Key};
enum class RewardClaimResult {
    Granted,AlreadyCollected,BagFull,KeySlotsFull,GoldLimit,RecipientUnavailable,TacticIneligible,TacticKnown,TacticSlotsFull
};
struct Reward {
    RewardKind kind=RewardKind::Item;
    unsigned id = 0;
    GoldBalance amount = 0;
};
Reward decodeReward(const Json& value);
enum class ItemType : uint8_t {
    Medicine,Tool,Sword,Bow,Blade,Spear,Shield,Helmet,Armor,Accessory
};
struct ItemDefinition {
    unsigned id=0;
    ItemType type=ItemType::Medicine;
    GoldBalance price = 0;
    std::optional<GoldBalance> sellPrice;
    uint32_t attack = 0, defense = 0, magicDefense = 0;
    uint64_t maxHp = 0;
    int32_t intelligence = 0, speed = 0;
    unsigned hitRate = 0, criticalRate = 0, atbRatePercent = 0;
    ItemUseEffect use;
    bool sellable() const {return sellPrice.has_value();}
    bool isWeapon() const {
        return type==ItemType::Sword||type==ItemType::Bow||type==ItemType::Blade||type==ItemType::Spear;
    }
    const char* weaponTypeName() const {
        switch(type){
        case ItemType::Sword:return "sword";
        case ItemType::Bow:return "bow";
        case ItemType::Blade:return "blade";
        case ItemType::Spear:return "spear";
        default:return nullptr;
        }
    }
    const char* typeName() const {
        switch(type) {
        case ItemType::Medicine: return "medicine";
        case ItemType::Tool: return "tool";
        case ItemType::Shield: return "shield";
        case ItemType::Helmet: return "helmet";
        case ItemType::Armor: return "armor";
        case ItemType::Accessory: return "accessory";
        default: return weaponTypeName();
        }
    }
    // Only weapons, shields, helmets and armor carry +1..+10 silver tiers.
    UpgradeSlot upgradeSlot() const { return upgradeSlotForType(typeName()); }
    bool isUpgradeable() const { return isUpgradeableSlot(upgradeSlot()); }
    bool isEquipment() const {return type!=ItemType::Medicine&&type!=ItemType::Tool;}
    std::optional<EquipmentSlot> equipmentSlot() const {
        switch(type){
        case ItemType::Sword:
        case ItemType::Bow:
        case ItemType::Blade:
        case ItemType::Spear: return EquipmentSlot::Weapon;
        case ItemType::Shield: return EquipmentSlot::Shield;
        case ItemType::Helmet: return EquipmentSlot::Helmet;
        case ItemType::Armor: return EquipmentSlot::Armor;
        case ItemType::Accessory: return EquipmentSlot::Accessory1;
        default: return std::nullopt;
        }
    }
    unsigned shopIcon() const {
        switch(type){
        case ItemType::Sword:return 1;
        case ItemType::Bow:return 2;
        case ItemType::Blade:return 3;
        case ItemType::Spear:return 4;
        case ItemType::Shield:return 5;
        case ItemType::Helmet:return 7;
        case ItemType::Armor:return 8;
        case ItemType::Accessory:return 9;
        case ItemType::Medicine:return 10;
        case ItemType::Tool:return 12;
        }
        return 0;
    }
};
struct LootLine {ItemAmount item;bool received=false;};
enum class InventoryResult {Success,InvalidItem,InvalidQuantity,MissingItems,InsufficientGold,GoldLimit,Full,Reserved};
enum class LearnTacticResult { Learned, Ineligible, AlreadyKnown, Full };
inline constexpr unsigned maximumMerchantPurchase = 99;
struct InventoryEntryView {
    unsigned slot=0,item=0,quantity=0;
    bool empty() const {return item==0;}
};
struct InventoryEntryReference {
    unsigned slot=0;
    uint64_t generation=0;
    bool operator==(const InventoryEntryReference& other) const {return slot==other.slot&&generation==other.generation;}
};
struct WorldTreasure {
    unsigned cell = 0;
    std::optional<std::pair<int, int>> position;
    bool collected = false;
    Reward reward;
};
struct KeyItemView {
    unsigned position=0,id=0;
    bool empty() const {return id==0;}
};
class Inventory {
public:
    const std::map<unsigned,ItemDefinition>& items() const;
    const ItemDefinition* itemDefinition(unsigned item) const;
    explicit Inventory(const Content& content);
    bool add(unsigned item);
    bool addKey(unsigned key);
    void reset();
    unsigned quantity(unsigned item) const;
    std::vector<InventoryEntryView> entries() const;
    InventoryEntryView entryAt(unsigned slot) const;
    std::optional<InventoryEntryView> entry(InventoryEntryReference reference) const;
    InventoryEntryReference referenceAt(unsigned slot) const;
    bool exchange(InventoryEntryReference first,InventoryEntryReference second);
    bool consume(unsigned slot);
    bool sort();
    void discard(unsigned slot);
    unsigned buyCapacity(unsigned item) const;
    unsigned sellCapacity(InventoryEntryReference entry) const;
    InventoryResult removeForSale(InventoryEntryReference entry,unsigned quantity);
    // Replaces one unit of a bag entry with another defined item. A single-unit
    // stack is swapped in place, so a full bag still has room. Failure changes nothing.
    InventoryResult swapEntry(InventoryEntryReference entry, unsigned product, GoldTransfer goldChange,
                              GoldBalance& gold);
    // Costs are removed before checking room for products. Failure changes nothing.
    InventoryResult transact(const std::vector<ItemAmount>& costs, const std::vector<ItemAmount>& products,
                             GoldTransfer goldChange, GoldBalance& gold);
    std::optional<ItemReservation> reserve(unsigned slot);
    void release(ItemReservation reservation);
    void spend(ItemReservation reservation);
    bool eligible(unsigned actor, EquipmentSlot slot, unsigned item) const;
    bool canLearn(unsigned actor,unsigned tactic) const;
    LearnTacticResult learnTactic(Character& recipient, unsigned tactic) const;
    const ItemUseEffect* useEffect(unsigned item) const;
    const FieldTacticEffect* fieldTactic(unsigned skill) const;
    std::vector<WorldTreasure> worldTreasures(unsigned map) const;
    std::vector<KeyItemView> keyItems() const;
    bool collectWorldTreasure(unsigned map,unsigned cell);
    std::vector<std::optional<InventoryEntryView>> equipmentChoices(const Character& character,
                                                                    EquipmentSlot slot) const;
    bool changeEquipment(Character& character, EquipmentSlot slot,
                         std::optional<InventoryEntryReference> replacement);
    bool use(unsigned slot,const std::vector<Character*>& targets);
    bool use(unsigned bagSlot,Character& character);
    bool useTactic(Character& caster,unsigned skill,const std::vector<Character*>& targets);
    Json snapshot() const;
    void restore(const Json& json);
    // A new playthrough replays every treasure; only the bag and key items
    // carry over, so the world collection state is restored empty.
    void restoreCarry(const Json& carried);

private:
    friend class Economy;
    friend class VictoryLootPlan;
    friend class WorldSession;
    friend class PartyRoster;
    bool canUnequip(const Character& character, EquipmentSlot slot) const;
    void commitCandidate(const Inventory& candidate) noexcept;
    uint64_t bagGeneration=0;
    std::array<ItemStack,254> bag{};
    std::array<uint8_t,36> keys{};
    std::set<std::string> collected;
    std::map<uint64_t,unsigned> reservations;
    uint64_t nextReservation=1;
    friend struct InventoryCatalog;
    std::shared_ptr<const InventoryCatalog> catalog;
};
}
