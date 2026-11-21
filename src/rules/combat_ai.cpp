#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
std::optional<unsigned> OriginalCombatRules::chooseEnemyAction(CombatClock& clock,
    std::array<CombatUnit,8>& units,const std::array<CharacterCombatData,4>& party,
    std::array<uint8_t,8>& actions,uint8_t accumulator,uint8_t raster,uint8_t* decodeSeed) const {
    unsigned slot=4;
    while(slot<8&&(!clock.ready(slot)||clock.queued(slot)))++slot;
    if(slot==8)return std::nullopt;
    auto sample=[&](unsigned bound){
        if(!bound||bound>256)throw std::runtime_error("Invalid enemy decision bound");
        unsigned value=accumulator;
        for(unsigned i=0;i<512;++i){
            value=(value+raster+i)&255;
            if(value<bound){if(decodeSeed)*decodeSeed=uint8_t(i+1);return value;}
        }
        throw std::runtime_error("Enemy decision sampler did not converge");
    };
    auto& unit=units[slot];const auto& definition=enemy(unit.enemyId);
    const unsigned index=sample(20);
    unsigned action=data.at("enemy_ai_rows").at(definition.at("ai_group").get<unsigned>()).at(index);
    if(action==2){
        if(decodeSeed)*decodeSeed=0;
        if(!clock.allyCount||clock.allyCount>4)throw std::runtime_error("Invalid AI party count");
        unsigned levels=0;
        for(unsigned i=0;i<clock.allyCount;++i)if(!units[i].outOfFight())levels+=party[i].level;
        if(((levels/clock.allyCount)&255)<=definition.at("level").get<unsigned>())action=0;
    }else if(action>2){
        if(!unit.mp||unit.ailment.has(CombatStatus::Silence))action=0;
        else{
            const auto& skills=definition.at("skills");
            if(skills.empty())throw std::runtime_error("Enemy skill action has no skill list");
            unsigned selection=0;
            if(decodeSeed)*decodeSeed=uint8_t(unit.enemyId*4);
            if(skills.size()!=1)selection=sample(unsigned(skills.size()));
            unit.skill=skills.at(selection);
            if(data.at("skills").at(unit.skill).at("battle_mp_cost").get<unsigned>()>unit.mp)action=0;
        }
    }
    clock.select(slot,uint8_t(action),actions);
    return slot;
}
}
