#include "tt/inventory/economy.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/characters/party_roster.hpp"
#include <algorithm>
#include <stdexcept>
#include <limits>

namespace tt {
namespace {
ItemAmount amount(const Json& value){
    return {unsigned(json_checks::bounded(value.at("item"),65535)),unsigned(json_checks::bounded(value.at("quantity"),254*99))};
}
std::vector<uint32_t> labelGlyphs(const Json& row) {
    if(!row.is_array()) throw std::runtime_error("Invalid shop label");
    std::vector<uint32_t> result;
    result.reserve(row.size());
    for(const auto& glyph : row) result.push_back(unsigned(json_checks::bounded(glyph, 0x10FFFF)));
    return result;
}
void decodeLabels(const Json& source, ShopLabels& labels) {
    if(!source.is_object()) throw std::runtime_error("Invalid shop labels");
    const auto read = [&](const char* key) {
        const auto entry = source.find(key);
        if(entry == source.end()) throw std::runtime_error(std::string("Missing shop label: ") + key);
        return labelGlyphs(*entry);
    };
    labels.forge = read("forge");
    labels.cost = read("cost");
    labels.materialOne = read("material_one");
    labels.materialTwo = read("material_two");
    labels.result = read("result");
    labels.attack = read("attack");
    labels.defense = read("defense");
    labels.intelligence = read("intelligence");
    labels.speed = read("speed");
    labels.execute = read("execute");
    labels.cancel = read("cancel");
    labels.craftHint = read("craft_hint");
    labels.confirm = read("confirm");
    labels.success = read("success");
    labels.missing = read("missing");
    labels.poor = read("poor");
    labels.full = read("full");
    labels.invalid = read("invalid");
}
// A resolved tier target: every price and stat comes from its authored +0 row.
struct UpgradePlan {
    unsigned item = 0, baseId = 0, tier = 0;
    UpgradeSlot slot = UpgradeSlot::None;
    EquipmentUpgradeStats stats;
    GoldBalance price = 0;
    uint64_t cost(unsigned destTier) const { return rangeCost(slot, price, stats, tier, destTier); }
};
bool resolveUpgradeItem(unsigned item, const Inventory& inventory, UpgradePlan& plan) {
    const auto* definition = inventory.itemDefinition(item);
    if(!definition || !definition->isUpgradeable()) return false;
    plan.item = item;
    plan.baseId = equipmentBaseId(item);
    plan.tier = equipmentTier(item);
    plan.slot = definition->upgradeSlot();
    const auto* base = inventory.itemDefinition(plan.baseId);
    if(!base || !base->isUpgradeable()) return false;
    plan.stats = { base->attack, base->defense, base->magicDefense, base->maxHp, base->intelligence };
    plan.price = base->price;
    return true;
}
InventoryResult resolveUpgradeTarget(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                                     const PartyRoster* party, UpgradePlan& plan) {
    unsigned item = 0;
    if(target.bagEntry) {
        const auto selected = inventory.entry(*target.bagEntry);
        if(!selected || !selected->item) return InventoryResult::MissingItems;
        item = selected->item;
    } else if(target.wearer) {
        const auto index = equipmentSlotIndex(target.slot);
        if(!party || index > size_t(EquipmentSlot::Armor) || !party->inParty(target.wearer))
            return InventoryResult::MissingItems;
        item = party->character(target.wearer).equipment[index];
        if(!item) return InventoryResult::MissingItems;
    } else {
        return InventoryResult::InvalidItem;
    }
    return resolveUpgradeItem(item, inventory, plan) ? InventoryResult::Success : InventoryResult::InvalidItem;
}
bool isTieredEquipment(const Inventory& inventory, unsigned item) {
    const auto* definition = inventory.itemDefinition(item);
    return definition && definition->isUpgradeable() && equipmentTier(item) > 0;
}
uint64_t highestPartyLevel(const PartyRoster* party) {
    if(!party) return 0;
    uint64_t highest = 0;
    for(const auto id : party->snapshot().formation)
        if(id) highest = std::max<uint64_t>(highest, party->character(id).level);
    for(const auto id : party->snapshot().barracks)
        if(id) highest = std::max<uint64_t>(highest, party->character(id).level);
    return highest;
}
unsigned unlockedUpgradeTier(const UpgradePlan& plan, const PartyRoster* party) {
    if(!party) return kMaxEquipmentTier;
    const auto level = highestPartyLevel(party);
    unsigned tier = 0;
    while(tier < kMaxEquipmentTier && level >= upgradeRequiredLevel(plan.slot, plan.stats, tier + 1)) ++tier;
    return tier;
}
}
// The economy belongs to the inventory layer, so the content layer only
// declares the accessor and the decoded instance is owned here.
const Economy& Content::economy() const {
    std::lock_guard<std::mutex> lock(*catalogMutex);
    if(!economyCache)economyCache=std::make_shared<const Economy>(*this);
    return *economyCache;
}
Economy::Economy(const Content& content){
    const ResourceBundle resources(content);
    const auto& data = resources.json("economy.json");
    if(data.at("schema") != 2) throw std::runtime_error("Invalid economy schema");
    decodeLabels(data.at("labels"), text);
    forgeFailure = amount(data.at("forge_failure"));
    const auto& shops = resources.json("shops.json");
    if(shops.at("schema")!=1)throw std::runtime_error("Invalid shops schema");
    shopShelves=shops.at("shops").get<decltype(shopShelves)>();
    std::set<std::string> recipeIds;
    std::set<std::pair<unsigned, unsigned>> materialPairs;
    for(const auto& row:data.at("recipes")){
        CraftRecipe recipe;
        recipe.id = row.at("id");
        if(recipe.id.empty() || !recipeIds.insert(recipe.id).second)
            throw std::runtime_error("Invalid or duplicate crafting recipe ID: " + recipe.id);
        recipe.product = amount(row.at("product"));
        recipe.gold = json_checks::bounded(row.at("gold"), UINT64_MAX);
        const auto& materials = row.at("materials");
        if(!materials.is_array() || materials.size() != 2)
            throw std::runtime_error(recipe.id + ": expected exactly two material entries");
        for(const auto& material : materials) {
            const auto entry = amount(material);
            if(!entry.item || entry.quantity != 1)
                throw std::runtime_error(recipe.id + ": each material entry requires one defined item");
            recipe.materials.push_back(entry);
        }
        const auto [first, second] = std::minmax(recipe.materials[0].item, recipe.materials[1].item);
        if(!materialPairs.emplace(first, second).second)
            throw std::runtime_error(recipe.id + ": duplicate unordered material pair");
        recipe.equippedMaterial=row.value("equipped_material",0u);
        if(recipe.equippedMaterial)equippedMaterials.insert(recipe.equippedMaterial);
        crafting.push_back(std::move(recipe));
    }
    // Drops and first-win rewards belong to the enemy that yields them.
    const auto& enemies = resources.json("enemies.json");
    std::set<unsigned> identities;
    for(const auto& enemy:enemies.at("enemies")){
        const auto identity = unsigned(json_checks::positive(enemy.at("id"), UINT16_MAX));
        if(!identities.insert(identity).second) throw std::runtime_error("Duplicate enemy reward ID");
        for(const auto& entry:enemy.value("drops",Json::array()))
            drops[identity].push_back({amount(entry),entry.at("chance")});
        if(enemy.contains("first_win"))firstWinRewards.emplace(identity,amount(enemy.at("first_win")));
    }
}
const std::vector<unsigned>& Economy::shopShelf(const std::string& id) const {
    const auto shelf=shopShelves.find(id);
    if(shelf==shopShelves.end())throw std::runtime_error("Unknown shop shelf: "+id);
    return shelf->second;
}
const CraftRecipe* Economy::recipeForPair(unsigned first,unsigned second) const {
    for(const auto& recipe : crafting)
        if(((recipe.materials[0].item == first && recipe.materials[1].item == second) ||
            (recipe.materials[0].item == second && recipe.materials[1].item == first)))
            return &recipe;
    return nullptr;
}
std::vector<unsigned> Economy::selectableMaterials(const Inventory& inventory,const PartyRoster* party,unsigned first) const {
    std::vector<unsigned> items;
    const bool firstEquipped=first&&inventory.quantity(first)==0;
    auto include = [&](unsigned item) {
        // Tiered equipment is a finished product: forging must never consume it.
        if(isTieredEquipment(inventory, item)) return;
        if(item==first&&materialQuantity(item,inventory,party,first)<2)return;
        if(firstEquipped){
            const auto* recipe=recipeForPair(first,item);
            if(!recipe||recipe->equippedMaterial!=first)return;
        }
        if(std::find(items.begin(),items.end(),item)==items.end())items.push_back(item);
    };
    for(const auto& entry:inventory.entries())if(!entry.empty())include(entry.item);
    if(party)for(unsigned item:equippedMaterials)
        if(materialQuantity(item,inventory,party,first))include(item);
    return items;
}
InventoryResult Economy::craftPair(unsigned first, unsigned second, Inventory& inventory, GoldBalance& gold,
                                   PartyRoster* party) const {
    if(!first||!second)return InventoryResult::InvalidItem;
    if(const auto* recipe=recipeForPair(first,second))return craft(recipe->id,inventory,gold,party);
    if(isTieredEquipment(inventory, first) || isTieredEquipment(inventory, second)) return InventoryResult::InvalidItem;
    if(!inventory.quantity(first)||!inventory.quantity(second))return InventoryResult::MissingItems;
    return inventory.transact({ { first, 1 }, { second, 1 } }, { forgeFailure }, {}, gold);
}
// Both tier transactions run on a bag candidate and commit only on success.
InventoryResult Economy::settleUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem, bool inherit,
                                       unsigned destTier, Inventory& inventory, GoldBalance& gold, PartyRoster* party) {
    if(!inventory.reservations.empty()) return InventoryResult::Reserved;
    UpgradePlan plan;
    if(const auto result = resolveUpgradeTarget(target, inventory, party, plan); result != InventoryResult::Success)
        return result;
    const unsigned tierCap = unlockedUpgradeTier(plan, party);
    if(plan.tier >= tierCap) return InventoryResult::InvalidQuantity;
    if(!destTier) destTier = plan.tier + 1;
    if(destTier <= plan.tier || destTier > tierCap) return InventoryResult::InvalidQuantity;
    uint64_t credit = 0;
    if(inherit) {
        UpgradePlan donor;
        if(!resolveUpgradeItem(donorItem, inventory, donor) || !donor.tier) return InventoryResult::InvalidItem;
        // High-to-low iron rule: inheritance only feeds a lower-tier target up to the donor's tier.
        if(plan.tier >= donor.tier || destTier > donor.tier) return InventoryResult::InvalidQuantity;
        if(inventory.quantity(donorItem) < 1) return InventoryResult::MissingItems;
        credit = inheritanceCredit(donor.slot, donor.price, donor.stats, donor.tier);
    }
    const auto net = netGold(plan.cost(destTier), credit);
    if(net > gold) return InventoryResult::InsufficientGold;
    const auto upgraded = upgradedEquipmentId(plan.baseId, destTier);
    auto candidate = inventory;
    auto cash = gold;
    if(inherit) {
        // High-to-low guarantees donorItem != plan.item, so consuming the donor
        // first never touches the target slot and avoids colliding when upgraded == donorItem.
        const auto result = candidate.transact({ { donorItem, 1 } }, {}, {}, cash);
        if(result != InventoryResult::Success) return result;
    }
    std::optional<PartyRoster> nextParty;
    if(target.bagEntry) {
        const auto result =
            candidate.swapEntry(candidate.referenceAt(target.bagEntry->slot), upgraded, GoldTransfer::debit(net), cash);
        if(result != InventoryResult::Success) return result;
    } else {
        nextParty = *party;
        if(!nextParty->replaceEquippedItem(target.wearer, target.slot, upgraded)) return InventoryResult::InvalidItem;
        const auto result = candidate.transact({}, {}, GoldTransfer::debit(net), cash);
        if(result != InventoryResult::Success) return result;
    }
    if(nextParty) *party = std::move(*nextParty);
    inventory.commitCandidate(candidate);
    gold = cash;
    return InventoryResult::Success;
}
InventoryResult Economy::upgradeEquipment(const EquipmentUpgradeTarget& target, Inventory& inventory, GoldBalance& gold,
                                          PartyRoster* party) const {
    return settleUpgrade(target, 0, false, 0, inventory, gold, party);
}
InventoryResult Economy::inheritUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem, unsigned destTier,
                                        Inventory& inventory, GoldBalance& gold, PartyRoster* party) const {
    return settleUpgrade(target, donorItem, true, destTier, inventory, gold, party);
}
std::optional<UpgradeAccess> Economy::upgradeAccess(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                                                    const PartyRoster* party) const {
    UpgradePlan plan;
    if(resolveUpgradeTarget(target, inventory, party, plan) != InventoryResult::Success) return std::nullopt;
    UpgradeAccess access{ unlockedUpgradeTier(plan, party) };
    if(plan.tier < kMaxEquipmentTier) {
        access.nextTier = plan.tier + 1;
        access.nextRequiredLevel = upgradeRequiredLevel(plan.slot, plan.stats, access.nextTier);
    }
    return access;
}
std::optional<UpgradeQuote> Economy::quoteUpgrade(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                                                  const PartyRoster* party, unsigned donorItem,
                                                  unsigned destTier) const {
    UpgradePlan plan;
    if(resolveUpgradeTarget(target, inventory, party, plan) != InventoryResult::Success) return std::nullopt;
    const unsigned tierCap = unlockedUpgradeTier(plan, party);
    if(!destTier) destTier = plan.tier + 1;
    if(destTier <= plan.tier || destTier > tierCap) return std::nullopt;
    UpgradeQuote quote{ plan.item, plan.tier, destTier, plan.cost(destTier), 0, 0, tierCap };
    if(donorItem) {
        UpgradePlan donor;
        if(!resolveUpgradeItem(donorItem, inventory, donor) || !donor.tier) return std::nullopt;
        if(plan.tier >= donor.tier || destTier > donor.tier) return std::nullopt;
        quote.credit = inheritanceCredit(donor.slot, donor.price, donor.stats, donor.tier);
    }
    quote.netGold = netGold(quote.rawCost, quote.credit);
    return quote;
}
unsigned Economy::coveredTier(const EquipmentUpgradeTarget& target, const Inventory& inventory,
                              const PartyRoster* party, unsigned donorItem) const {
    const auto direct = quoteUpgrade(target, inventory, party, donorItem);
    if(!direct) return 0;
    const unsigned maxDest = std::min(direct->tierCap, equipmentTier(donorItem));
    unsigned best = direct->destTier;
    for(unsigned tier = direct->destTier + 1; tier <= maxDest; ++tier)
        if(const auto quote = quoteUpgrade(target, inventory, party, donorItem, tier); quote && !quote->netGold)
            best = tier;
    return best;
}
std::vector<unsigned> Economy::idleUpgrades(const Inventory& inventory, const EquipmentUpgradeTarget& target,
                                            const PartyRoster* party) const {
    UpgradePlan plan;
    const bool hasTarget = resolveUpgradeTarget(target, inventory, party, plan) == InventoryResult::Success;
    std::vector<std::pair<uint64_t, unsigned>> ranked;
    for(const auto& entry : inventory.entries()) {
        if(entry.empty()) continue;
        UpgradePlan donor;
        if(!resolveUpgradeItem(entry.item, inventory, donor) || !donor.tier) continue;
        if(hasTarget && donor.tier <= plan.tier) continue;
        ranked.emplace_back(inheritanceCredit(donor.slot, donor.price, donor.stats, donor.tier), entry.item);
    }
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const auto& left, const auto& right) { return left.first > right.first; });
    std::vector<unsigned> result;
    for(const auto& rankedEntry : ranked)
        if(std::find(result.begin(), result.end(), rankedEntry.second) == result.end())
            result.push_back(rankedEntry.second);
    return result;
}
unsigned Economy::materialQuantity(unsigned item,const Inventory& inventory,const PartyRoster* party,unsigned other) const {
    unsigned count=inventory.quantity(item);
    if(!party||!equippedMaterials.count(item))return count;
    if(other){
        const auto* recipe=recipeForPair(other,item);
        if(!recipe||recipe->equippedMaterial!=item)return count;
    }
    return count+party->equippedMountCount(item);
}
InventoryResult Economy::craft(const std::string& identity, Inventory& inventory, GoldBalance& gold,
                               PartyRoster* party) const {
    const auto recipe=std::find_if(crafting.begin(),crafting.end(),[&](const auto& candidate){return candidate.id==identity;});
    if(recipe==crafting.end())return InventoryResult::InvalidItem;
    if(!party)
        return inventory.transact(recipe->materials, { recipe->product }, GoldTransfer::debit(recipe->gold), gold);
    auto candidate=inventory;auto cash=gold;
    std::map<unsigned,unsigned> materials;for(const auto& item:recipe->materials)materials[item.item]+=item.quantity;
    std::vector<ItemAmount> bagCosts;
    std::vector<ItemAmount> equippedCosts;
    for(const auto& item:materials){
        const auto fromBag=std::min(item.second,inventory.quantity(item.first));
        if(fromBag)bagCosts.push_back({item.first,fromBag});
        auto remaining=item.second-fromBag;
        if(remaining){
            if(item.first!=recipe->equippedMaterial||party->equippedMountCount(item.first)<remaining)
                return InventoryResult::MissingItems;
            equippedCosts.push_back({item.first,remaining});
        }
    }
    const auto result = candidate.transact(bagCosts, { recipe->product }, GoldTransfer::debit(recipe->gold), cash);
    if(result!=InventoryResult::Success){
        return result;
    }
    if(!party->consumeEquippedMounts(equippedCosts)){
        return InventoryResult::MissingItems;
    }
    inventory.commitCandidate(candidate);gold=cash;return result;
}
std::vector<ItemAmount> Economy::roll(const std::vector<unsigned>& defeated,uint32_t& random) const {
    std::vector<ItemAmount> result;
    for(unsigned enemy:defeated){
        const auto table=drops.find(enemy);if(table==drops.end())continue;
        // Dedicated persisted generator; never reads or changes combat/encounter random.
        random=random*1664525u+1013904223u;
        const unsigned choice=unsigned((uint64_t(random)*10000u)>>32);
        unsigned end=0;
        for(const auto& entry:table->second){end+=entry.chance;if(choice<end){result.push_back(entry.item);break;}}
    }
    return result;
}
std::vector<ItemAmount> Economy::awardFirstWins(const std::vector<unsigned>& defeated,LootProgress& progress) const {
    std::vector<ItemAmount> result;
    for(unsigned enemy:defeated){const auto found=firstWinRewards.find(enemy);
        if(found!=firstWinRewards.end()&&progress.firstWins.insert(enemy).second)result.push_back(found->second);
    }
    return result;
}
Json LootProgress::encode() const {
    Json items=Json::array();for(const auto& item:pending)items.push_back({{"item",item.item},{"quantity",item.quantity}});
    return {{"random",random},{"pending",std::move(items)},{"first_wins",firstWins}};
}
VictoryLootPlan::VictoryLootPlan(const Inventory& inventory, const LootProgress& loot)
    : source(&inventory), revision(inventory.bagGeneration), previousProgress(loot), stock(inventory), progress(loot) {
    if(!inventory.reservations.empty())throw std::runtime_error("Cannot prepare victory loot with reserved items");
}
void VictoryLootPlan::verify(const Inventory& inventory,const LootProgress& loot) const{
    if(&inventory != source || inventory.bagGeneration != revision || loot != previousProgress)
        throw std::runtime_error("Loot state changed after the battle receipt was prepared");
}
void VictoryLootPlan::publish(Inventory& inventory,LootProgress& loot) && noexcept{
    inventory.commitCandidate(stock);
    loot=std::move(progress);
}
VictoryLootPlan Economy::prepareVictoryLoot(const std::vector<unsigned>& defeated,const Inventory& inventory,
                                            const LootProgress& loot) const{
    VictoryLootPlan plan(inventory,loot);
    for(const auto& item:roll(defeated,plan.progress.random))plan.progress.defer(item);
    for(const auto& item:awardFirstWins(defeated,plan.progress))plan.progress.defer(item);
    plan.receipt=plan.progress.claim(plan.stock);
    return plan;
}
std::vector<LootLine> LootProgress::claim(Inventory& inventory){
    GoldBalance transactionGold = 0;
    std::vector<LootLine> receipt;std::vector<ItemAmount> remaining;
    for(const auto& item:pending){
        unsigned capacity=0;
        for(const auto& entry:inventory.entries()){if(entry.empty())capacity+=99;else if(entry.item==item.item&&entry.quantity<99)capacity+=99-entry.quantity;}
        const auto count=std::min(capacity,item.quantity);
        if(count){
            if(inventory.transact({}, { { item.item, count } }, {}, transactionGold) != InventoryResult::Success)
                throw std::runtime_error("Pending loot cannot be delivered");
            receipt.push_back({{item.item,count},true});
        }
        if(count<item.quantity){const ItemAmount rest{item.item,item.quantity-count};remaining.push_back(rest);receipt.push_back({rest,false});}
    }
    pending=std::move(remaining);return receipt;
}
void LootProgress::defer(ItemAmount item){
    for(auto& existing:pending)if(existing.item==item.item){
        if(item.quantity>std::numeric_limits<unsigned>::max()-existing.quantity)throw std::runtime_error("Pending loot quantity overflow");
        existing.quantity+=item.quantity;return;
    }
    pending.push_back(item);
}
void LootProgress::restore(const Json& value,const Inventory& inventory){
    json_checks::requiredFields(value, {});
    LootProgress candidate;
    candidate.random = uint32_t(value.contains("random") ? json_checks::bounded(value.at("random"), 0xffffffff) : 0);
    const auto firstWins = value.contains("first_wins") ? value.at("first_wins") : Json::array();
    if(!firstWins.is_array() || firstWins.size() > UINT16_MAX)
        throw std::runtime_error("Invalid first-win reward list");
    for(const auto& enemy : firstWins)
        if(!candidate.firstWins.insert(unsigned(json_checks::positive(enemy, UINT16_MAX))).second)
            throw std::runtime_error("Duplicate first-win reward record");
    const auto items = value.contains("pending") ? value.at("pending") : Json::array();
    if(!items.is_array()||items.size()>65536)throw std::runtime_error("Invalid pending loot list");
    for(const auto& row:items){
        json_checks::requiredFields(row, { "item", "quantity" });
        const ItemAmount item{unsigned(json_checks::bounded(row.at("item"),65535)),unsigned(json_checks::bounded(row.at("quantity"),0xffffffff))};
        auto probe = inventory;
        probe.reset();
        GoldBalance gold = 0;
        if(!item.item || !item.quantity ||
           probe.transact({}, { { item.item, 1 } }, {}, gold) != InventoryResult::Success)
            throw std::runtime_error("Invalid pending loot item");
        candidate.defer(item);
    }
    *this=std::move(candidate);
}
}
