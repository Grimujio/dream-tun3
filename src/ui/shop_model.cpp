#include "tt/world/session.hpp"

#include <algorithm>
#include <stdexcept>

namespace tt {
ShopPresentation WorldSession::shopPresentation() const {
    ShopPresentation result;
    result.state=interactions.shopState();
    result.gold=gold;
    result.frame=frame;
    result.labels = &economy.labels();

    if(result.state.upgrade && result.state.stage != ShopStage::Action) {
        const auto targets = interactions.upgradeTargets();
        for(const auto& target : targets) {
            const unsigned item = target.bagEntry
                                      ? bagEntry(target.bagEntry->slot).item
                                      : roster.character(target.wearer).equipment[equipmentSlotIndex(target.slot)];
            if(const auto* definition = inventory.itemDefinition(item))
                result.upgradeRows.push_back({ item, *definition, target.wearer });
        }
        result.donors =
            economy.idleUpgrades(inventory,
                                 targets.empty() ? EquipmentUpgradeTarget{}
                                                 : targets.at(std::min<size_t>(result.state.row, targets.size() - 1)),
                                 &roster);
        if(result.state.donorRow < result.donors.size()) result.donor = result.donors[result.state.donorRow];
        if(result.state.row < targets.size()) {
            const auto& target = targets[result.state.row];
            if(const auto quote = economy.quoteUpgrade(target, inventory, &roster)) {
                const unsigned baseId = equipmentBaseId(quote->item);
                result.upgradeQuote = *quote;
                result.upgradeCurrent = *inventory.itemDefinition(quote->item);
                result.upgradeNext = *inventory.itemDefinition(upgradedEquipmentId(baseId, quote->destTier));
                if(result.donor) {
                    result.inheritQuote =
                        economy.quoteUpgrade(target, inventory, &roster, result.donor, result.state.upgradeTier);
                    if(result.inheritQuote)
                        result.upgradeDestination =
                            *inventory.itemDefinition(upgradedEquipmentId(baseId, result.inheritQuote->destTier));
                }
            }
        }
        return result;
    }

    for(unsigned rowId:interactions.shopRows()){
        const unsigned item=result.state.sell?bagEntry(rowId).item:rowId;
        if(const auto* definition=inventory.itemDefinition(item))
            result.rows.push_back({item,*definition});
        else result.rows.push_back({item,std::nullopt});
    }
    result.selected=interactions.shopItem();
    result.price=interactions.shopPrice();
    result.selectedQuantity=result.selected?inventory.quantity(result.selected):0;
    const auto* selectedDef=result.selected?inventory.itemDefinition(result.selected):nullptr;
    if(selectedDef)result.selectedDefinition=*selectedDef;

    const bool showHighlight=result.state.stage!=ShopStage::Action&&selectedDef!=nullptr;
    result.actors.resize(roster.formationCapacity());
    for(size_t seat=0;seat<result.actors.size();++seat){
        auto& actor=result.actors[seat];
        actor.present=formalCharacter(seat)!=nullptr;
        actor.sprite=formalSprite(seat);
        if(!actor.present||!showHighlight)continue;
        const auto recipient=rewardRecipient(seat,false);
        if(!recipient)continue;
        if(!selectedDef->isEquipment()){
            actor.highlighted=true;
            continue;
        }
        const auto selectedSlot = selectedDef->equipmentSlot();
        if(!selectedSlot) continue;
        const unsigned slot = unsigned(equipmentSlotIndex(*selectedSlot));
        actor.highlighted = inventory.eligible(recipient, *selectedSlot, result.selected);
        if(!actor.highlighted)continue;
        const auto& equipment=formalCharacter(seat)->equipment;
        if(slot==0){
            if(result.selected==equipment[0]){
                actor.comparison=ShopComparison::Same;
                continue;
            }
            const auto* currentDef=equipment[0]?inventory.itemDefinition(equipment[0]):nullptr;
            const int value=selectedDef->attack;
            const int current=currentDef?currentDef->attack:0;
            actor.comparison=value==current?ShopComparison::Same:
                value>current?ShopComparison::Increase:ShopComparison::Decrease;
        } else if(slot == 2) {
            const auto* currentDef = equipment[slot] ? inventory.itemDefinition(equipment[slot]) : nullptr;
            const int value = int(selectedDef->magicDefense);
            const int current = currentDef ? int(currentDef->magicDefense) : 0;
            actor.comparison = value == current  ? ShopComparison::Same
                               : value > current ? ShopComparison::Increase
                                                 : ShopComparison::Decrease;
        } else if(slot <= 3) {
            const auto* currentDef=equipment[slot]?inventory.itemDefinition(equipment[slot]):nullptr;
            const int value=selectedDef->defense;
            const int current=currentDef?currentDef->defense:0;
            actor.comparison=value==current?ShopComparison::Same:
                value>current?ShopComparison::Increase:ShopComparison::Decrease;
        } else {
            if(result.selected!=equipment[4]&&result.selected!=equipment[5])continue;
            actor.comparison=ShopComparison::Same;
        }
    }

    result.firstMaterials=craftingMaterials();
    result.secondMaterials=craftingMaterials(result.state.firstMaterial);
    for(unsigned item:result.firstMaterials)
        result.firstQuantities.push_back(craftingMaterialQuantity(item));
    for(unsigned item:result.secondMaterials)
        result.secondQuantities.push_back(craftingMaterialQuantity(item,result.state.firstMaterial));
    if(const auto* found=economy.recipeForPair(result.state.firstMaterial,result.state.secondMaterial)){
        result.recipe=*found;
        if(const auto* productDef=inventory.itemDefinition(found->product.item))
            result.recipeProduct=*productDef;
    }
    return result;
}
}
