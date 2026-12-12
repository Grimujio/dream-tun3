#include "tt/rules/combat.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
void CombatClock::step(std::array<CombatUnit,8>& units,BattleActions& actions){
    if(allyCount>4||enemyCount>4)throw std::runtime_error("Invalid combat roster size");
    if(halfTime&&menuOpen)return;
    for(unsigned side=0;side<2;++side){
        const unsigned count=side?enemyCount:allyCount;
        for(unsigned i=0;i<count;++i){
            const unsigned slot=side*4+i;
            if(paused(slot)||ready(slot))continue;
            auto& unit=units[slot];
            auto& fraction = fractions[slot];
            if(meters[slot] < fullMeter) {
                uint64_t advance = rates[slot];
                if(unit.haste) advance = advance * hastePercent / 100;
                if(unit.slow) advance = advance * slowPercent / 100;
                // One tick never adds more than a single displayed point.
                fraction += uint32_t(std::min<uint64_t>(advance, pointScale));
                while(fraction >= pointScale && meters[slot] < fullMeter) {
                    ++meters[slot];
                    fraction -= pointScale;
                }
            } else
                fraction = 0;
            if(meters[slot]<fullMeter)continue;
            if(unit.haste)--unit.haste;
            if(unit.slow)--unit.slow;
            auto& ailment=unit.ailment;
            if((side||!ailment.has(CombatStatus::Poison))&&ailment.present()&&ailment.tick()){
                if(ailment.has(CombatStatus::Confusion)){select(slot,BattleAttack{},actions);continue;}
                if(ailment.has(CombatStatus::Sleep)){
                    meters[slot]=0;
                    continue;
                }
            }
            markReady(slot);
        }
    }
}
bool CombatClock::select(unsigned slot,BattleAction action,BattleActions& actions){
    if(slot>=8)throw std::out_of_range("Combat action slot");
    if(queued(slot))return false;
    actions[slot]=action;
    selectedMask.set(slot);
    readyMask.set(slot);
    queueRanks[slot]=nextQueueRank++;
    return true;
}
std::optional<unsigned> CombatClock::acquire(){
    if(selectedMask.none())return std::nullopt;
    for(unsigned slot=0;slot<8;++slot){
        if(queueRanks[slot]!=1)continue;
        for(auto& rank:queueRanks)if(rank)--rank;
        --nextQueueRank;
        return slot;
    }
    return std::nullopt;
}
bool CombatClock::queueAlly(unsigned slot,BattleAction action,BattleActions& actions){
    if(slot>=4)throw std::out_of_range("Party command slot");
    if(!ready(slot))return false;
    if(!select(slot,action,actions))return false;
    const auto rank=readyRanks[slot];readyRanks[slot]=0;
    for(auto& other:readyRanks)if(rank<=other)--other;
    --nextReadyRank;
    return true;
}
void CombatClock::markReady(unsigned slot){
    if(ready(slot))return;
    if(slot<4)readyRanks[slot]=nextReadyRank++;
    readyMask.set(slot);
}
void CombatClock::complete(unsigned slot){
    selectedMask.reset(slot);
    readyMask.reset(slot);
    meters.at(slot) = 0;
    fractions.at(slot) = 0;
}
void CombatClock::adjustMeter(unsigned combatant,int points){
    auto& meter=meters.at(combatant);
    meter=uint8_t(std::clamp<int64_t>(int64_t(meter)+points,0,fullMeter));
}
void CombatClock::interrupt(unsigned slot){
    if(slot<4&&ready(slot)){
        auto rank=readyRanks[slot];
        if(rank){readyRanks[slot]=0;for(auto& other:readyRanks)if(rank<=other)--other;--nextReadyRank;}
    }
    if(queued(slot)){
        auto rank=queueRanks[slot];
        if(rank){queueRanks[slot]=0;for(auto& other:queueRanks)if(rank<=other)--other;--nextQueueRank;}
    }
    complete(slot);
}
void CombatClock::remove(unsigned slot){
    interrupt(slot);
    pause(slot);
}
}
