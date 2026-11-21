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
std::optional<unsigned> OriginalCombatRules::chooseEnemyAction(CombatSetup& state,BattleActions& actions,
                                                               const CombatRandom& random) const {
    auto& clock=state.clock;
    auto& units=state.units;
    const auto& party=state.party;
    unsigned slot=4;
    while(slot<8&&(!clock.ready(slot)||clock.queued(slot)))++slot;
    if(slot==8)return std::nullopt;
    auto& unit=units[slot];const auto& definition=enemy(unit.enemyId);
    const unsigned index=random.enemyDecision(20);
    const auto decision=decodeEnemyDecision(data.at("enemy_ai_rows").at(definition.at("ai_group").get<unsigned>()).at(index));
    BattleAction action=BattleAttack{};
    if(decision==EnemyDecision::Wait)action=BattleWait{};
    if(decision==EnemyDecision::Escape){
        if(!clock.allyCount||clock.allyCount>4)throw std::runtime_error("Invalid AI party count");
        unsigned levels=0;
        for(unsigned i=0;i<clock.allyCount;++i)if(!units[i].outOfFight())levels+=party[i].level;
        if(((levels/clock.allyCount)&255)>definition.at("level").get<unsigned>())action=BattleEscape{};
    }else if(decision==EnemyDecision::Cast&&unit.mp&&!unit.ailment.has(CombatStatus::Silence)){
        const auto& skills=definition.at("skills");
        if(skills.empty())throw std::runtime_error("Enemy skill action has no skill list");
        const unsigned id=skills.at(skills.size()==1?0:random.enemyDecision(unsigned(skills.size())));
        if(data.at("skills").at(id).at("battle_mp_cost").get<unsigned>()<=unit.mp&&
           !skillTargetPolicy(id).candidates(state,slot).empty())
            action=BattleSkill{BattleSkillKind::Tactic,id,std::nullopt};
    }
    clock.select(slot,action,actions);
    return slot;
}
}
