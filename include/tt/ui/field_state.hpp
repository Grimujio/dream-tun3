#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/inventory/economy.hpp"
#include "tt/inventory/inventory.hpp"
#include <optional>

namespace tt {
enum class WorldInteractionKind {None,Menu,Shop,Treasure,TacticRecipient};
struct WorldInteraction {WorldInteractionKind kind=WorldInteractionKind::None;Reward reward;};
enum class MenuPage : unsigned {
    Root,
    Status,
    Items,
    Equipment,
    Tactics,
    Formation,
    Barracks,
    Reserve,
    Display,
    Records,
    LoadRecords
};
inline bool isRecordPage(MenuPage page){return page==MenuPage::Records||page==MenuPage::LoadRecords;}
enum class MenuStage : unsigned { Overview, Filter, List, Recipient, Confirm, Transfer };
enum class ItemFilter : unsigned { All, Consumable, Weapon, Armor, Key, Count };
enum class ShopStage : unsigned {
    Action,
    ForgeChoice,
    Items,
    Quantity,
    CraftConfirm,
    CraftNotice,
    CraftSecond,
    // Silver tier flow: candidate list, the two ways to pay, their confirmations and the receipt.
    UpgradeList,
    UpgradeMenu,
    UpgradeDirect,
    UpgradeInherit,
    UpgradeOverflow,
    UpgradeNotice
};
enum class TreasureStage {Notice,Recipient};
enum class TacticTransferResult {Moved,Unavailable,Full,Ineligible,AlreadyKnown};
enum class RecordAction {Save,Load};
struct RecordRequest {RecordAction action;unsigned slot=0;};
struct RecordPreview {
    bool valid = false;
    unsigned playthrough = 1;
    uint32_t frames = 0;
    std::array<CharacterId, PartyRoster::recordPreviewCapacity> party{};
};
inline RecordPreview recordPreview(uint32_t frames, unsigned playthrough, const PartyFormation& formation) {
    RecordPreview result;
    result.valid = true;
    result.playthrough = playthrough;
    result.frames = frames;
    for(size_t slot = 0; slot < result.party.size() && slot < formation.size(); ++slot)
        result.party[slot] = formation[slot];
    return result;
}
struct MenuState {
    MenuPage page=MenuPage::Root,nextPage=MenuPage::Root;
    MenuStage stage=MenuStage::Overview;
    ItemFilter itemFilter = ItemFilter::All;
    unsigned row=0,actor=0,field=0,recipient=0,action=0,first=0,rootRow=0,prompt=0;
    std::optional<unsigned> armed, partyFrom;
    bool choosingActor=false,recordPreviewsLoaded=false;
    std::array<RecordPreview,3> recordPreviews{};
    std::optional<RecordRequest> recordRequest;
    std::string notice;
};
struct ShopState {
    ShopStage stage=ShopStage::Action;
    bool sell=false;
    bool forge=false;
    bool upgrade = false;
    unsigned firstMaterial=0,secondMaterial=0,secondRow=0,secondFirst=0,operation=0;
    // Upgrade flow: which idle donor and which destination tier are selected.
    unsigned donorRow = 0, upgradeTier = 0;
    std::string shelfId;
    std::optional<InventoryEntryReference> saleEntry;
    unsigned row=0,quantity=0,first=0,repeat=0;
    std::string notice;
};
struct TreasureState {
    TreasureStage stage=TreasureStage::Notice;
    Reward reward;unsigned recipient=0;
    bool fromBackup=false;
    bool collectWorldTreasure=true;
    std::string notice;
};
}
