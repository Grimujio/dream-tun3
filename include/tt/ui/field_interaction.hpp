#pragma once
#include "tt/audio/requests.hpp"
#include "tt/ui/field_state.hpp"
#include "tt/core/input.hpp"
#include <optional>
#include <string>
#include <vector>

namespace tt {
class FieldAudioContext {
public:
    virtual ~FieldAudioContext() = default;
    virtual void playFieldSound(SoundSignal sound) = 0;
};

class MenuInteractionContext {
public:
    virtual ~MenuInteractionContext() = default;
    virtual const Character* formalCharacter(size_t seat) const = 0;
    virtual const Character* formalBarracksCharacter(size_t slot) const = 0;
    virtual const PartyRoster& party() const = 0;
    virtual std::vector<InventoryEntryView> bagEntries() const = 0;
    virtual std::vector<InventoryEntryView> filteredBagEntries(ItemFilter filter) const = 0;
    virtual std::vector<KeyItemView> keyItems() const = 0;
    virtual InventoryEntryView bagEntry(unsigned slot) const = 0;
    virtual bool canUseBagItem(unsigned slot) const = 0;
    virtual bool sortBag() = 0;
    virtual void discardBagEntry(unsigned slot) = 0;
    virtual bool exchangeBagEntries(unsigned first, unsigned second) = 0;
    virtual bool useBagItem(unsigned slot, size_t recipient) = 0;
    virtual std::vector<std::optional<InventoryEntryView>> equipmentOptions(CharacterId actor,
                                                                            EquipmentSlot slot) const = 0;
    virtual bool equipFromBag(CharacterId actor, EquipmentSlot slot,
                              const std::optional<InventoryEntryView>& choice) = 0;
    virtual size_t characterTraitCount(CharacterId id) const = 0;
    virtual unsigned battleDisplayMode() const = 0;
    virtual void chooseBattleDisplayMode(unsigned mode) = 0;
    virtual void exchangePartySlots(size_t first, size_t second) = 0;
    virtual void exchangeBarracksSlots(size_t first, size_t second) = 0;
    virtual bool movePartyToBarracks(size_t partySeat) = 0;
    virtual bool moveBarracksToParty(size_t barracksSeat) = 0;
    virtual void togglePartyRank(size_t seat) = 0;
    virtual bool canPrepareFieldTactic(CharacterId actor, unsigned skill) const = 0;
    virtual bool useFieldTactic(CharacterId actor, unsigned row, size_t recipient) = 0;
    virtual void moveTactic(CharacterId actor, unsigned first, unsigned second) = 0;
    virtual void forgetTactic(CharacterId actor, unsigned row) = 0;
    virtual TacticTransferResult transferTactic(CharacterId actor, unsigned row, CharacterId target) = 0;
    virtual unsigned characterSprite(CharacterId id) const = 0;
};

class ShopInteractionContext {
public:
    virtual ~ShopInteractionContext() = default;
    virtual const std::vector<unsigned>& merchantStock(const std::string& shelfId) const = 0;
    virtual std::optional<GoldBalance> merchantPrice(unsigned item, bool selling) const = 0;
    virtual unsigned merchantPurchaseCapacity(unsigned item, bool checkFunds) const = 0;
    virtual unsigned merchantSaleCapacity(InventoryEntryReference entry) const = 0;
    virtual InventoryEntryReference merchantSaleEntry(unsigned slot) const = 0;
    virtual InventoryResult buyFromMerchant(const std::string& shelfId, unsigned item, unsigned quantity) = 0;
    virtual InventoryResult sellToMerchant(InventoryEntryReference entry, unsigned quantity) = 0;
    virtual std::vector<unsigned> craftingMaterials(unsigned first = 0) const = 0;
    virtual unsigned craftingMaterialQuantity(unsigned item, unsigned other = 0) const = 0;
    virtual InventoryResult craftAtMerchant(unsigned first, unsigned second) = 0;
    // Silver tier flow.
    virtual bool upgradeable(unsigned item) const = 0;
    virtual std::vector<unsigned> idleUpgrades(const EquipmentUpgradeTarget& target) const = 0;
    virtual std::optional<UpgradeQuote> upgradeQuote(const EquipmentUpgradeTarget& target, unsigned donor = 0,
                                                     unsigned destTier = 0) const = 0;
    virtual unsigned coveredUpgradeTier(const EquipmentUpgradeTarget& target, unsigned donor) const = 0;
    virtual InventoryResult upgradeEquipment(const EquipmentUpgradeTarget& target) = 0;
    virtual InventoryResult inheritUpgrade(const EquipmentUpgradeTarget& target, unsigned donor, unsigned destTier) = 0;
};

class TreasureInteractionContext {
public:
    virtual ~TreasureInteractionContext() = default;
    virtual CharacterId rewardRecipient(size_t seat, bool fromBackup) const = 0;
    virtual unsigned characterSprite(CharacterId id) const = 0;
    virtual RewardClaimResult claimReward(const Reward& reward, CharacterId recipient, bool collectTreasure) = 0;
};

class FieldInteraction {
public:
    FieldInteraction(FieldAudioContext& audio, MenuInteractionContext& menu, ShopInteractionContext& shop,
                     TreasureInteractionContext& treasure)
        : audio(audio), menuWorld(menu), shopWorld(shop), treasureWorld(treasure) {}
    void reset();
    void openMenu();
    void openLoadRecords();
    void openRecords(RecordAction action);
    void setRecordPreviews(std::array<RecordPreview,3> previews);
    std::array<uint32_t, PartyRoster::recordPreviewCapacity> previewSprites(const RecordPreview& record) const;
    void openShop(const std::string& shelfId);
    const std::vector<unsigned>& merchantShelf() const;
    void openTreasure(const Reward& reward,bool fromBackup=false,bool collectWorldTreasure=true);
    void step(const InputFrame& input);
    bool active() const {return request.kind!=WorldInteractionKind::None;}
    const WorldInteraction& current() const {return request;}
    const MenuState& menuState() const {return menu;}
    unsigned equipmentCandidateCount(unsigned field) const;
    unsigned equipmentCandidateItem(unsigned field,unsigned row) const;
    const ShopState& shopState() const {return shop;}
    std::vector<unsigned> shopRows() const;
    unsigned shopItem() const;
    GoldBalance shopPrice() const;
    // Upgrade candidates: worn equipment in formation order, then the bag.
    std::vector<EquipmentUpgradeTarget> upgradeTargets() const;
    const TreasureState& treasureState() const {return treasure;}
    unsigned treasureSprite(unsigned slot) const;
    std::optional<RecordRequest> takeRecordRequest();
    void recordFeedback(std::string notice){menu.notice=std::move(notice);}
    Json observe() const;
private:
    FieldAudioContext& audio;
    MenuInteractionContext& menuWorld;
    ShopInteractionContext& shopWorld;
    TreasureInteractionContext& treasureWorld;
    WorldInteraction request;
    MenuState menu;
    ShopState shop;
    const std::vector<unsigned>* shelf=nullptr;
    TreasureState treasure;
    void close();
    void menuStep(InputActions pressed);
    void shopStep(const InputFrame& input);
    void craftStep(InputActions pressed);
    void upgradeStep(InputActions pressed);
    void treasureStep(InputActions pressed);
    CharacterId treasureCharacter(size_t seat) const;
    unsigned shopCapacity() const;
};
}
