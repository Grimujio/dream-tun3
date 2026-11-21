#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
namespace {
enum class EnemyDecision {Attack,Wait,Escape,Cast};
EnemyDecision decodeEnemyDecision(unsigned entry){
    switch(entry){
    case 0:return EnemyDecision::Attack;
    case 1:return EnemyDecision::Wait;
    case 2:return EnemyDecision::Escape;
    case 3:return EnemyDecision::Cast;
    }
    throw std::runtime_error("Invalid enemy decision");
}
}
std::optional<unsigned> OriginalCombatRules::chooseEnemyAction(CombatClock& clock,
    std::array<CombatUnit,8>& units,const std::array<CharacterCombatData,4>& party,
    BattleActions& actions,uint8_t accumulator,uint8_t raster,uint8_t* decodeSeed) const {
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
    const auto decision=decodeEnemyDecision(data.at("enemy_ai_rows").at(definition.at("ai_group").get<unsigned>()).at(index));
    BattleAction action=BattleAttack{};
    if(decision==EnemyDecision::Wait)action=BattleWait{};
    if(decision==EnemyDecision::Escape){
        if(decodeSeed)*decodeSeed=0;
        if(!clock.allyCount||clock.allyCount>4)throw std::runtime_error("Invalid AI party count");
        unsigned levels=0;
        for(unsigned i=0;i<clock.allyCount;++i)if(!units[i].outOfFight())levels+=party[i].level;
        if(((levels/clock.allyCount)&255)>definition.at("level").get<unsigned>())action=BattleEscape{};
    }else if(decision==EnemyDecision::Cast&&unit.mp&&!unit.ailment.has(CombatStatus::Silence)){
        const auto& skills=definition.at("skills");
        if(skills.empty())throw std::runtime_error("Enemy skill action has no skill list");
        if(decodeSeed)*decodeSeed=uint8_t(unit.enemyId*4);
        const unsigned id=skills.at(skills.size()==1?0:sample(unsigned(skills.size())));
        if(data.at("skills").at(id).at("battle_mp_cost").get<unsigned>()<=unit.mp)
            action=BattleSkill{BattleSkillKind::Tactic,id,std::nullopt};
    }
    clock.select(slot,action,actions);
    return slot;
}
}
