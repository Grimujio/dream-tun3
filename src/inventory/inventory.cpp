#include "tt/original_inventory.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
bool registeredExtraItem(const Json& definitions,unsigned item) {
    if(!definitions.contains("resource_item_ids"))return false;
    const auto& ids=definitions.at("resource_item_ids");
    return std::any_of(ids.begin(),ids.end(),[item](const Json& id){return id.get<unsigned>()==item;});
}
}

OriginalInventory::OriginalInventory(const Content& c)
    :OriginalInventory(c,OriginalCombatRules(c).characterCatalog()){}
OriginalInventory::OriginalInventory(const Content& c,const OriginalCharacterCatalog& catalog)
    :definitions(ResourceBundle(c.root).json("original_inventory.json")),
     characters(std::make_shared<const OriginalCharacterCatalog>(catalog)){
    if(definitions.at("schema")!=1)throw std::runtime_error("Invalid inventory resource schema");
    for(const auto& entry:catalog.entries()){
        const auto profile=entry.second.equipmentProfile;
        if(profile>definitions.at("equipment_categories").size()||profile>definitions.at("actor_classes").size())
            throw std::runtime_error("Character equipment profile is outside inventory definitions");
    }
    if(definitions.contains("resource_item_ids")){
        const auto& ids=definitions.at("resource_item_ids");
        if(!ids.is_array())throw std::runtime_error("Resource item IDs must be an array");
        std::vector<unsigned> seen;
        for(const auto& value:ids){
            if(!value.is_number_integer()||value.get<int64_t>()<369||value.get<int64_t>()>65535)throw std::runtime_error("Invalid registered item ID");
            unsigned id=value.get<unsigned>();
            if(id>=definitions.at("types").size()||id>=definitions.at("prices").size()||std::find(seen.begin(),seen.end(),id)!=seen.end())throw std::runtime_error("Missing or duplicate registered item definition");
            seen.push_back(id);
        }
    }

}
unsigned OriginalInventory::quantity(unsigned item) const {unsigned count=0;for(const auto& stack:bag)if(stack.id==item)count+=stack.quantity;return count;}
bool OriginalInventory::add(unsigned item){
    if(!item||(item>368&&!registeredExtraItem(definitions,item)))throw std::runtime_error("Inventory item outside source table");
    for(auto& stack:bag)if(stack.id==item&&stack.quantity<99){++stack.quantity;return true;}
    for(auto& stack:bag)if(!stack.id){stack={uint16_t(item),1};return true;}
    return false;
}
bool OriginalInventory::consume(unsigned slot){auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;if(!--stack.quantity)stack.id=0;return true;}
void OriginalInventory::discard(unsigned slot){bag.at(slot)={};}
bool OriginalInventory::sort(){
    std::vector<unsigned> totals(std::max<size_t>(369,definitions.at("types").size()),0);for(const auto& stack:bag)totals.at(stack.id)+=stack.quantity;
    std::array<ItemStack,254> sorted{};unsigned slot=0;
    for(unsigned item=1;item<totals.size();++item)while(totals[item]){if(slot==sorted.size())return false;unsigned count=std::min(99u,totals[item]);sorted[slot++]={uint16_t(item),uint8_t(count)};totals[item]-=count;}
    bag=sorted;return true;
}
unsigned OriginalInventory::buyCapacity(unsigned item) const {
    if(!item||(item>352&&!registeredExtraItem(definitions,item)))return 0;
    for(const auto& stack:bag)if(stack.id==item)return uint8_t(99-stack.quantity);
    for(const auto& stack:bag)if(!stack.id)return 99;
    return 0;
}
bool OriginalInventory::buy(unsigned item,unsigned count,uint32_t& gold){
    if(!count||count>buyCapacity(item))return false;
    uint32_t cost=definitions.at("prices").at(item).get<unsigned>()*count;if(cost>gold)return false;
    for(auto& stack:bag)if(stack.id==item){stack.quantity=uint8_t(stack.quantity+count);gold-=cost;return true;}
    for(auto& stack:bag)if(!stack.id){stack={uint16_t(item),uint8_t(count)};gold-=cost;return true;}
    return false;
}
bool OriginalInventory::sell(unsigned slot,unsigned count,uint32_t& gold){
    auto& stack=bag.at(slot);if(!stack.id||(stack.id>352&&!registeredExtraItem(definitions,stack.id))||!count||count>stack.quantity)return false;
    uint32_t proceeds=(definitions.at("prices").at(stack.id).get<unsigned>()>>1)*count;
    gold+=proceeds;stack.quantity=uint8_t(stack.quantity-count);if(!stack.quantity)stack.id=0;return true;
}
bool OriginalInventory::eligible(unsigned actor,unsigned field,unsigned item) const {
    if(!characters->contains(actor)||field>=6||!item||item>368)return false;
    actor=equipmentActor(actor);
    unsigned category=definitions.at("equipment_categories").at(actor-1).at(field);
    if(!category||category>9)return false;
    const auto& range=definitions.at("category_ranges").at(category-1);
    if(item<range.at(0).get<unsigned>()||item>range.at(1).get<unsigned>())return false;
    unsigned bit=definitions.at("actor_classes").at(actor-1);
    return bool(definitions.at("types").at(item).get<unsigned>()&(1u<<bit));
}
bool OriginalInventory::canLearn(unsigned actor,unsigned tactic) const {
    if(!characters->contains(actor)||tactic>=definitions.at("tactic_compatibility").size())return false;
    const auto& definition=characters->at(actor);
    if(std::find(definition.excludedSkills.begin(),definition.excludedSkills.end(),tactic)!=definition.excludedSkills.end())return false;
    return bool(definitions.at("tactic_compatibility").at(tactic).get<unsigned>()&definition.tacticCompatibilityMask);
}
unsigned OriginalInventory::equipmentActor(unsigned characterId) const {
    return characters->at(characterId).equipmentProfile;
}
bool OriginalInventory::equip(OriginalCharacter& c,unsigned field,unsigned slot){
    auto& selected=bag.at(slot);if(!eligible(c.id,field,selected.id)||!selected.quantity)return false;
    auto candidate=*this;auto character=c;
    const auto replacement=selected.id;candidate.consume(slot);
    unsigned old=character.equipment.at(field);if(old&&!candidate.add(old))return false;
    character.equipment[field]=replacement;bag=candidate.bag;c=character;return true;
}
bool OriginalInventory::use(unsigned slot,OriginalCharacter& c){
    const auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;
    const unsigned item=stack.id;
    auto restore=[](uint16_t& value,uint16_t maximum,unsigned amount){unsigned next=uint16_t(value+amount);value=uint16_t(next>maximum?maximum:next);};
    constexpr unsigned hp[]={50,100,300,999},mp[]={40,80,100,999},both[]={100,300,999};
    if(item>=1&&item<=8){
        auto& value=item<=4?c.hp:c.mp;unsigned maximum=item<=4?c.maxHp:c.maxMp;
        if(value==maximum)return false;
        restore(value,uint16_t(maximum),item<=4?hp[item-1]:mp[item-5]);
    }else if(item>=9&&item<=11){if(c.hp==c.maxHp&&c.mp==c.maxMp)return false;restore(c.hp,c.maxHp,both[item-9]);restore(c.mp,c.maxMp,both[item-9]);}
    else if(item==47)c.maxHp=uint16_t(std::min(999u,unsigned(uint16_t(c.maxHp+50))));
    else if(item==48)c.maxMp=uint16_t(std::min(999u,unsigned(uint16_t(c.maxMp+20))));
    else return false;
    consume(slot);return true;
}
Json OriginalInventory::snapshot() const {Json stacks=Json::array();for(const auto& stack:bag)stacks.push_back({stack.id,stack.quantity});return {{"bag",stacks},{"keys",keys},{"collected",collected}};}
bool OriginalInventory::useTactic(OriginalCharacter& caster,unsigned skill,const std::vector<OriginalCharacter*>& targets){
    if(!skill||skill>5||targets.empty()||targets.size()>4||std::find(caster.tactics.begin(),caster.tactics.end(),skill)==caster.tactics.end())return false;
    unsigned cost=definitions.at("field_tactic_costs").at(skill);
    if((caster.mp&32768)||cost>caster.mp)return false;
    if(skill<=3&&targets.size()!=1)return false;
    if(std::none_of(targets.begin(),targets.end(),[](const auto* target){return target&&target->hp!=target->maxHp;}))return false;
    constexpr unsigned base[]={50,120,300,150,250};unsigned amount=uint16_t(caster.intelligence+base[skill-1]);
    if(skill>=4)amount/=unsigned(targets.size());
    for(auto* target:targets){if(!target)throw std::runtime_error("Missing field tactic recipient");unsigned next=uint16_t(target->hp+amount);target->hp=uint16_t(std::min(next,unsigned(target->maxHp)));}
    caster.mp=uint16_t(caster.mp-cost);return true;
}
void OriginalInventory::restore(const Json& j){
    auto read=[](const Json& v,uint64_t max){if(!v.is_number_integer()||(!v.is_number_unsigned()&&v.get<int64_t>()<0)||v.get<uint64_t>()>max)throw std::runtime_error("Invalid inventory save number");return v.get<uint64_t>();};
    if(j.at("bag").size()!=254||j.at("keys").size()!=36||j.at("collected").size()!=43)throw std::runtime_error("Inventory save shape mismatch");
    std::array<ItemStack,254> loaded{};std::array<uint8_t,36> loadedKeys{};std::array<uint32_t,43> loadedFlags{};
    for(unsigned i=0;i<254;++i){const auto& value=j.at("bag").at(i);if(value.size()!=2)throw std::runtime_error("Invalid item stack");loaded[i]={uint16_t(read(value.at(0),65535)),uint8_t(read(value.at(1),255))};if(loaded[i].id>368&&!registeredExtraItem(definitions,loaded[i].id))throw std::runtime_error("Unregistered resource item in save");if(bool(loaded[i].id)!=bool(loaded[i].quantity))throw std::runtime_error("Empty item stack identity mismatch");}
    for(unsigned i=0;i<36;++i)loadedKeys[i]=uint8_t(read(j.at("keys").at(i),255));
    for(unsigned i=0;i<43;++i)loadedFlags[i]=uint32_t(read(j.at("collected").at(i),0xffffffff));
    bag=loaded;keys=loadedKeys;collected=loadedFlags;
}
}
