#include "tt/original_battle.hpp"

namespace tt {
void OriginalBattle::beginOutcome(BattlePhase result){
    phase=outcome=result;resultSlot=resultShare=resultFadeSteps=resultLootIndex=resultGrowthLevel=0;
    resultGrowth.reset();
    if(result==BattlePhase::Victory){
        resultStage=0;resultTicks=16;emitSound(0x13);view.resultNotice(BattleNotice::Victory);
        for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight()){state.units[i].ailment.clear();view.pose(state,i,"victory");}
    }else if(result==BattlePhase::Defeat){resultStage=5;resultTicks=180;view.resultNotice(BattleNotice::Defeat);}
    else {resultStage=7;resultTicks=8;view.resultNotice(BattleNotice::Escaped);}
}
void OriginalBattle::stepOutcome(uint8_t pressed){
    auto finish=[&]{if(outcome!=BattlePhase::Victory)for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].down())state.units[i].hp=1;refundItems();phase=BattlePhase::Finished;};
    if(resultStage==7){if(--resultTicks)return;resultStage=9;resultTicks=7;resultFadeSteps=7;for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].down()){refundItem(i);state.units[i].ailment.clear();state.units[i].hp=1;}return;}
    if(resultStage==9){if(!resultFadeSteps){finish();return;}for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight())view.offsetX[i]+=3;if(!--resultTicks){resultTicks=8;view.fadeOut();--resultFadeSteps;}return;}
    if(resultStage==6){if(!--resultTicks){view.fadeOut();resultTicks=3;if(!--resultFadeSteps)finish();}return;}
    if(resultStage==5){if(--resultTicks&&(!(pressed&0xf0)||resultTicks>178))return;resultStage=6;resultTicks=1;resultFadeSteps=8;return;}
    if(pressed&0xf0)resultTicks=1;
    if(--resultTicks)return;
    if(resultStage==0){resultShare=xpReward/unsigned(living(true).size());view.resultNotice(BattleNotice::Experience,0,resultShare);resultStage=1;resultTicks=180;return;}
    if(resultStage==1){view.resultNotice(BattleNotice::Gold,0,goldReward);resultStage=10;resultTicks=180;return;}
    if(resultStage==10){
        if(resultLootIndex<lootRewards.size()){view.resultLoot(lootRewards[resultLootIndex++]);resultTicks=180;return;}
        resultStage=2;resultTicks=1;return;
    }
    resultTicks=60;
    if(resultStage==3){
        auto& character=state.party[resultSlot];
        character.level=resultGrowth->levels.at(resultGrowthLevel).character.level;
        view.resultNotice(BattleNotice::Level,character.id);resultStage=4;return;
    }
    if(resultStage==4){
        const auto& level=resultGrowth->levels.at(resultGrowthLevel++);
        state.party[resultSlot]=level.character;
        if(level.learnedSkill)view.resultNotice(BattleNotice::Learned,level.character.id,0,*level.learnedSkill);
        resultStage=2;return;
    }
    while(resultSlot<state.clock.allyCount){auto& c=state.party[resultSlot];auto& unit=state.units[resultSlot];
        if(unit.down())unit.hp=1;
        else{
            if(!resultGrowth)resultGrowth=rules.gainExperience(c,uint16_t(resultShare));
            if(resultGrowthLevel<resultGrowth->levels.size()){
                c.xp=resultGrowth->levels[resultGrowthLevel].character.xp;
                resultStage=3;return;
            }
            c=resultGrowth->character;
            if(resultGrowth->restoreResources){unit.hp=c.maxHp;unit.mp=c.maxMp;}
            if(c.level<99)refundItem(resultSlot);
            resultGrowth.reset();resultGrowthLevel=0;
        }
        ++resultSlot;
    }
    resultStage=5;resultTicks=60;
    // The return fade timer is serviced on this same source frame.
    stepOutcome(pressed);
}
}
