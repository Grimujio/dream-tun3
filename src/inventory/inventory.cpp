#include "tt/original_inventory.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>

namespace tt {
namespace {
unsigned identifier(const std::string& text) {
    if(text.empty()||text.size()>5||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<'0'||c>'9';}))
        throw std::runtime_error("Invalid item definition identity");
    const unsigned value=std::stoul(text);
    if(!value||value>65535)throw std::runtime_error("Item definition identity outside supported range");
    return value;
}
}

Reward decodeReward(const Json& value){
    if(!value.is_object())throw std::runtime_error("Invalid reward declaration");
    const auto& kind=value.at("kind").get_ref<const std::string&>();
    Reward result;
    if(kind=="item")result.kind=RewardKind::Item;
    else if(kind=="tactic")result.kind=RewardKind::Tactic;
    else if(kind=="cash"){
        result.kind=RewardKind::Cash;
        json_checks::fields(value,{"kind","id","amount"});
        result.amount=unsigned(json_checks::bounded(value.at("amount"),9999999));
    }
    else if(kind=="key")result.kind=RewardKind::Key;
    else throw std::runtime_error("Unknown reward kind: "+kind);
    result.id=unsigned(json_checks::bounded(value.at("id"),65535));
    if(result.kind==RewardKind::Tactic&&result.id>=256)throw std::runtime_error("Reward tactic identity out of range");
    if(result.kind==RewardKind::Key&&(!result.id||result.id>9))throw std::runtime_error("Reward key identity out of range");
    return result;
}

struct InventoryCatalog {
    struct Treasure {
        unsigned cell,x,y,group,bit;
        Reward reward;
    };
    explicit InventoryCatalog(const Content& content);
    std::shared_ptr<const OriginalCombatCatalog> combat;
    std::map<unsigned,ItemDefinition> items;
    std::map<unsigned,FieldTacticEffect> fieldTactics;
    std::map<unsigned,std::array<uint32_t,6>> equipmentSlots;
    std::vector<std::array<unsigned,6>> equipmentCategories;
    std::vector<unsigned> tacticCompatibility;
    std::map<unsigned,std::vector<Treasure>> treasures;
};

std::shared_ptr<const InventoryCatalog> Content::inventoryCatalog() const {
    std::call_once(*inventoryOnce,[&]{inventoryCache=std::make_shared<const InventoryCatalog>(*this);});
    return inventoryCache;
}
OriginalInventory::OriginalInventory(const Content& content):catalog(content.inventoryCatalog()){}
const std::map<unsigned,ItemDefinition>& OriginalInventory::items() const {return catalog->items;}
const ItemDefinition* OriginalInventory::itemDefinition(unsigned item) const {
    const auto found=items().find(item);
    return found==items().end()?nullptr:&found->second;
}

InventoryCatalog::InventoryCatalog(const Content& content):combat(content.combatCatalog()){
    const auto& definitions=ResourceBundle(content).json("original_inventory.json");
    if(definitions.at("schema")!=2)throw std::runtime_error("Invalid inventory resource schema");
    const auto& rows=definitions.at("item_definitions");
    if(!rows.is_object()||rows.empty())throw std::runtime_error("Missing item definition directory");
    for(auto entry=rows.begin();entry!=rows.end();++entry){
        const auto id=identifier(entry.key());
        const auto& row=entry.value();
        if(!row.is_object())throw std::runtime_error("Invalid item definition");
        const auto& type=row.at("type");
        const auto& price=row.at("price");
        if(!type.is_number_unsigned()||type.get<unsigned>()>0xffffffffu
           ||!price.is_number_unsigned()||price.get<unsigned>()>0xffffffffu)
            throw std::runtime_error("Invalid item definition facts");
        if(!row.at("sellable").is_boolean()||!row.at("purchasable").is_boolean())
            throw std::runtime_error("Invalid item trading policy");
        ItemDefinition definition;
        definition.id=id;definition.type=type.get<unsigned>();definition.price=price.get<unsigned>();
        definition.sellable=row.at("sellable").get<bool>();definition.purchasable=row.at("purchasable").get<bool>();
        if(row.contains("use")){
            const auto& use=row.at("use");
            const auto& kind=use.at("kind");
            if(kind=="restore")definition.use.kind=ItemUseEffect::Kind::Restore;
            else if(kind=="increase_maximum")definition.use.kind=ItemUseEffect::Kind::IncreaseMaximum;
            else throw std::runtime_error("Unknown item use effect");
            definition.use.hp=use.value("hp",0u);
            definition.use.mp=use.value("mp",0u);
            definition.use.maxHp=use.value("max_hp",0u);
            definition.use.maxMp=use.value("max_mp",0u);
            definition.use.allTargets=use.at("all_targets").get<bool>();
            if(definition.use.kind==ItemUseEffect::Kind::Restore&&!definition.use.hp&&!definition.use.mp)
                throw std::runtime_error("Restoration item has no effect amount");
            if(definition.use.kind==ItemUseEffect::Kind::IncreaseMaximum&&!definition.use.maxHp&&!definition.use.maxMp)
                throw std::runtime_error("Maximum increase item has no effect amount");
        }
        if(!items.emplace(id,definition).second)throw std::runtime_error("Duplicate item definition");
    }
    for(const auto& entry:definitions.at("field_tactic_effects").items()){
        const auto id=identifier(entry.key());
        const auto& row=entry.value();
        FieldTacticEffect effect{row.at("hp").get<unsigned>(),
            definitions.at("field_tactic_costs").at(id).get<unsigned>(),row.at("all_targets").get<bool>()};
        if(!effect.hp||!fieldTactics.emplace(id,effect).second)throw std::runtime_error("Invalid field tactic effect");
    }
    for(const auto& entry:definitions.at("equipment_items").items())
        equipmentSlots.emplace(identifier(entry.key()),entry.value().at("slots").get<std::array<uint32_t,6>>());
    equipmentCategories=definitions.at("equipment_categories").get<std::vector<std::array<unsigned,6>>>();
    tacticCompatibility=definitions.at("tactic_compatibility").get<std::vector<unsigned>>();
    for(const auto& object:definitions.at("treasures").at("objects")){
        const auto group=object.at("collection_group").get<unsigned>();
        const auto bit=object.at("collection_bit").get<unsigned>();
        if(group>=OriginalInventory::collectionGroups||bit>=32)throw std::runtime_error("Treasure collection record out of range");
        treasures[object.at("map_id").get<unsigned>()].push_back({
            object.at("cell_index").get<unsigned>(),object.value("x",0xff00u),object.value("y",0xff00u),
            group,bit,decodeReward(object.at("reward"))});
    }
    for(const auto& entry:combat->characters.entries()){
        const auto profile=entry.second.equipmentProfile;
        if(!profile||profile>equipmentCategories.size())
            throw std::runtime_error("Character equipment profile is outside inventory definitions");
    }
}
unsigned OriginalInventory::quantity(unsigned item) const {unsigned count=0;for(const auto& stack:bag)if(stack.id==item)count+=stack.quantity;return count;}
std::vector<InventoryEntryView> OriginalInventory::entries() const {
    std::vector<InventoryEntryView> result;
    result.reserve(bag.size());
    for(unsigned slot=0;slot<bag.size();++slot)result.push_back({slot,bag[slot].id,bag[slot].quantity});
    return result;
}
InventoryEntryView OriginalInventory::entryAt(unsigned slot) const {
    const auto& stack=bag.at(slot);
    return {slot,stack.id,stack.quantity};
}
std::optional<InventoryEntryView> OriginalInventory::entry(InventoryEntryReference reference) const {
    if(reference.generation!=bagGeneration||reference.slot>=bag.size())return std::nullopt;
    const auto& stack=bag.at(reference.slot);
    return InventoryEntryView{reference.slot,stack.id,stack.quantity};
}
InventoryEntryReference OriginalInventory::referenceAt(unsigned slot) const {
    bag.at(slot);
    return {slot,bagGeneration};
}
bool OriginalInventory::exchange(InventoryEntryReference first,InventoryEntryReference second){
    if(!reservations.empty())return false;
    const auto left=entry(first),right=entry(second);
    if(!left||!right)return false;
    auto candidate=*this;
    std::swap(candidate.bag.at(left->slot),candidate.bag.at(right->slot));
    ++candidate.bagGeneration;
    commitCandidate(candidate);
    return true;
}
void OriginalInventory::commitCandidate(const OriginalInventory& candidate) noexcept{
    bag=candidate.bag;
    bagGeneration=candidate.bagGeneration;
}
bool OriginalInventory::add(unsigned item){
    if(!reservations.empty())return false;
    if(!items().count(item))throw std::runtime_error("Inventory item outside definition directory");
    for(auto& stack:bag)if(stack.id==item&&stack.quantity<99){++stack.quantity;++bagGeneration;return true;}
    for(auto& stack:bag)if(!stack.id){stack={uint16_t(item),1};++bagGeneration;return true;}
    return false;
}
bool OriginalInventory::consume(unsigned slot){if(!reservations.empty())return false;auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;if(!--stack.quantity)stack.id=0;++bagGeneration;return true;}
void OriginalInventory::discard(unsigned slot){if(!reservations.empty())throw std::runtime_error("Inventory has reserved items");bag.at(slot)={};++bagGeneration;}
bool OriginalInventory::sort(){
    if(!reservations.empty())return false;
    std::vector<unsigned> totals(items().rbegin()->first+1,0);for(const auto& stack:bag)totals.at(stack.id)+=stack.quantity;
    std::array<ItemStack,254> sorted{};unsigned slot=0;
    for(unsigned item=1;item<totals.size();++item)while(totals[item]){if(slot==sorted.size())return false;unsigned count=std::min(99u,totals[item]);sorted[slot++]={uint16_t(item),uint8_t(count)};totals[item]-=count;}
    bag=sorted;++bagGeneration;return true;
}
unsigned OriginalInventory::buyCapacity(unsigned item) const {
    const auto found=items().find(item);
    if(found==items().end()||!found->second.purchasable)return 0;
    for(const auto& stack:bag)if(stack.id==item)return uint8_t(99-stack.quantity);
    for(const auto& stack:bag)if(!stack.id)return 99;
    return 0;
}
unsigned OriginalInventory::sellCapacity(InventoryEntryReference reference) const {
    const auto selected=entry(reference);
    return selected&&selected->item&&items().at(selected->item).sellable?selected->quantity:0;
}
InventoryResult OriginalInventory::removeForSale(InventoryEntryReference reference,unsigned count){
    if(!reservations.empty())return InventoryResult::Reserved;
    if(!count)return InventoryResult::InvalidQuantity;
    if(count>sellCapacity(reference))return InventoryResult::MissingItems;
    auto& stack=bag.at(reference.slot);
    stack.quantity=uint8_t(stack.quantity-count);
    if(!stack.quantity)stack.id=0;
    ++bagGeneration;
    return InventoryResult::Success;
}
InventoryResult OriginalInventory::transact(const std::vector<ItemAmount>& costs,const std::vector<ItemAmount>& products,int64_t goldChange,uint32_t& gold){
    if(!reservations.empty())return InventoryResult::Reserved;
    if(gold>9999999u)return InventoryResult::GoldLimit;
    if(goldChange < -int64_t(gold))return InventoryResult::InsufficientGold;
    if(goldChange > int64_t(9999999u-gold))return InventoryResult::GoldLimit;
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
    bag=candidate;gold=uint32_t(int64_t(gold)+goldChange);++bagGeneration;return InventoryResult::Success;
}
std::optional<ItemReservation> OriginalInventory::reserve(unsigned slot){
    if(slot>=bag.size()||!bag[slot].id||!bag[slot].quantity||!nextReservation)return std::nullopt;
    const auto token=nextReservation++;
    reservations.emplace(token,slot);
    auto& stack=bag[slot];--stack.quantity;++bagGeneration; // Identity pins the slot until every reservation settles.
    return ItemReservation{token,stack.id};
}
void OriginalInventory::release(ItemReservation reservation){
    const auto entry=reservations.find(reservation.token);
    if(entry==reservations.end())throw std::runtime_error("Unknown item reservation");
    auto& stack=bag.at(entry->second);
    if(stack.id!=reservation.item||stack.quantity==255)throw std::runtime_error("Reserved inventory was mutated during combat");
    ++stack.quantity;++bagGeneration;reservations.erase(entry);
}
void OriginalInventory::spend(ItemReservation reservation){
    const auto entry=reservations.find(reservation.token);
    if(entry==reservations.end())throw std::runtime_error("Unknown item reservation");
    const auto slot=entry->second;auto& stack=bag.at(slot);
    if(stack.id!=reservation.item)throw std::runtime_error("Reserved inventory was mutated during combat");
    reservations.erase(entry);
    if(!stack.quantity&&std::none_of(reservations.begin(),reservations.end(),[slot](const auto& other){return other.second==slot;}))stack.id=0;
    ++bagGeneration;
}
bool OriginalInventory::eligible(unsigned actor,unsigned field,unsigned item) const {
    if(!catalog->combat->characters.contains(actor)||field>=6||!item)return false;
    actor=equipmentActor(actor);
    const auto found=catalog->equipmentSlots.find(item);
    return found!=catalog->equipmentSlots.end()&&actor<=32&&(found->second.at(field)&(1u<<(actor-1)));
}
bool OriginalInventory::canLearn(unsigned actor,unsigned tactic) const {
    if(!catalog->combat->characters.contains(actor)||tactic>=catalog->tacticCompatibility.size())return false;
    const auto& definition=catalog->combat->characters.at(actor);
    if(std::find(definition.excludedSkills.begin(),definition.excludedSkills.end(),tactic)!=definition.excludedSkills.end())return false;
    return bool(catalog->tacticCompatibility.at(tactic)&definition.tacticCompatibilityMask);
}
const ItemUseEffect* OriginalInventory::useEffect(unsigned item) const {
    const auto found=items().find(item);
    if(found==items().end())return nullptr;
    const auto& effect=found->second.use;
    if(!effect.hp&&!effect.mp&&!effect.maxHp&&!effect.maxMp)return nullptr;
    return &effect;
}
const FieldTacticEffect* OriginalInventory::fieldTactic(unsigned skill) const {
    const auto found=catalog->fieldTactics.find(skill);
    return found==catalog->fieldTactics.end()?nullptr:&found->second;
}
void OriginalInventory::reset(){
    bag.fill({});keys.fill(0);collected.fill(0);reservations.clear();nextReservation=1;++bagGeneration;
}
bool OriginalInventory::addKey(unsigned key){
    if(key<1||key>9)throw std::runtime_error("Key treasure outside source name table");
    const auto empty=std::find(keys.begin(),keys.end(),0);
    if(empty==keys.end())return false;
    *empty=uint8_t(key);
    return true;
}
std::vector<WorldTreasure> OriginalInventory::worldTreasures(unsigned map) const {
    std::vector<WorldTreasure> result;
    const auto found=catalog->treasures.find(map);
    if(found==catalog->treasures.end())return result;
    for(const auto& entry:found->second)
        result.push_back({entry.cell,entry.x,entry.y,entry.x!=0xff00&&entry.y!=0xff00,
            bool(collected[entry.group]&(1u<<entry.bit)),entry.reward});
    return result;
}
std::vector<KeyItemView> OriginalInventory::keyItems() const {
    std::vector<KeyItemView> result;
    result.reserve(keys.size());
    for(unsigned position=0;position<keys.size();++position)result.push_back({position,keys[position]});
    return result;
}
bool OriginalInventory::collectWorldTreasure(unsigned map,unsigned cell){
    const auto found=catalog->treasures.find(map);
    if(found==catalog->treasures.end())return false;
    for(const auto& entry:found->second){
        if(entry.cell!=cell)continue;
        collected[entry.group]|=1u<<entry.bit;
        return true;
    }
    return false;
}
unsigned OriginalInventory::equipmentActor(unsigned characterId) const {
    return catalog->combat->characters.at(characterId).equipmentProfile;
}
bool OriginalInventory::canUnequip(const OriginalCharacter& character,unsigned field) const {
    return field<character.equipment.size()&&character.equipment[field]&&
        catalog->equipmentCategories.at(equipmentActor(character.id)-1).at(field)==9;
}
std::vector<std::optional<InventoryEntryView>> OriginalInventory::equipmentChoices(const OriginalCharacter& character,unsigned field) const {
    std::vector<std::optional<InventoryEntryView>> result;
    if(canUnequip(character,field))result.push_back(std::nullopt);
    for(const auto& entry:entries())
        if(!entry.empty()&&eligible(character.id,field,entry.item))result.push_back(entry);
    return result;
}
bool OriginalInventory::changeEquipment(OriginalCharacter& character,unsigned field,std::optional<InventoryEntryReference> replacement){
    if(!reservations.empty()||field>=character.equipment.size())return false;
    auto candidate=*this;
    unsigned equipped=0;
    if(replacement){
        const auto selected=entry(*replacement);
        if(!selected||!eligible(character.id,field,selected->item))return false;
        equipped=selected->item;
        if(!candidate.consume(selected->slot))return false;
    }else if(!canUnequip(character,field))return false;
    const unsigned previous=character.equipment[field];
    if(previous&&!candidate.add(previous))return false;
    commitCandidate(candidate);
    character.equipment[field]=uint16_t(equipped);
    return true;
}
bool OriginalInventory::use(unsigned slot,const std::vector<OriginalCharacter*>& targets){
    if(!reservations.empty())return false;
    const auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;
    const auto found=items().find(stack.id);
    if(found==items().end())throw std::runtime_error("Item stack outside definition directory");
    const auto& effect=found->second.use;
    if(!effect.hp&&!effect.mp&&!effect.maxHp&&!effect.maxMp)return false;
    if(targets.empty()||std::any_of(targets.begin(),targets.end(),[](const auto* target){return !target;}))return false;
    auto restore=[](uint16_t& value,uint16_t maximum,unsigned amount){unsigned next=uint16_t(value+amount);value=uint16_t(next>maximum?maximum:next);};
    bool changed=false;
    if(effect.kind==ItemUseEffect::Kind::Restore){
        for(const auto* target:targets)
            changed|=(effect.hp&&target->hp!=target->maxHp)||(effect.mp&&target->mp!=target->maxMp);
        if(!changed)return false;
        for(auto* target:targets){
            restore(target->hp,target->maxHp,effect.hp);
            restore(target->mp,target->maxMp,effect.mp);
        }
    }else{
        auto* target=targets.front();
        changed=(effect.maxHp&&target->maxHp!=999)||(effect.maxMp&&target->maxMp!=999);
        if(!changed)return false;
        if(effect.maxHp)target->maxHp=uint16_t(std::min(999u,unsigned(uint16_t(target->maxHp+effect.maxHp))));
        if(effect.maxMp)target->maxMp=uint16_t(std::min(999u,unsigned(uint16_t(target->maxMp+effect.maxMp))));
    }
    consume(slot);return true;
}
bool OriginalInventory::use(unsigned slot,OriginalCharacter& character){return use(slot,{&character});}
Json OriginalInventory::snapshot() const {Json stacks=Json::array();for(const auto& stack:bag)stacks.push_back({stack.id,stack.quantity});return {{"bag",stacks},{"keys",keys},{"collected",collected}};}
bool OriginalInventory::useTactic(OriginalCharacter& caster,unsigned skill,const std::vector<OriginalCharacter*>& targets){
    const auto effect=fieldTactic(skill);
    if(!effect||targets.empty()||targets.size()>4||std::find(caster.tactics.begin(),caster.tactics.end(),skill)==caster.tactics.end())return false;
    const unsigned cost=effect->mpCost;
    if((caster.mp&32768)||cost>caster.mp)return false;
    if(!effect->allTargets&&targets.size()!=1)return false;
    if(std::none_of(targets.begin(),targets.end(),[](const auto* target){return target&&target->hp!=target->maxHp;}))return false;
    unsigned amount=uint16_t(caster.intelligence+effect->hp);
    if(effect->allTargets)amount/=unsigned(targets.size());
    for(auto* target:targets){if(!target)throw std::runtime_error("Missing field tactic recipient");unsigned next=uint16_t(target->hp+amount);target->hp=uint16_t(std::min(next,unsigned(target->maxHp)));}
    caster.mp=uint16_t(caster.mp-cost);return true;
}
void OriginalInventory::restore(const Json& j){
    if(!reservations.empty())throw std::runtime_error("Cannot restore inventory with reserved items");
    auto read=[](const Json& v,uint64_t max){if(!v.is_number_integer()||(!v.is_number_unsigned()&&v.get<int64_t>()<0)||v.get<uint64_t>()>max)throw std::runtime_error("Invalid inventory save number");return v.get<uint64_t>();};
    if(j.at("bag").size()!=254||j.at("keys").size()!=36||j.at("collected").size()!=43)throw std::runtime_error("Inventory save shape mismatch");
    std::array<ItemStack,254> loaded{};std::array<uint8_t,36> loadedKeys{};std::array<uint32_t,43> loadedFlags{};
    for(unsigned i=0;i<254;++i){const auto& value=j.at("bag").at(i);if(value.size()!=2)throw std::runtime_error("Invalid item stack");loaded[i]={uint16_t(read(value.at(0),65535)),uint8_t(read(value.at(1),255))};if(loaded[i].id&&!items().count(loaded[i].id))throw std::runtime_error("Item stack outside definition directory");if(bool(loaded[i].id)!=bool(loaded[i].quantity))throw std::runtime_error("Empty item stack identity mismatch");}
    for(unsigned i=0;i<36;++i)loadedKeys[i]=uint8_t(read(j.at("keys").at(i),255));
    for(unsigned i=0;i<43;++i)loadedFlags[i]=uint32_t(read(j.at("collected").at(i),0xffffffff));
    bag=loaded;keys=loadedKeys;collected=loadedFlags;++bagGeneration;
}
}
