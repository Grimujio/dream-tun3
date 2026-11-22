#include "tt/original_battle.hpp"

namespace tt {
bool OriginalBattle::tryEscape(unsigned actor)const{
    const auto& unit=state.units[actor];auto opponents=living(!unit.ally);if(opponents.empty())return false;
    uint64_t average=0;
    if(unit.ally){
        for(auto slot:opponents)average=(average+rules.enemy(state.units[slot].enemyId).level)&255;
        average/=opponents.size();
    }else{
        const auto count=state.clock.allyCount;
        unsigned remainder=0;
        for(auto slot:opponents){average+=state.party[slot].level/count;remainder+=unsigned(state.party[slot].level%count);}
        average+=remainder/count;
    }
    const auto level=unit.ally?state.party[actor].level:rules.enemy(unit.enemyId).level;
    return rules.escapeRoll(level,average,0,random);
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
