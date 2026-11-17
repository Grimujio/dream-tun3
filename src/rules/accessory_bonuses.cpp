#include "tt/rules/accessory_bonuses.hpp"
#include "tt/original_combat.hpp"
namespace tt {
AccessoryBonuses accessoryBonuses(const OriginalCharacter& character){
    AccessoryBonuses total;
    for(unsigned slot=4;slot<6;++slot)switch(character.equipment[slot]){
        case 337:total.intelligence+=10;break;
        case 339:total.attack+=10;break;
        case 340:total.speed+=20;break;
        case 341:total.defense+=10;break;
        case 342:total.defense+=20;break;
        case 348:++total.periodReduction;break;
        default:break;
    }
    return total;
}
}
