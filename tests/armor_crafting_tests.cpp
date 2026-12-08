#include "tt/inventory/economy.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/core/resource_bundle.hpp"
#include "inventory_fixture.hpp"
#include <iostream>

using tt::test::fillInventorySlots;
using tt::test::installInventorySlots;
using tt::test::overlayInventorySlots;

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected current compiled content");tt::Content content(tt::fs::u8path(argv[1]));
    tt::Economy economy(content);tt::OriginalCombatRules rules(content.combatCatalog());tt::OriginalInventory inventory(content);
    tt::PartyRoster party(rules);party.recruit(1);
    {
        const auto partyBefore = party.encode();
        const auto inventoryBefore = inventory.snapshot();
        const auto before = party.character(1);
        const auto previousHp = rules.equipment(before.equipment[2]).maxHp;
        const auto replacementHp = rules.equipment(242).maxHp;
        installInventorySlots(inventory, { { 0, { 242, 1 } }, { 1, { 241, 1 } } });
        check(party.changeEquipment(inventory, 1, 2, inventory.referenceAt(0)), "HP armor fixture was rejected");
        const auto after = party.character(1);
        check(after.maxHp == before.maxHp - previousHp + replacementHp, "Equipping armor did not move maximum HP");
        check(after.hp == before.hp - previousHp + replacementHp, "Equipping armor did not preserve missing HP");
        check(rules.equipment(242).defense == 0 &&
                  rules.equipmentStats(after).defense == rules.equipmentStats(before).defense,
              "Armor still contributes defense");
        check(party.changeEquipment(inventory, 1, 2, inventory.referenceAt(1)), "HP armor could not be swapped back");
        check(party.character(1).maxHp == before.maxHp, "Swapping HP armor did not restore its maximum HP");
        party.decode(partyBefore);
        inventory.restore(inventoryBefore);
    }
    const auto itemsDoc=tt::ResourceBundle(content.root).json("items.json");
    std::vector<tt::Json> customItems;
    for(const auto& item:itemsDoc.at("items"))if(item.at("id").get<unsigned>()>=369)customItems.push_back(item);
    check(economy.recipes().size()==42&&customItems.size()==42,"Production design is incomplete");
    unsigned crafted=0;
    for(const auto& recipe:economy.recipes()){
        installInventorySlots(inventory,{});uint32_t gold=20000;
        check(inventory.transact({},recipe.materials,0,gold)==tt::InventoryResult::Success,"Cannot prepare authored materials");
        const auto roster=party.encode();
        auto missing=inventory;
        for(unsigned i=0;i<recipe.materials.front().quantity;++i){
            unsigned slot=0;for(const auto& entry:missing.entries())if(entry.item==recipe.materials.front().item){slot=entry.slot;break;}
            missing.consume(slot);
        }
        const auto shortage=missing.snapshot();
        check(economy.craft(recipe.id,missing,gold,&party)==tt::InventoryResult::MissingItems,"Incomplete authored recipe was accepted");
        check(missing.snapshot()==shortage&&gold==20000&&party.encode()==roster,"Rejected authored recipe changed state");
        check(economy.craftPair(recipe.materials[1].item,recipe.materials[0].item,inventory,gold,&party)==tt::InventoryResult::Success,"Authored recipe failed in reverse order");
        check(inventory.quantity(recipe.product.item)==1&&gold==20000-recipe.gold,"Authored product count or fee incorrect");
        for(const auto& cost:recipe.materials)check(inventory.quantity(cost.item)==0,"Authored crafting left unconsumed input");
        unsigned slot=0;for(const auto& entry:inventory.entries())if(entry.item==recipe.product.item){slot=entry.slot;break;}
        unsigned field=0;
        while(field<party.character(1).equipment.size()&&!inventory.eligible(1,field,recipe.product.item))++field;
        check(field<6,"New armor has no explicit equipment slot");
        check(party.changeEquipment(inventory,1,field,inventory.referenceAt(slot))&&
              party.character(1).equipment[field]==recipe.product.item,"Forged armor cannot be equipped");
        tt::PartyRoster restored(rules);restored.decode(party.encode());
        check(restored.character(1).equipment[field]==recipe.product.item,"Forged equipment identity lost in roster restore");
        // Return to the original roster so each recipe gets an independent equipment/material state.
        party.decode(roster);++crafted;
    }
    for(const auto& item:customItems){
        const auto id=item.at("id").get<unsigned>();
        const auto* def=inventory.itemDefinition(id);
        check(def&&def->isEquipment(),"Custom armor missing from item catalog");
        const auto field=def->equipmentSlot();
        auto character=rules.createCharacter(1);character.equipment={};character.equipment[field]=uint16_t(id);
        check(inventory.eligible(1,field,id)&&!inventory.eligible(1,0,id),"New armor slot compatibility is incorrect");
        const auto effect=rules.equipment(id).passive;
        check(rules.equipmentEffect(character,effect)==item.at("passive").at("percent").get<unsigned>(),"New armor passive is not live");
        auto flat=character;flat.equipment={};
        flat.speed=uint16_t(int(flat.speed)+item.at("speed").get<int>());
        tt::CombatUnit unit;unit.ally=unit.active=true;unit.hp=character.hp;
        check(rules.atbPeriod(&character,unit)==rules.atbPeriod(&flat,unit),"New armor speed was not used by the battle clock");
        flat=character;flat.equipment={};flat.intelligence=uint16_t(int(flat.intelligence)+item.at("intelligence").get<int>());
        check(rules.spellAmounts(1,unit,&character,{unit},{character}).perTarget==rules.spellAmounts(1,unit,&flat,{unit},{flat}).perTarget,"New armor intelligence was not used by spell amounts");
        if(def->type == tt::ItemType::Armor || def->type == tt::ItemType::Helmet) {
            check(item.at("defense").get<unsigned>() == 0, "Armor/helmet defense was not cleared");
            check(rules.equipmentStats(character).maxHp == item.at("max_hp").get<unsigned>(),
                  "Armor/helmet maximum HP is not live");
        } else {
            flat = character;
            flat.equipment = {};
            flat.defense = uint16_t(flat.defense + item.at("defense").get<unsigned>());
            tt::AttackScratch geared;
            geared.hit = true;
            geared.power = 600;
            tt::AttackScratch equivalent = geared;
            tt::CombatRandom one{}, two{};
            auto defender = unit, control = unit;
            rules.damage(defender, &character, one.attack(), geared);
            rules.damage(control, &flat, two.attack(), equivalent);
            check(geared.damage == rules.equipmentDamage(character, unit.hp, equivalent.damage, false),
                  "Equipment defense did not reach physical damage calculation");
        }
        character.equipment[field]=0;check(!rules.equipmentEffect(character,effect),"Unequipping armor retained passive");
    }
    // An equipped mount is consumed only when the other input, capacity and fee fit.
    installInventorySlots(inventory,{});uint32_t gold=10000;
    check(inventory.add(254),"Horse fixture input failed");
    check(inventory.add(351),"Equipped mount fixture input failed");
    unsigned mountSlot=0;for(const auto& entry:inventory.entries())if(entry.item==351){mountSlot=entry.slot;break;}
    check(party.changeEquipment(inventory,1,4,inventory.referenceAt(mountSlot)),"Equipped mount fixture rejected");
    check(economy.materialQuantity(351,inventory,&party)==1,"Equipped mount not visible to recipe");
    check(economy.craftPair(351,254,inventory,gold,&party)==tt::InventoryResult::Success,"Equipped mount recipe failed");
    check(!party.character(1).equipment[4]&&inventory.quantity(381)==1&&!inventory.quantity(351),"Mount was not consumed/unequipped exactly once");
    fillInventorySlots(inventory,1,99);overlayInventorySlots(inventory,{{0,{254,99}}});
    installInventorySlots(inventory,{});
    check(inventory.add(351),"Second equipped mount fixture input failed");
    check(party.changeEquipment(inventory,1,4,inventory.referenceAt(0)),"Second equipped mount fixture rejected");
    fillInventorySlots(inventory,1,99);overlayInventorySlots(inventory,{{0,{254,99}}});
    const auto before=inventory.snapshot(),roster=party.encode();
    check(economy.craftPair(254,351,inventory,gold,&party)==tt::InventoryResult::Full,"Full horse recipe was accepted");
    check(inventory.snapshot()==before&&party.encode()==roster&&gold==8600,"Failed horse recipe lost equipped mount/materials");
    installInventorySlots(inventory,{});inventory.add(369);const auto stock=inventory.snapshot();
    check(inventory.removeForSale(inventory.referenceAt(0),1)!=tt::InventoryResult::Success&&inventory.snapshot()==stock,"Undefined new armor sale price destroyed stock");
    std::cout<<"PASS "<<crafted<<" production recipes, 42 armor identities/passives, equipped mount inheritance and atomic rejection\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
