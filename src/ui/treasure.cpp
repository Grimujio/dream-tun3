#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
bool FieldInteraction::awardTreasure(unsigned argument,unsigned recipient){
    auto candidate=world.roster.snapshot();const unsigned id=argument&4095;
    const auto oldBag=world.inventory.bag;const auto oldKeys=world.inventory.keys;const auto oldCollected=world.inventory.collected;const auto oldGold=world.gold;
    try{
        bool success=false;
        if(argument&0x1000)success=world.inventory.add(id);
        else if(argument&0x2000){
            if(recipient>=4)return false;
            const auto characterId=treasureCharacter(recipient);
            if(!characterId || id>=256)return false;
            const auto found=candidate.records.find(characterId);
            if(found==candidate.records.end() || !world.inventory.canLearn(characterId,id))return false;
            auto& tactics=found->second.tactics;if(std::find(tactics.begin(),tactics.end(),id)!=tactics.end())return false;
            const auto empty=std::find(tactics.begin(),tactics.end(),0);if(empty==tactics.end())return false;*empty=uint8_t(id);success=true;
        }else if(argument&0x4000){world.gold+=world.inventory.definitions.at("cash_rewards").at(id).get<unsigned>();success=true;}
        else{
            if(!id||id>9)throw std::runtime_error("Key treasure outside source name table");
            const auto empty=std::find(world.inventory.keys.begin(),world.inventory.keys.end(),0);
            if(empty==world.inventory.keys.end())return false;
            *empty=uint8_t(id);success=true;
        }
        if(success){
            for(const auto& object:world.inventory.definitions.at("treasures").at("objects"))if(treasure.collectWorldTreasure&&!treasure.fromBackup&&object.at("map_id")==world.mapId&&object.at("cell_index")==world.interactionCell){
                world.inventory.collected.at(object.at("collection_group").get<unsigned>())|=1u<<object.at("collection_bit").get<unsigned>();break;
            }
            world.roster.restore(std::move(candidate));world.applyProgress();
        }
        return success;
    }catch(...){world.inventory.bag=oldBag;world.inventory.keys=oldKeys;world.inventory.collected=oldCollected;world.gold=oldGold;throw;}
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
