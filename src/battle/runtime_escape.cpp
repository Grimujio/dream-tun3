#include "tt/original_battle.hpp"

namespace tt {
bool OriginalBattle::tryEscape(unsigned actor)const{
    const auto& unit=state.units[actor];auto opponents=living(!unit.ally);if(opponents.empty())return false;unsigned sum=0;
    if(unit.ally){for(auto slot:opponents)sum=(sum+rules.enemy(state.units[slot].enemyId).at("level").get<unsigned>())&255;sum/=unsigned(opponents.size());}
    else{for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight())sum+=state.party[i].level;sum/=state.clock.allyCount;}
    unsigned level=unit.ally?state.party[actor].level:rules.enemy(unit.enemyId).at("level").get<unsigned>();return rules.escapeRoll(level,sum,0,random,random.accumulator);
}
void OriginalBattle::stepEscape(unsigned actor){
    auto& unit=state.units[actor];
    const bool enemy=!unit.ally;
    switch(currentActionStage){
    case BattleActionStage::EscapeWindup:
        if(++actionFrames==10){
            view.resultNotice(BattleNotice::EscapeAttempt,0,0,0,enemy);
            enterActionStage(BattleActionStage::EscapeNotice);
        }
        return;
    case BattleActionStage::EscapeNotice:
        if(++actionFrames==32){
            view.clearNotice();
            enterActionStage(BattleActionStage::EscapeRoll);
        }
        return;
    case BattleActionStage::EscapeRoll:
        if(!tryEscape(actor))enterActionStage(BattleActionStage::EscapeRecoil);
        else enterActionStage(enemy?BattleActionStage::EnemyDepartureNotice:BattleActionStage::PartyDeparture);
        return;
    case BattleActionStage::PartyDeparture:
        for(unsigned i=0;i<state.clock.allyCount;++i)state.units[i].startLeaving();
        beginOutcome(BattlePhase::Escaped);
        completePresentation(actor);
        return;
    case BattleActionStage::EnemyDepartureNotice:
        if(++actionFrames==4){
            view.resultNotice(BattleNotice::EnemyDeparture);
            enterActionStage(BattleActionStage::EnemyDeparture);
        }
        return;
    case BattleActionStage::EnemyDeparture:
        if(playback().advanceMotion(BattleMotion::EnemyDeparture,state,actor)==BattleMotionProgress::Complete){
            unit.depart();
            state.clock.remove(actor);
            if(living(false).empty())enterActionStage(BattleActionStage::SwingEnd);
            else{
                view.clearNotice();
                completePresentation(actor);
            }
        }
        return;
    case BattleActionStage::EscapeRecoil:
        if(playback().advanceMotion(BattleMotion::EscapeRecoil,state,actor)==BattleMotionProgress::Complete){
            view.resultNotice(BattleNotice::EscapeFailed,0,0,0,enemy);
            enterActionStage(BattleActionStage::EscapeFailed);
        }
        return;
    case BattleActionStage::EscapeFailed:
        if(++actionFrames==32){
            view.clearNotice();
            completePresentation(actor);
        }
        return;
    default:throw std::logic_error("Invalid escape presentation stage");
    }
}
}
