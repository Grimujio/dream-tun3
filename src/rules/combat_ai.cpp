#include "tt/rules/combat.hpp"
#include <stdexcept>

namespace tt {
std::optional<unsigned> OriginalCombatRules::chooseEnemyAction(CombatSetup& state, BattleActions& actions,
                                                               const CombatRandom& random,
                                                               std::optional<unsigned> blockedSlot) const {
    auto& clock=state.clock;
    auto& units=state.units;
    const auto& party=state.party;
    unsigned slot=4;
    while(slot < 8 && (!clock.ready(slot) || clock.queued(slot) || (blockedSlot && slot == *blockedSlot))) ++slot;
    if(slot==8)return std::nullopt;
    auto& unit=units[slot];const auto& definition=enemy(unit.enemyId);
    const unsigned roll=random.enemyDecision(100);
    EnemyDecision decision=EnemyDecision::Attack;
    if(roll<definition.ai.attack)decision=EnemyDecision::Attack;
    else if(roll<definition.ai.attack+definition.ai.wait)decision=EnemyDecision::Wait;
    else if(roll<definition.ai.attack+definition.ai.wait+definition.ai.escape)decision=EnemyDecision::Escape;
    else decision=EnemyDecision::Cast;
    BattleAction action=BattleAttack{};
    if(decision==EnemyDecision::Wait)action=BattleWait{};
    if(decision==EnemyDecision::Escape){
        if(!clock.allyCount||clock.allyCount>4)throw std::runtime_error("Invalid AI party count");
        unsigned levels=0;
        for(unsigned i=0;i<clock.allyCount;++i)if(!units[i].outOfFight())levels+=party[i].level;
        if(((levels/clock.allyCount)&255)>definition.level)action=BattleEscape{};
    }else if(decision==EnemyDecision::Cast&&unit.mp&&!unit.ailment.has(CombatStatus::Silence)){
        const auto& skills=definition.skills;
        if(skills.empty())throw std::runtime_error("Enemy skill action has no skill list");
        const unsigned id=skills.at(skills.size()==1?0:random.enemyDecision(unsigned(skills.size())));
        if(combat_traits::tacticMpCost(state,*catalog,slot,skill(id).mpCost)<=unit.mp&&
           !skillTargetPolicy(id).candidates(state,slot).empty())
            action=BattleSkill{BattleSkillKind::Tactic,id,std::nullopt};
    }
    clock.select(slot,action,actions);
    return slot;
}
}
