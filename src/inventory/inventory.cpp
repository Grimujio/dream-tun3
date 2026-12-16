#include "tt/inventory/inventory.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/rules/combat.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace tt {

Reward decodeReward(const Json& value){
    if(!value.is_object())throw std::runtime_error("Invalid reward declaration");
    const auto& kind=value.at("kind").get_ref<const std::string&>();
    Reward result;
    if(kind=="item")result.kind=RewardKind::Item;
    else if(kind=="tactic")result.kind=RewardKind::Tactic;
    else if(kind=="cash"){
        result.kind=RewardKind::Cash;
        json_checks::fields(value,{"kind","amount"});
        result.amount = json_checks::positive(value.at("amount"), UINT64_MAX);
        return result;
    }
    else if(kind=="key")result.kind=RewardKind::Key;
    else throw std::runtime_error("Unknown reward kind: "+kind);
    json_checks::fields(value,{"kind","id"});
    result.id = unsigned(json_checks::positive(value.at("id"), result.kind == RewardKind::Tactic ? UINT32_MAX : 65535));
    if(result.kind==RewardKind::Key&&(!result.id||result.id>9))throw std::runtime_error("Reward key identity out of range");
    return result;
}

struct InventoryCatalog {
    struct Treasure {
        unsigned cell;
        std::string id;
        std::optional<std::pair<int, int>> position;
        Reward reward;
    };
    explicit InventoryCatalog(const Content& content);
    std::shared_ptr<const CombatCatalog> combat;
    std::map<unsigned,ItemDefinition> items;
    std::map<unsigned,FieldTacticEffect> fieldTactics;
    std::set<unsigned> learnableTactics;
    std::map<unsigned,std::vector<Treasure>> treasures;
};

std::shared_ptr<const InventoryCatalog> Content::inventoryCatalog() const {
    const std::lock_guard<std::mutex> lock(*inventoryMutex);
    if(!inventoryCache) inventoryCache = std::make_shared<const InventoryCatalog>(*this);
    return inventoryCache;
}
Inventory::Inventory(const Content& content) : catalog(content.inventoryCatalog()) { collected.clear(); }
const std::map<unsigned,ItemDefinition>& Inventory::items() const {return catalog->items;}
const ItemDefinition* Inventory::itemDefinition(unsigned item) const {
    const auto found=items().find(item);
    return found==items().end()?nullptr:&found->second;
}

InventoryCatalog::InventoryCatalog(const Content& content):combat(content.combatCatalog()){
    static const std::map<std::string,ItemType> itemTypes{
        {"medicine",ItemType::Medicine},{"tool",ItemType::Tool},
        {"sword",ItemType::Sword},{"bow",ItemType::Bow},{"blade",ItemType::Blade},{"spear",ItemType::Spear},
        {"shield",ItemType::Shield},{"helmet",ItemType::Helmet},{"armor",ItemType::Armor},{"accessory",ItemType::Accessory}
    };
    const ResourceBundle resources(content);
    const auto& itemsDoc=resources.json("items.json");
    if(itemsDoc.at("schema")!=1)throw std::runtime_error("Invalid items resource schema");
    const auto& rows=itemsDoc.at("items");
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Missing items directory");
    for(const auto& row:rows){
        if(!row.is_object())throw std::runtime_error("Invalid item definition");
        const unsigned id=unsigned(json_checks::bounded(row.at("id"),65535));
        if(!id)throw std::runtime_error("Item definition identity outside supported range");
        const auto typeIt=itemTypes.find(row.at("type").get_ref<const std::string&>());
        if(typeIt==itemTypes.end())throw std::runtime_error("Unknown item type");
        ItemDefinition definition;
        definition.id=id;
        definition.type=typeIt->second;
        definition.price = json_checks::bounded(row.at("price"), UINT64_MAX);
        const auto& sellPrice=row.at("sell_price");
        if(!sellPrice.is_null()) definition.sellPrice = json_checks::bounded(sellPrice, UINT64_MAX);
        if(definition.isEquipment()){
            const auto& gear = combat->equipmentItem(id);
            definition.attack = gear.attack;
            definition.defense = gear.defense;
            definition.magicDefense = gear.magicDefense;
            definition.maxHp = gear.maxHp;
            definition.intelligence = gear.intelligence;
            definition.speed = gear.speed;
            definition.hitRate = gear.hitRate;
            definition.criticalRate = gear.criticalRate;
            definition.atbRatePercent = gear.atbRatePercent;
        }else if(row.contains("use")){
            const auto& use=row.at("use");
            const auto& kind=use.at("kind").get_ref<const std::string&>();
            if(kind=="restore"){
                definition.use.kind=ItemUseEffect::Kind::Restore;
                definition.use.hp = uint32_t(json_checks::bounded(use.value("hp", Json(0)), UINT32_MAX));
                definition.use.mp = uint32_t(json_checks::bounded(use.value("mp", Json(0)), UINT32_MAX));
                definition.use.fullHp = use.value("full_hp", false);
                definition.use.fullMp = use.value("full_mp", false);
                if((definition.use.hp && definition.use.fullHp) || (definition.use.mp && definition.use.fullMp))
                    throw std::runtime_error("Fixed and full field restoration are mutually exclusive");
                definition.use.allTargets=use.at("all_targets").get<bool>();
                if(!definition.use.hp && !definition.use.mp && !definition.use.fullHp && !definition.use.fullMp)
                    throw std::runtime_error("Restoration item has no effect amount");
            }else if(kind=="increase_maximum"){
                definition.use.kind=ItemUseEffect::Kind::IncreaseMaximum;
                definition.use.maxHp = json_checks::bounded(use.value("max_hp", Json(0)), UINT64_MAX);
                definition.use.maxMp = json_checks::bounded(use.value("max_mp", Json(0)), UINT64_MAX);
                definition.use.allTargets=false;
                if(!definition.use.maxHp&&!definition.use.maxMp)
                    throw std::runtime_error("Maximum increase item has no effect amount");
            }else if(kind!="skill"&&kind!="revive_full"){
                throw std::runtime_error("Unknown item use effect");
            }
        }
        if(!items.emplace(id,std::move(definition)).second)throw std::runtime_error("Duplicate item definition");
    }
    // +1..+10 tiers are derived from the authored rows; the shared combat
    // catalog already computed their stats, so only identity and prices differ.
    std::vector<unsigned> upgradeable;
    for(const auto& [id, definition] : items)
        if(definition.isUpgradeable()) upgradeable.push_back(id);
    for(const unsigned id : upgradeable) {
        if(id >= kEquipmentTierStride)
            throw std::runtime_error("Upgradeable equipment identity must stay below the tier stride");
        const auto base = items.at(id);
        const auto slot = base.upgradeSlot();
        const EquipmentUpgradeStats stats{ base.attack, base.defense, base.magicDefense,
                                           combat->equipmentItem(id).maxHp, base.intelligence };
        for(unsigned tier = 1; tier <= kMaxEquipmentTier; ++tier) {
            ItemDefinition derived = base;
            derived.id = upgradedEquipmentId(id, tier);
            const auto& gear = combat->equipmentItem(derived.id);
            derived.attack = gear.attack;
            derived.defense = gear.defense;
            derived.magicDefense = gear.magicDefense;
            derived.maxHp = gear.maxHp;
            derived.intelligence = gear.intelligence;
            derived.speed = gear.speed;
            derived.hitRate = gear.hitRate;
            derived.criticalRate = gear.criticalRate;
            derived.atbRatePercent = gear.atbRatePercent;
            derived.price = referencePrice(slot, base.price, stats);
            derived.sellPrice = upgradedSellPrice(base.sellPrice, slot, base.price, primaryStat(slot, stats), tier);
            if(!items.emplace(derived.id, std::move(derived)).second)
                throw std::runtime_error("Duplicate equipment tier identity");
        }
    }
    const auto& skillsDoc=resources.json("skills.json");
    if(skillsDoc.at("schema")!=1)throw std::runtime_error("Invalid skills resource schema");
    for(const auto& row:skillsDoc.at("skills")){
        const unsigned id = unsigned(json_checks::positive(row.at("id"), UINT32_MAX));
        if(row.at("learnable").get<bool>())learnableTactics.insert(id);
        if(row.at("category").get_ref<const std::string&>()=="field_heal"){
            FieldTacticEffect effect{row.at("power").get<unsigned>(),row.at("mp_cost").get<unsigned>(),row.at("all_targets").get<bool>()};
            if(!effect.hp||!fieldTactics.emplace(id,effect).second)throw std::runtime_error("Invalid field tactic effect");
        }
    }
    const auto& definitions = resources.json("inventory.json");
    if(definitions.at("schema") != 6) throw std::runtime_error("Invalid inventory resource schema");
    std::set<std::string> uniqueIds;
    for(const auto& object:definitions.at("treasures").at("objects")){
        // A chest without a world position is collected through a story event.
        InventoryCatalog::Treasure treasure;
        treasure.cell = unsigned(json_checks::bounded(object.at("cell"), 65535));
        treasure.id = object.at("id").get<std::string>();
        if(treasure.id.empty() || !uniqueIds.insert(treasure.id).second)
            throw std::runtime_error("Invalid treasure save identity");
        if(object.contains("x") || object.contains("y")) {
            if(!object.contains("x") || !object.contains("y"))
                throw std::runtime_error("Treasure position needs both coordinates");
            treasure.position = std::pair<int, int>{ object.at("x").get<int>(), object.at("y").get<int>() };
        }
        treasure.reward = decodeReward(object.at("reward"));
        treasures[object.at("map").get<unsigned>()].push_back(std::move(treasure));
    }
}
unsigned Inventory::quantity(unsigned item) const {unsigned count=0;for(const auto& stack:bag)if(stack.id==item)count+=stack.quantity;return count;}
std::vector<InventoryEntryView> Inventory::entries() const {
    std::vector<InventoryEntryView> result;
    result.reserve(bag.size());
    for(unsigned slot=0;slot<bag.size();++slot)result.push_back({slot,bag[slot].id,bag[slot].quantity});
    return result;
}
InventoryEntryView Inventory::entryAt(unsigned slot) const {
    const auto& stack=bag.at(slot);
    return {slot,stack.id,stack.quantity};
}
std::optional<InventoryEntryView> Inventory::entry(InventoryEntryReference reference) const {
    if(reference.generation!=bagGeneration||reference.slot>=bag.size())return std::nullopt;
    const auto& stack=bag.at(reference.slot);
    return InventoryEntryView{reference.slot,stack.id,stack.quantity};
}
InventoryEntryReference Inventory::referenceAt(unsigned slot) const {
    static_cast<void>(bag.at(slot));
    return {slot,bagGeneration};
}
bool Inventory::exchange(InventoryEntryReference first,InventoryEntryReference second){
    if(!reservations.empty())return false;
    const auto left=entry(first),right=entry(second);
    if(!left||!right)return false;
    auto candidate=*this;
    std::swap(candidate.bag.at(left->slot),candidate.bag.at(right->slot));
    ++candidate.bagGeneration;
    commitCandidate(candidate);
    return true;
}
void Inventory::commitCandidate(const Inventory& candidate) noexcept{
    bag=candidate.bag;
    bagGeneration=candidate.bagGeneration;
}
bool Inventory::add(unsigned item){
    if(!reservations.empty())return false;
    if(!items().count(item))throw std::runtime_error("Inventory item outside definition directory");
    for(auto& stack:bag)if(stack.id==item&&stack.quantity<99){++stack.quantity;++bagGeneration;return true;}
    for(auto& stack:bag)if(!stack.id){stack={uint16_t(item),1};++bagGeneration;return true;}
    return false;
}
bool Inventory::consume(unsigned slot){if(!reservations.empty())return false;auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;if(!--stack.quantity)stack.id=0;++bagGeneration;return true;}
void Inventory::discard(unsigned slot){if(!reservations.empty())throw std::runtime_error("Inventory has reserved items");bag.at(slot)={};++bagGeneration;}
bool Inventory::sort(){
    if(!reservations.empty())return false;
    std::vector<unsigned> totals(items().rbegin()->first+1,0);for(const auto& stack:bag)totals.at(stack.id)+=stack.quantity;
    std::array<ItemStack,254> sorted{};unsigned slot=0;
    for(unsigned item=1;item<totals.size();++item)while(totals[item]){if(slot==sorted.size())return false;unsigned count=std::min(99u,totals[item]);sorted[slot++]={uint16_t(item),uint8_t(count)};totals[item]-=count;}
    bag=sorted;++bagGeneration;return true;
}
unsigned Inventory::buyCapacity(unsigned item) const {
    if(!items().count(item))return 0;
    unsigned capacity = 0;
    for(const auto& stack : bag)
        if(!stack.id || stack.id == item) capacity += 99 - stack.quantity;
    return capacity;
}
unsigned Inventory::sellCapacity(InventoryEntryReference reference) const {
    const auto selected=entry(reference);
    return selected&&selected->item&&items().at(selected->item).sellable()?selected->quantity:0;
}
InventoryResult Inventory::removeForSale(InventoryEntryReference reference,unsigned count){
    if(!reservations.empty())return InventoryResult::Reserved;
    if(!count)return InventoryResult::InvalidQuantity;
    if(count>sellCapacity(reference))return InventoryResult::MissingItems;
    auto& stack=bag.at(reference.slot);
    stack.quantity=uint8_t(stack.quantity-count);
    if(!stack.quantity)stack.id=0;
    ++bagGeneration;
    return InventoryResult::Success;
}
InventoryResult Inventory::swapEntry(InventoryEntryReference reference, unsigned product, GoldTransfer goldChange,
                                     GoldBalance& gold) {
    if(!reservations.empty()) return InventoryResult::Reserved;
    const auto selected = entry(reference);
    if(!selected || !selected->item) return InventoryResult::MissingItems;
    if(!product || product > 65535 || !items().count(product)) return InventoryResult::InvalidItem;
    auto balance = gold;
    if(goldChange.direction == GoldTransfer::Direction::Debit) {
        if(goldChange.amount > balance) return InventoryResult::InsufficientGold;
        balance -= goldChange.amount;
    } else {
        if(goldChange.amount > goldHeadroom(balance)) return InventoryResult::GoldLimit;
        balance += goldChange.amount;
    }
    auto candidate = bag;
    auto& stack = candidate.at(selected->slot);
    if(stack.quantity == 1) {
        stack = { uint16_t(product), 1 };
    } else {
        --stack.quantity;
        const auto merge = std::find_if(candidate.begin(), candidate.end(), [&](const ItemStack& other) {
            return other.id == product && other.quantity < 99;
        });
        if(merge != candidate.end()) {
            ++merge->quantity;
        } else {
            const auto empty =
                std::find_if(candidate.begin(), candidate.end(), [](const ItemStack& other) { return !other.id; });
            if(empty == candidate.end()) return InventoryResult::Full;
            *empty = { uint16_t(product), 1 };
        }
    }
    bag = candidate;
    gold = balance;
    ++bagGeneration;
    return InventoryResult::Success;
}
InventoryResult Inventory::transact(const std::vector<ItemAmount>& costs, const std::vector<ItemAmount>& products,
                                    GoldTransfer goldChange, GoldBalance& gold) {
    if(!reservations.empty())return InventoryResult::Reserved;
    auto balance = gold;
    if(goldChange.direction == GoldTransfer::Direction::Debit) {
        const auto debit = goldChange.amount;
        if(debit > balance) return InventoryResult::InsufficientGold;
        balance -= debit;
    } else {
        const auto credit = goldChange.amount;
        if(credit > goldHeadroom(balance)) return InventoryResult::GoldLimit;
        balance += credit;
    }
    std::map<unsigned,uint64_t> removed,added;
    auto collect=[&](const std::vector<ItemAmount>& entries,std::map<unsigned,uint64_t>& totals){
        for(const auto& entry:entries){
            if(!entry.item||entry.item>65535||!items().count(entry.item))return InventoryResult::InvalidItem;
            if(!entry.quantity)return InventoryResult::InvalidQuantity;
            // No bag can hold more than 254 stacks of 99, even with duplicate entries.
            auto& total=totals[entry.item];total+=entry.quantity;
            if(total>bag.size()*99u)return InventoryResult::InvalidQuantity;
        }
        return InventoryResult::Success;
    };
    auto result=collect(costs,removed);if(result!=InventoryResult::Success)return result;
    result=collect(products,added);if(result!=InventoryResult::Success)return result;
    auto candidate=bag;
    for(const auto& entry:removed){
        auto remaining=entry.second;
        for(auto& stack:candidate)if(stack.id==entry.first){
            const auto count=std::min<uint64_t>(remaining,stack.quantity);
            stack.quantity=uint8_t(stack.quantity-count);remaining-=count;
            if(!stack.quantity)stack.id=0;
        }
        if(remaining)return InventoryResult::MissingItems;
    }
    for(const auto& entry:added){
        auto remaining=entry.second;
        for(auto& stack:candidate)if(stack.id==entry.first&&stack.quantity<99){
            const auto count=std::min<uint64_t>(remaining,99u-stack.quantity);
            stack.quantity=uint8_t(stack.quantity+count);remaining-=count;
        }
        for(auto& stack:candidate)if(!stack.id&&remaining){
            const auto count=std::min<uint64_t>(remaining,99);
            stack={uint16_t(entry.first),uint8_t(count)};remaining-=count;
        }
        if(remaining)return InventoryResult::Full;
    }
    bag = candidate;
    gold = balance;
    ++bagGeneration;
    return InventoryResult::Success;
}
std::optional<ItemReservation> Inventory::reserve(unsigned slot){
    if(slot>=bag.size()||!bag[slot].id||!bag[slot].quantity||!nextReservation)return std::nullopt;
    const auto token=nextReservation++;
    reservations.emplace(token,slot);
    auto& stack=bag[slot];--stack.quantity;++bagGeneration; // Identity pins the slot until every reservation settles.
    return ItemReservation{token,stack.id};
}
void Inventory::release(ItemReservation reservation){
    const auto entry=reservations.find(reservation.token);
    if(entry==reservations.end())throw std::runtime_error("Unknown item reservation");
    auto& stack=bag.at(entry->second);
    if(stack.id!=reservation.item||stack.quantity==255)throw std::runtime_error("Reserved inventory was mutated during combat");
    ++stack.quantity;++bagGeneration;reservations.erase(entry);
}
void Inventory::spend(ItemReservation reservation){
    const auto entry=reservations.find(reservation.token);
    if(entry==reservations.end())throw std::runtime_error("Unknown item reservation");
    const auto slot=entry->second;auto& stack=bag.at(slot);
    if(stack.id!=reservation.item)throw std::runtime_error("Reserved inventory was mutated during combat");
    reservations.erase(entry);
    if(!stack.quantity&&std::none_of(reservations.begin(),reservations.end(),[slot](const auto& other){return other.second==slot;}))stack.id=0;
    ++bagGeneration;
}
bool Inventory::eligible(unsigned actor, EquipmentSlot slot, unsigned item) const {
    if(!catalog->combat->characters.contains(actor) || !item) return false;
    const auto found=items().find(item);
    if(found==items().end()||!found->second.isEquipment())return false;
    const auto itemSlot = found->second.equipmentSlot();
    if(!itemSlot) return false;
    const bool slotMatches = *itemSlot == EquipmentSlot::Accessory1
                                 ? (slot == EquipmentSlot::Accessory1 || slot == EquipmentSlot::Accessory2)
                                 : (*itemSlot == slot);
    if(!slotMatches)return false;
    if(*itemSlot != EquipmentSlot::Weapon) return true;
    const char* weaponType=found->second.weaponTypeName();
    const auto& allowed=catalog->combat->characters.at(actor).weaponTypes;
    return weaponType&&std::find(allowed.begin(),allowed.end(),weaponType)!=allowed.end();
}
bool Inventory::canLearn(unsigned actor,unsigned tactic) const {
    if(!catalog->combat->characters.contains(actor)||!catalog->learnableTactics.count(tactic))return false;
    const auto& excluded=catalog->combat->characters.at(actor).excludedSkills;
    return std::find(excluded.begin(),excluded.end(),tactic)==excluded.end();
}
LearnTacticResult Inventory::learnTactic(Character& recipient, unsigned tactic) const {
    if(!canLearn(recipient.id, tactic)) return LearnTacticResult::Ineligible;
    auto& slots = recipient.tactics;
    if(std::find(slots.begin(), slots.end(), tactic) != slots.end()) return LearnTacticResult::AlreadyKnown;
    const auto empty = std::find(slots.begin(), slots.end(), 0);
    if(empty == slots.end()) return LearnTacticResult::Full;
    *empty = tactic;
    return LearnTacticResult::Learned;
}
const ItemUseEffect* Inventory::useEffect(unsigned item) const {
    const auto found=items().find(item);
    if(found==items().end())return nullptr;
    const auto& effect=found->second.use;
    if(!effect.hp && !effect.mp && !effect.maxHp && !effect.maxMp && !effect.fullHp && !effect.fullMp) return nullptr;
    return &effect;
}
const FieldTacticEffect* Inventory::fieldTactic(unsigned skill) const {
    const auto found=catalog->fieldTactics.find(skill);
    return found==catalog->fieldTactics.end()?nullptr:&found->second;
}
void Inventory::reset(){
    bag.fill({});
    keys.fill(0);
    collected.clear();
    reservations.clear();
    nextReservation = 1;
    ++bagGeneration;
}
bool Inventory::addKey(unsigned key){
    if(key<1||key>9)throw std::runtime_error("Key treasure outside source name table");
    const auto empty=std::find(keys.begin(),keys.end(),0);
    if(empty==keys.end())return false;
    *empty=uint8_t(key);
    return true;
}
std::vector<WorldTreasure> Inventory::worldTreasures(unsigned map) const {
    std::vector<WorldTreasure> result;
    const auto found=catalog->treasures.find(map);
    if(found==catalog->treasures.end())return result;
    for(const auto& entry:found->second)
        result.push_back({ entry.cell, entry.position, collected.count(entry.id) != 0, entry.reward });
    return result;
}
std::vector<KeyItemView> Inventory::keyItems() const {
    std::vector<KeyItemView> result;
    result.reserve(keys.size());
    for(unsigned position=0;position<keys.size();++position)result.push_back({position,keys[position]});
    return result;
}
bool Inventory::collectWorldTreasure(unsigned map,unsigned cell){
    const auto found=catalog->treasures.find(map);
    if(found==catalog->treasures.end())return false;
    for(const auto& entry:found->second){
        if(entry.cell!=cell)continue;
        collected.insert(entry.id);
        return true;
    }
    return false;
}
bool Inventory::canUnequip(const Character& character, EquipmentSlot slot) const {
    const auto index = equipmentSlotIndex(slot);
    return index < character.equipment.size() && character.equipment[index] &&
           (slot == EquipmentSlot::Accessory1 || slot == EquipmentSlot::Accessory2);
}
std::vector<std::optional<InventoryEntryView>> Inventory::equipmentChoices(const Character& character,
                                                                                   EquipmentSlot slot) const {
    std::vector<std::optional<InventoryEntryView>> result;
    if(canUnequip(character, slot)) result.push_back(std::nullopt);
    for(const auto& entry:entries())
        if(!entry.empty() && eligible(character.id, slot, entry.item)) result.push_back(entry);
    return result;
}
bool Inventory::changeEquipment(Character& character, EquipmentSlot slot,
                                        std::optional<InventoryEntryReference> replacement) {
    const auto index = equipmentSlotIndex(slot);
    if(!reservations.empty() || index >= character.equipment.size()) return false;
    auto candidate=*this;
    unsigned equipped=0;
    if(replacement){
        const auto selected=entry(*replacement);
        if(!selected || !eligible(character.id, slot, selected->item)) return false;
        equipped=selected->item;
        if(!candidate.consume(selected->slot))return false;
    } else if(!canUnequip(character, slot))
        return false;
    const unsigned previous = character.equipment[index];
    if(previous&&!candidate.add(previous))return false;
    commitCandidate(candidate);
    character.equipment[index] = uint16_t(equipped);
    return true;
}
bool Inventory::use(unsigned slot,const std::vector<Character*>& targets){
    if(!reservations.empty())return false;
    const auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;
    const auto found=items().find(stack.id);
    if(found==items().end())throw std::runtime_error("Item stack outside definition directory");
    const auto& effect=found->second.use;
    if(!effect.hp && !effect.mp && !effect.maxHp && !effect.maxMp && !effect.fullHp && !effect.fullMp) return false;
    if(targets.empty()||std::any_of(targets.begin(),targets.end(),[](const auto* target){return !target;}))return false;
    using combat_arithmetic::restored;
    bool changed=false;
    if(effect.kind==ItemUseEffect::Kind::Restore){
        for(const auto* target : targets) {
            if(effect.hp || effect.fullHp) changed |= target->hp != target->maxHp;
            if(effect.mp || effect.fullMp) changed |= target->mp != target->maxMp;
        }
        if(!changed)return false;
        for(auto* target:targets){
            target->hp = effect.fullHp ? target->maxHp : restored(target->hp, effect.hp, target->maxHp);
            target->mp = effect.fullMp ? target->maxMp : restored(target->mp, effect.mp, target->maxMp);
        }
    }else{
        auto* target=targets.front();
        try {
            const auto maxHp = checkedAdd(target->maxHp, effect.maxHp);
            const auto maxMp = checkedAdd(target->maxMp, effect.maxMp);
            const auto bonusHp = checkedAdd(target->bonusHp, effect.maxHp);
            const auto bonusMp = checkedAdd(target->bonusMp, effect.maxMp);
            target->maxHp = maxHp;
            target->maxMp = maxMp;
            target->bonusHp = bonusHp;
            target->bonusMp = bonusMp;
        } catch(const std::overflow_error&) { return false; }
    }
    consume(slot);return true;
}
bool Inventory::use(unsigned slot,Character& character){return use(slot,{&character});}
Json Inventory::snapshot() const {
    Json stacks = Json::array();
    for(const auto& stack : bag) stacks.push_back({ stack.id, stack.quantity });
    return { { "bag", stacks }, { "keys", keys }, { "collected_ids", collected } };
}
bool Inventory::useTactic(Character& caster,unsigned skill,const std::vector<Character*>& targets){
    const auto effect=fieldTactic(skill);
    if(!effect||targets.empty()||targets.size()>4||std::find(caster.tactics.begin(),caster.tactics.end(),skill)==caster.tactics.end())return false;
    const unsigned cost=effect->mpCost;
    if(cost>caster.mp)return false;
    if(!effect->allTargets&&targets.size()!=1)return false;
    if(std::none_of(targets.begin(),targets.end(),[](const auto* target){return target&&target->hp!=target->maxHp;}))return false;
    if(std::any_of(targets.begin(),targets.end(),[](const auto* target){return !target;}))throw std::runtime_error("Missing field tactic recipient");
    // Field healing uses base intelligence and has no battle equipment or trait modifiers.
    const auto recovery = tacticHealingAmounts(caster.intelligence, 0, effect->hp, 100, targets.size());
    for(auto* target : targets) target->hp = combat_arithmetic::restored(target->hp, recovery.perTarget, target->maxHp);
    caster.mp-=cost;return true;
}
void Inventory::restore(const Json& j){
    json_checks::requiredFields(j, { "bag", "keys", "collected_ids" });
    if(!reservations.empty())throw std::runtime_error("Cannot restore inventory with reserved items");
    auto read=[](const Json& v,uint64_t max){if(!v.is_number_integer()||(!v.is_number_unsigned()&&v.get<int64_t>()<0)||v.get<uint64_t>()>max)throw std::runtime_error("Invalid inventory save number");return v.get<uint64_t>();};
    if(j.at("bag").size() != 254 || j.at("keys").size() != 36)
        throw std::runtime_error("Inventory save shape mismatch");
    std::array<ItemStack, 254> loaded{};
    std::array<uint8_t, 36> loadedKeys{};
    std::set<std::string> loadedFlags;
    for(unsigned i=0;i<254;++i){const auto& value=j.at("bag").at(i);if(value.size()!=2)throw std::runtime_error("Invalid item stack");loaded[i]={uint16_t(read(value.at(0),65535)),uint8_t(read(value.at(1),99))};if(loaded[i].id&&!items().count(loaded[i].id))throw std::runtime_error("Item stack outside definition directory");if(bool(loaded[i].id)!=bool(loaded[i].quantity))throw std::runtime_error("Empty item stack identity mismatch");}
    for(unsigned i=0;i<36;++i)loadedKeys[i]=uint8_t(read(j.at("keys").at(i),255));
    const auto& ids = j.at("collected_ids");
    if(!ids.is_array() || j.contains("collected")) throw std::runtime_error("Invalid treasure collection");
    // Keep IDs absent from this content pack so a temporarily removed chest cannot pay twice.
    for(const auto& value : ids) {
        const auto& id = value.get_ref<const std::string&>();
        if(id.empty() || id.size() > 400 || !loadedFlags.insert(id).second)
            throw std::runtime_error("Invalid collected treasure identity");
    }
    bag=loaded;keys=loadedKeys;collected=loadedFlags;++bagGeneration;
}
void Inventory::restoreCarry(const Json& carried) {
    restore(carried);
    collected.clear();
}
}
