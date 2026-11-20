#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void FieldInteraction::treasureStep(){
    if(treasure.stage==TreasureStage::Recipient){
        if(pressed&3){treasure.recipient=(treasure.recipient+((pressed&1)?3:1))%4;world.requestAudio(0x806c);return;}
        if(pressed&64){
            if(world.claimReward(treasure.reward,treasureCharacter(treasure.recipient),
                treasure.collectWorldTreasure&&!treasure.fromBackup)){treasure.stage=TreasureStage::Notice;close();world.eventReady=true;world.requestAudio(0x806b);}
            else{treasure.notice="这名武将不能学习、已经学会，或计策栏已满。";world.requestAudio(0x807e);}return;
        }
        if((pressed&16)&&!treasure.fromBackup){close();world.eventReady=true;world.requestAudio(0x806b);}
    }else if(pressed&64){close();world.eventReady=true;}
}
}
