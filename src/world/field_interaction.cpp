#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void WorldSession::openFieldMenu(){
    interactions.openMenu();
    flow=Flow::Interaction;
    effects.palette().suspend();
}

void WorldSession::openLoadRecords(){
    interactions.openLoadRecords();
    flow=Flow::Interaction;
    effects.palette().suspend();
}

void WorldSession::openRecords(RecordAction action){
    interactions.openRecords(action);
    flow=Flow::Interaction;
    effects.palette().suspend();
}

void WorldSession::openMerchant(const std::string& shelfId){
    interactions.openShop(shelfId);
    flow=Flow::Interaction;
    storyRuntime.ready = false;
}

void WorldSession::presentReward(const Reward& reward,bool fromBackup,bool collectTreasure){
    storyRuntime.ready = false;
    interactions.openTreasure(reward,fromBackup,collectTreasure);
    flow=Flow::Interaction;
}

void WorldSession::stepFieldInteraction(const InputFrame& input){
    const auto kind=interactions.current().kind;
    if(kind==WorldInteractionKind::Treasure||kind==WorldInteractionKind::TacticRecipient)
        stepFieldPresentation(InputActions{});
    interactions.step(input);
    if(interactions.active())return;
    flow=Flow::Field;
    switch(kind){
    case WorldInteractionKind::Menu: effects.palette().resume(); break;
    case WorldInteractionKind::Shop:
    case WorldInteractionKind::Treasure:
    case WorldInteractionKind::TacticRecipient: storyRuntime.ready = true; break;
    case WorldInteractionKind::None:break;
    }
}

void WorldSession::chooseBattleDisplayMode(unsigned mode){
    if(mode>1)throw std::logic_error("Unknown battle display mode");
    battleDisplay=mode;
}

void WorldSession::playFieldSound(SoundSignal sound) { requestAudio(content.soundCommand(sound)); }

unsigned WorldSession::characterSprite(CharacterId id) const {
    return id?rules.characterCatalog().at(id).worldActorId:0;
}

CharacterId WorldSession::rewardRecipient(size_t seat,bool fromBackup) const {
    return fromBackup?rememberedFormation.at(seat):roster.snapshot().formation.at(seat);
}

bool WorldSession::canUseBagItem(unsigned slot) const {
    return inventory.useEffect(inventory.entryAt(slot).item)!=nullptr;
}

std::vector<InventoryEntryView> WorldSession::filteredBagEntries(ItemFilter filter) const {
    auto entries = inventory.entries();
    if(filter == ItemFilter::All) return entries;
    if(filter == ItemFilter::Key) return {};
    std::vector<InventoryEntryView> filtered;
    for(const auto& entry : entries) {
        if(entry.empty()) continue;
        const auto* def = inventory.itemDefinition(entry.item);
        if(!def) continue;
        bool match = false;
        switch(filter) {
        case ItemFilter::Consumable: match = def->type == ItemType::Medicine || def->type == ItemType::Tool; break;
        case ItemFilter::Weapon: match = def->isWeapon(); break;
        case ItemFilter::Armor:
            match = def->type == ItemType::Shield || def->type == ItemType::Helmet || def->type == ItemType::Armor ||
                    def->type == ItemType::Accessory;
            break;
        default: break;
        }
        if(match) filtered.push_back(entry);
    }
    return filtered;
}

bool WorldSession::exchangeBagEntries(unsigned first,unsigned second){
    return inventory.exchange(inventory.referenceAt(first),inventory.referenceAt(second));
}

bool WorldSession::useBagItem(unsigned slot,size_t seat){
    const auto effect=inventory.useEffect(inventory.entryAt(slot).item);
    if(!effect)return false;
    auto party=roster.snapshot();
    std::vector<Character*> recipients;
    if(effect->allTargets){
        for(const auto id : activePartyMembers()) recipients.push_back(&party.records.at(id));
    }else if(const auto* member=formalCharacter(seat)){
        recipients.push_back(&party.records.at(member->id));
    }
    auto stock=inventory;
    if(!stock.use(slot,recipients))return false;
    roster.restore(std::move(party));
    inventory.commitCandidate(stock);
    return true;
}

bool WorldSession::canPrepareFieldTactic(CharacterId actor,unsigned skill) const {
    const auto effect=inventory.fieldTactic(skill);
    const auto mp=roster.character(actor).mp;
    return effect && effect->mpCost <= mp;
}

bool WorldSession::useFieldTactic(CharacterId actor,unsigned row,size_t seat){
    if(!roster.inParty(actor))return false;
    auto party=roster.snapshot();
    auto& caster=party.records.at(actor);
    const auto skill=caster.tactics.at(row);
    const auto effect=inventory.fieldTactic(skill);
    if(!effect)return false;
    std::vector<Character*> recipients;
    if(effect->allTargets){
        for(const auto id : roster.activeMembers()) recipients.push_back(&party.records.at(id));
    }else if(const auto* member=formalCharacter(seat)){
        recipients.push_back(&party.records.at(member->id));
    }
    if(!inventory.useTactic(caster,skill,recipients))return false;
    roster.restore(std::move(party));
    return true;
}

void WorldSession::moveTactic(CharacterId actor,unsigned first,unsigned second){
    auto member=roster.character(actor);
    std::swap(member.tactics.at(first),member.tactics.at(second));
    roster.replaceRecord(actor,member);
}

void WorldSession::forgetTactic(CharacterId actor,unsigned row){
    auto member=roster.character(actor);
    member.tactics.at(row)=0;
    roster.replaceRecord(actor,member);
}

TacticTransferResult WorldSession::transferTactic(CharacterId actor,unsigned row,CharacterId target){
    if(actor==target||!roster.inParty(actor)||!roster.inParty(target))return TacticTransferResult::Unavailable;
    auto party=roster.snapshot();
    auto& source=party.records.at(actor).tactics.at(row);
    switch(inventory.learnTactic(party.records.at(target), source)) {
    case LearnTacticResult::Ineligible: return TacticTransferResult::Ineligible;
    case LearnTacticResult::AlreadyKnown: return TacticTransferResult::AlreadyKnown;
    case LearnTacticResult::Full: return TacticTransferResult::Full;
    case LearnTacticResult::Learned:
        source = 0;
        roster.restore(std::move(party));
        return TacticTransferResult::Moved;
    }
    throw std::logic_error("Unknown tactic learning result");
}

std::vector<std::optional<InventoryEntryView>> WorldSession::equipmentOptions(CharacterId actor,
                                                                              EquipmentSlot slot) const {
    return inventory.equipmentChoices(roster.character(actor), slot);
}

bool WorldSession::equipFromBag(CharacterId actor, EquipmentSlot slot,
                                const std::optional<InventoryEntryView>& choice) {
    std::optional<InventoryEntryReference> reference;
    if(choice)reference=inventory.referenceAt(choice->slot);
    return changeEquipment(actor, slot, reference);
}

const std::vector<unsigned>& WorldSession::merchantStock(const std::string& shelfId) const {
    return economy.shopShelf(shelfId);
}

std::optional<GoldBalance> WorldSession::merchantPrice(unsigned item, bool selling) const {
    const auto* definition=inventory.itemDefinition(item);
    if(!definition)return {};
    return selling ? definition->sellPrice : std::optional<GoldBalance>(definition->price);
}

unsigned WorldSession::merchantPurchaseCapacity(unsigned item,bool checkFunds) const {
    const auto capacity = std::min(maximumMerchantPurchase, inventory.buyCapacity(item));
    const auto price=merchantPrice(item,false).value_or(0);
    return checkFunds && price ? unsigned(std::min<uint64_t>(capacity, gold / price)) : capacity;
}

unsigned WorldSession::merchantSaleCapacity(InventoryEntryReference entry) const {
    return inventory.sellCapacity(entry);
}

std::vector<unsigned> WorldSession::craftingMaterials(unsigned first) const {
    return economy.selectableMaterials(inventory,&roster,first);
}

unsigned WorldSession::craftingMaterialQuantity(unsigned item,unsigned other) const {
    return economy.materialQuantity(item,inventory,&roster,other);
}
bool WorldSession::upgradeable(unsigned item) const {
    const auto* definition = inventory.itemDefinition(item);
    return definition && definition->isUpgradeable();
}
std::vector<unsigned> WorldSession::idleUpgrades(const EquipmentUpgradeTarget& target) const {
    return economy.idleUpgrades(inventory, target, &roster);
}
std::optional<UpgradeQuote> WorldSession::upgradeQuote(const EquipmentUpgradeTarget& target, unsigned donor,
                                                       unsigned destTier) const {
    return economy.quoteUpgrade(target, inventory, &roster, donor, destTier);
}
unsigned WorldSession::coveredUpgradeTier(const EquipmentUpgradeTarget& target, unsigned donor) const {
    return economy.coveredTier(target, inventory, &roster, donor);
}
unsigned WorldSession::formalSprite(size_t slot) const {
    const auto id=roster.snapshot().formation.at(slot);return id?rules.characterCatalog().at(id).worldActorId:0;
}
const Character* WorldSession::formalCharacter(size_t seat) const {
    const auto id=roster.snapshot().formation.at(seat);
    if(!id)return nullptr;
    const auto found=roster.snapshot().records.find(id);
    return found==roster.snapshot().records.end()?nullptr:&found->second;
}
const Character* WorldSession::formalBarracksCharacter(size_t slot) const {
    const auto id = roster.snapshot().barracks.at(slot);
    if(!id) return nullptr;
    const auto found = roster.snapshot().records.find(id);
    return found == roster.snapshot().records.end() ? nullptr : &found->second;
}
bool WorldSession::formalRear(size_t seat) const {
    const auto id=roster.snapshot().formation.at(seat);
    return id&&roster.isRear(id);
}

}
