#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void FieldInteraction::treasureStep(InputActions pressed){
    if(treasure.stage==TreasureStage::Recipient){
        if(pressed.any(verticalActions)){treasure.recipient=(treasure.recipient+(pressed.has(InputAction::North)?3:1))%4;world.playFieldSound(0x806c);return;}
        if(pressed.has(InputAction::Confirm)){
            if(world.claimReward(treasure.reward,treasureCharacter(treasure.recipient),
                treasure.collectWorldTreasure&&!treasure.fromBackup)){treasure.stage=TreasureStage::Notice;close();world.playFieldSound(0x806b);}
            else{treasure.notice="这名武将不能学习、已经学会，或计策栏已满。";world.playFieldSound(0x807e);}return;
        }
        if(pressed.has(InputAction::Cancel)&&!treasure.fromBackup){close();world.playFieldSound(0x806b);}
    }else if(pressed.has(InputAction::Confirm)){close();}
}
}
