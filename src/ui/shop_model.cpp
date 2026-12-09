#include "tt/world/session.hpp"

#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
std::vector<uint32_t> labelGlyphs(const Json& row) {
    if(!row.is_array()) throw std::runtime_error("Invalid shop label");
    std::vector<uint32_t> result;
    result.reserve(row.size());
    for(const auto& glyph : row) {
        if(!glyph.is_number_integer()) throw std::runtime_error("Invalid shop label");
        result.push_back(glyph.get<uint32_t>());
    }
    return result;
}
} // namespace
ShopPresentation WorldSession::shopPresentation() const {
    ShopPresentation result;
    result.state=interactions.shopState();
    result.gold=gold;
    result.frame=frame;
    const auto& text = economy.labels();
    result.labels.forge = labelGlyphs(text.at("forge"));
    result.labels.cost = labelGlyphs(text.at("cost"));
    result.labels.materialOne = labelGlyphs(text.at("material_one"));
    result.labels.materialTwo = labelGlyphs(text.at("material_two"));
    result.labels.result = labelGlyphs(text.at("result"));
    result.labels.attack = labelGlyphs(text.at("attack"));
    result.labels.defense = labelGlyphs(text.at("defense"));
    result.labels.intelligence = labelGlyphs(text.at("intelligence"));
    result.labels.speed = labelGlyphs(text.at("speed"));
    result.labels.execute = labelGlyphs(text.at("execute"));
    result.labels.cancel = labelGlyphs(text.at("cancel"));
    result.labels.craftHint = labelGlyphs(text.at("craft_hint"));
    result.labels.confirm = labelGlyphs(text.at("confirm"));
    result.labels.success = labelGlyphs(text.at("success"));
    result.labels.missing = labelGlyphs(text.at("missing"));
    result.labels.poor = labelGlyphs(text.at("poor"));
    result.labels.full = labelGlyphs(text.at("full"));
    result.labels.invalid = labelGlyphs(text.at("invalid"));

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
        }else if(slot<=3){
            const auto* currentDef=equipment[slot]?inventory.itemDefinition(equipment[slot]):nullptr;
            const int value=selectedDef->defense;
            const int current=currentDef?currentDef->defense:0;
            actor.comparison=value==current?ShopComparison::Same:
                value>current?ShopComparison::Increase:ShopComparison::Decrease;
        }else{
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
