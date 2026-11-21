#pragma once
#include "tt/original_combat.hpp"
#include "tt/core/content.hpp"
#include <memory>
#include <map>
#include <string>

namespace tt {
struct ItemStack {uint16_t id=0;uint8_t quantity=0;};
struct ItemAmount {unsigned item=0,quantity=0;};
struct ItemUseEffect {
    enum class Kind {Restore,IncreaseMaximum};
    Kind kind=Kind::Restore;
    unsigned hp=0,mp=0,maxHp=0,maxMp=0;
    bool allTargets=false;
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
    unsigned id=0,amount=0;
};
Reward decodeReward(const Json& value);
struct ItemDefinition {
    unsigned id=0,type=0,price=0;
    bool sellable=false,purchasable=false;
    ItemUseEffect use;
};
struct LootLine {ItemAmount item;bool received=false;};
enum class InventoryResult {Success,InvalidItem,InvalidQuantity,MissingItems,InsufficientGold,GoldLimit,Full,Reserved};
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
    unsigned cell=0,x=0,y=0;
    bool hasPosition=false,collected=false;
    Reward reward;
};
struct KeyItemView {
    unsigned position=0,id=0;
    bool empty() const {return id==0;}
};
class OriginalInventory {
public:
    Json definitions;
    const std::map<unsigned,ItemDefinition>& items() const {return *itemDefinitions;}
    explicit OriginalInventory(const Content& content);
    OriginalInventory(const Content& content,const OriginalCharacterCatalog& catalog);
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
    // Costs are removed before checking room for products. Failure changes nothing.
    InventoryResult transact(const std::vector<ItemAmount>& costs,const std::vector<ItemAmount>& products,int64_t goldChange,uint32_t& gold);
    std::optional<ItemReservation> reserve(unsigned slot);
    void release(ItemReservation reservation);
    void spend(ItemReservation reservation);
    bool eligible(unsigned actor,unsigned field,unsigned item) const;
    unsigned equipmentActor(unsigned characterId) const;
    bool canLearn(unsigned actor,unsigned tactic) const;
    const ItemUseEffect* useEffect(unsigned item) const;
    const FieldTacticEffect* fieldTactic(unsigned skill) const;
    std::vector<WorldTreasure> worldTreasures(unsigned map) const;
    std::vector<KeyItemView> keyItems() const;
    bool collectWorldTreasure(unsigned map,unsigned cell);
    std::vector<std::optional<InventoryEntryView>> equipmentChoices(const OriginalCharacter& character,unsigned field) const;
    bool changeEquipment(OriginalCharacter& character,unsigned field,std::optional<InventoryEntryReference> replacement);
    bool use(unsigned slot,const std::vector<OriginalCharacter*>& targets);
    bool use(unsigned bagSlot,OriginalCharacter& character);
    bool useTactic(OriginalCharacter& caster,unsigned skill,const std::vector<OriginalCharacter*>& targets);
    Json snapshot() const;
    void restore(const Json& json);
private:
    friend class Economy;
    friend class VictoryLootPlan;
    friend class WorldSession;
    bool canUnequip(const OriginalCharacter& character,unsigned field) const;
    void commitCandidate(const OriginalInventory& candidate) noexcept;
    uint64_t bagGeneration=0;
    std::array<ItemStack,254> bag{};
    std::array<uint8_t,36> keys{};
    std::array<uint32_t,43> collected{};
    std::map<uint64_t,unsigned> reservations;
    uint64_t nextReservation=1;
    std::shared_ptr<const OriginalCharacterCatalog> characters;
    std::shared_ptr<const std::map<unsigned,ItemDefinition>> itemDefinitions;
    std::shared_ptr<const std::map<unsigned,FieldTacticEffect>> fieldTactics;
};
}
