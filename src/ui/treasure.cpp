#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
bool FieldInteraction::awardTreasure(unsigned argument,unsigned recipient){
    const auto oldRoster=world.roster.snapshot();auto candidate=oldRoster;
    const auto oldInventory=world.inventory;auto candidateInventory=oldInventory;
    const auto oldGold=world.gold;auto candidateGold=oldGold;
    const unsigned id=argument&4095;
    try{
        bool success=false;
        if(argument&0x1000)success=candidateInventory.add(id);
        else if(argument&0x2000){
            if(recipient>=4)return false;
            const auto characterId=treasureCharacter(recipient);
            if(!characterId || id>=256)return false;
            const auto found=candidate.records.find(characterId);
            if(found==candidate.records.end() || !candidateInventory.canLearn(characterId,id))return false;
            auto& tactics=found->second.tactics;if(std::find(tactics.begin(),tactics.end(),id)!=tactics.end())return false;
            const auto empty=std::find(tactics.begin(),tactics.end(),0);if(empty==tactics.end())return false;*empty=uint8_t(id);success=true;
        }else if(argument&0x4000){candidateGold+=candidateInventory.definitions.at("cash_rewards").at(id).get<unsigned>();success=true;}
        else success=candidateInventory.addKey(id);
        if(success){
            if(treasure.collectWorldTreasure&&!treasure.fromBackup)
                candidateInventory.collectWorldTreasure(world.mapId,world.interactionCell);
            world.inventory=std::move(candidateInventory);
            world.gold=candidateGold;
            world.roster.restore(std::move(candidate));
            world.applyProgress();
        }
        return success;
    }catch(...){world.inventory=oldInventory;world.gold=oldGold;world.roster.restore(oldRoster);throw;}
}
void FieldInteraction::treasureStep(){
    if(treasure.stage==TreasureStage::Recipient){
        if(pressed&3){treasure.recipient=(treasure.recipient+((pressed&1)?3:1))%4;world.requestAudio(0x806c);return;}
        if(pressed&64){
            if(awardTreasure(treasure.argument,treasure.recipient)){treasure.stage=TreasureStage::Notice;close();world.eventReady=true;world.requestAudio(0x806b);}
            else{treasure.notice="这名武将不能学习、已经学会，或计策栏已满。";world.requestAudio(0x807e);}return;
        }
        if((pressed&16)&&!treasure.fromBackup){close();world.eventReady=true;world.requestAudio(0x806b);}
    }else if(pressed&64){close();world.eventReady=true;}
}
}
