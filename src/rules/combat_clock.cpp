#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
void CombatClock::step(std::array<CombatUnit,8>& units,std::array<uint8_t,8>& actions){
    if(allyCount>4||enemyCount>4)throw std::runtime_error("Invalid combat roster size");
    if(!initialized){delays=periods;initialized=true;}
    if(halfTime&&menuOpen)return;
    for(unsigned side=0;side<2;++side){
        const unsigned count=side?enemyCount:allyCount;
        for(unsigned i=0;i<count;++i){
            const unsigned slot=side*4+i,bit=1u<<slot;
            if((disabledMask|readyMask)&bit)continue;
            if(--delays[slot])continue;
            auto& unit=units[slot];
            delays[slot]=periods[slot];
            if(unit.slow)delays[slot]=uint8_t(delays[slot]+8);
            if(unit.haste){
                delays[slot]=uint8_t(delays[slot]-8);
                if(!delays[slot]||(delays[slot]&128))delays[slot]=1;
            }
            if(++meters[slot]<33)continue;
            if(unit.haste)--unit.haste;
            if(unit.slow)--unit.slow;
            if((side||!(unit.flags&4))&&unit.statusTurns){
                if(!--unit.statusTurns){unit.flags&=0xe0;unit.statusFrame=0;}
                else if(!(unit.flags&(side?0x16:0x12))){
                    if(unit.flags&8){select(slot,0,actions);continue;}
                    meters[slot]=0;
                    continue;
                }
            }
            if(!side)readyRanks[slot]=nextReadyRank++;
            readyMask|=uint8_t(bit);
        }
    }
}
bool CombatClock::select(unsigned slot,uint8_t action,std::array<uint8_t,8>& actions){
    if(slot>=8)throw std::out_of_range("Combat action slot");
    const uint8_t bit=uint8_t(1u<<slot);
    if(selectedMask&bit)return false;
    actions[slot]=action;
    selectedMask|=bit;
    readyMask|=bit;
    queueRanks[slot]=nextQueueRank++;
    return true;
}
std::optional<unsigned> CombatClock::acquire(){
    if(!selectedMask)return std::nullopt;
    for(unsigned slot=0;slot<8;++slot){
        if(queueRanks[slot]!=1)continue;
        for(auto& rank:queueRanks)if(rank)--rank;
        --nextQueueRank;
        return slot;
    }
    return std::nullopt;
}
bool CombatClock::queueAlly(unsigned slot,uint8_t action,std::array<uint8_t,8>& actions){
    if(slot>=4)throw std::out_of_range("Party command slot");
    if(!(readyMask&(1u<<slot)))return false;
    if(!select(slot,action,actions))return false;
    const auto rank=readyRanks[slot];readyRanks[slot]=0;
    for(auto& other:readyRanks)if(rank<=other)--other;
    --nextReadyRank;
    return true;
}
void CombatClock::remove(unsigned slot){
    if(slot>=8)throw std::out_of_range("Removed combat slot");
    const auto bit=uint8_t(1u<<slot);
    if(slot<4&&(readyMask&bit)){
        auto rank=readyRanks[slot];
        if(rank){readyRanks[slot]=0;for(auto& other:readyRanks)if(rank<=other)--other;--nextReadyRank;}
    }
    readyMask&=uint8_t(~bit);disabledMask|=bit;meters[slot]=0;delays[slot]=periods[slot];
    if(selectedMask&bit){
        selectedMask&=uint8_t(~bit);auto rank=queueRanks[slot];
        if(rank){queueRanks[slot]=0;for(auto& other:queueRanks)if(rank<=other)--other;--nextQueueRank;}
    }
}
}
