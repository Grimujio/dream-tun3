#include "tt/world/session.hpp"

#include <algorithm>

namespace tt {
ShopPresentation WorldSession::shopPresentation() const {
    ShopPresentation result;
    result.state=interactions.shopState();
    result.gold=gold;
    result.frame=frame;
    result.labels=economy.labels();

    for(unsigned rowId:interactions.shopRows()){
        const unsigned item=result.state.sell?bagEntry(rowId).item:rowId;
        if(const auto* definition=inventory.itemDefinition(item))
            result.rows.push_back({item,*definition});
        else result.rows.push_back({item,std::nullopt});
    }
    result.selected=interactions.shopItem();
    result.price=interactions.shopPrice();
    result.selectedQuantity=result.selected?inventory.quantity(result.selected):0;

    const unsigned mask=result.state.stage==ShopStage::Action||!result.selected?0:
        result.selected<=48?127:
        result.selected<=352?resources.json("original_interface.json").at("shop")
            .at("definitions").at(result.selected*12+11).get<unsigned>():0;
    const auto& shop=resources.json("original_interface.json").at("shop");
    const auto defense=[&](unsigned item){
        return shop.at("definitions").at(item*12+2).get<unsigned>()*256+
               shop.at("definitions").at(item*12+3).get<unsigned>();
    };
    for(size_t seat=0;seat<result.actors.size();++seat){
        auto& actor=result.actors[seat];
        actor.present=formalCharacter(seat)!=nullptr;
        actor.sprite=formalSprite(seat);
        if(!actor.present)continue;
        const auto recipient=rewardRecipient(seat,false);
        if(!recipient)continue;
        const unsigned profile=inventory.equipmentActor(recipient);
        actor.highlighted=profile<=32&&(mask&(1u<<(profile-1)))!=0;
        if(!actor.highlighted||result.selected<=48||result.selected>352)continue;
        const auto& equipment=formalCharacter(seat)->equipment;
        unsigned value=result.selected,current=equipment[0];
        if(result.selected>176&&result.selected<=336){
            const unsigned field=result.selected<=240?1:result.selected<=288?2:3;
            value=defense(result.selected);
            current=defense(equipment[field]);
        }else if(result.selected>336){
            if(result.selected!=equipment[4]&&result.selected!=equipment[5])continue;
            current=result.selected;
        }
        actor.comparison=value==current?ShopComparison::Same:
            value>current?ShopComparison::Increase:ShopComparison::Decrease;
    }

    result.firstMaterials=craftingMaterials();
    result.secondMaterials=craftingMaterials(result.state.firstMaterial);
    for(unsigned item:result.firstMaterials)
        result.firstQuantities.push_back(craftingMaterialQuantity(item));
    for(unsigned item:result.secondMaterials)
        result.secondQuantities.push_back(craftingMaterialQuantity(item,result.state.firstMaterial));
    if(const auto* found=economy.recipeForPair(result.state.firstMaterial,result.state.secondMaterial))
        result.recipe=*found;
    return result;
}
}
