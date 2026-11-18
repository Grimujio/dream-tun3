#include "tt/original_battle.hpp"

namespace tt {
bool OriginalBattle::tryEscape(unsigned actor)const{
    const auto& unit=state.units[actor];auto opponents=living(!unit.ally);if(opponents.empty())return false;unsigned sum=0;
    if(unit.ally){for(auto slot:opponents)sum=(sum+rules.enemy(state.units[slot].enemyId).at("level").get<unsigned>())&255;sum/=unsigned(opponents.size());}
    else{for(unsigned i=0;i<state.clock.allyCount;++i)if(!(state.units[i].flags&64))sum+=state.party[i].level;sum/=state.clock.allyCount;}
    unsigned level=unit.ally?state.party[actor].level:rules.enemy(unit.enemyId).at("level").get<unsigned>();return rules.escapeRoll(level,sum,0,random,random.accumulator);
}
bool OriginalBattle::stepEscape(unsigned actor){
    auto& unit=state.units[actor];bool enemy=!unit.ally;
    switch(presentationStage){
    case 17:if(!--wait){view.resultNotice(BattleNotice::EscapeAttempt,0,0,0,enemy);wait=32;presentationStage=18;}break;
    case 18:if(!--wait){view.clearNotice();presentationStage=19;}break;
    case 19:
        wait=4;presentationTicks=0;
        presentationStage=tryEscape(actor)?(enemy?20:24):22;break;
    case 24:
        for(unsigned i=0;i<state.clock.allyCount;++i)state.units[i].flags|=128;
        beginOutcome(BattlePhase::Escaped);return true;
    case 20:if(!--wait){view.resultNotice(BattleNotice::EnemyDeparture);presentationTicks=5;wait=1;presentationStage=21;}break;
    case 21:
        if(!--wait){wait=5;view.offsetX[actor]-=3;if(!--presentationTicks){unit.flags=64;unit.active=false;state.clock.remove(actor);if(living(false).empty()){presentationStage=25;return false;}view.clearNotice();return true;}}break;
    case 22:
        view.offsetX[actor]+=(enemy?-3:3)*(presentationTicks?-1:1);
        if(!--wait){wait=4;if(++presentationTicks==2){view.resultNotice(BattleNotice::EscapeFailed,0,0,0,enemy);wait=32;presentationStage=23;}}break;
    case 23:if(!--wait){view.clearNotice();return true;}break;
    default:throw std::runtime_error("Invalid escape presentation stage");
    }
    return false;
}
}
