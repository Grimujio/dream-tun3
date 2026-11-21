#include "tt/original_battle.hpp"

namespace tt {
void OriginalBattle::enterResultStage(ResultStage stage,unsigned delay){
    resultStage=stage;
    resultTicks=delay;
}
void OriginalBattle::beginOutcome(BattlePhase result){
    phase=outcome=result;
    resultSlot=resultShare=resultFadeSteps=resultLootIndex=resultGrowthLevel=0;
    resultGrowth.reset();
    if(result==BattlePhase::Victory){
        enterResultStage(ResultStage::VictoryNotice,16);
        emitSound(0x13);
        view.resultNotice(BattleNotice::Victory);
        for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight()){
            state.units[i].ailment.clear();
            view.pose(state,i,"victory");
        }
    }else if(result==BattlePhase::Defeat){
        enterResultStage(ResultStage::ReturnPrompt,180);
        view.resultNotice(BattleNotice::Defeat);
    }else{
        enterResultStage(ResultStage::EscapeNotice,8);
        view.resultNotice(BattleNotice::Escaped);
    }
}
void OriginalBattle::finishOutcome(){
    if(outcome!=BattlePhase::Victory)
        for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].down())state.units[i].hp=1;
    refundItems();
    phase=BattlePhase::Finished;
}
void OriginalBattle::stepResultExit(uint8_t pressed){
    switch(resultStage){
    case ResultStage::EscapeNotice:
        if(--resultTicks)return;
        for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].down()){
            refundItem(i);
            state.units[i].ailment.clear();
            state.units[i].hp=1;
        }
        resultFadeSteps=7;
        enterResultStage(ResultStage::WalkOff,7);
        return;
    case ResultStage::WalkOff:
        if(!resultFadeSteps){finishOutcome();return;}
        for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight())view.offsetX[i]+=3;
        if(!--resultTicks){view.fadeOut();--resultFadeSteps;resultTicks=8;}
        return;
    case ResultStage::ReturnPrompt:
        if(--resultTicks&&(!(pressed&0xf0)||resultTicks>178))return;
        resultFadeSteps=8;
        enterResultStage(ResultStage::Fade,1);
        return;
    case ResultStage::Fade:
        if(!--resultTicks){
            view.fadeOut();
            if(!--resultFadeSteps)finishOutcome();
            else resultTicks=3;
        }
        return;
    default:throw std::logic_error("Invalid battle exit stage");
    }
}
void OriginalBattle::stepGrowthResult(){
    if(resultStage==ResultStage::LevelNotice){
        auto& character=state.party[resultSlot];
        character.level=resultGrowth->levels.at(resultGrowthLevel).character.level;
        view.resultNotice(BattleNotice::Level,character.id);
        enterResultStage(ResultStage::LearnedNotice,60);
        return;
    }
    if(resultStage==ResultStage::LearnedNotice){
        const auto& level=resultGrowth->levels.at(resultGrowthLevel++);
        state.party[resultSlot]=level.character;
        if(level.learnedSkill)view.resultNotice(BattleNotice::Learned,level.character.id,0,*level.learnedSkill);
        enterResultStage(ResultStage::Growth,60);
        return;
    }
    while(resultSlot<state.clock.allyCount){
        auto& character=state.party[resultSlot];
        auto& unit=state.units[resultSlot];
        if(unit.down())unit.hp=1;
        else{
            if(!resultGrowth)resultGrowth=rules.gainExperience(character,uint16_t(resultShare));
            if(resultGrowthLevel<resultGrowth->levels.size()){
                character.xp=resultGrowth->levels[resultGrowthLevel].character.xp;
                enterResultStage(ResultStage::LevelNotice,60);
                return;
            }
            character=resultGrowth->character;
            if(resultGrowth->restoreResources){unit.hp=character.maxHp;unit.mp=character.maxMp;}
            if(character.level<99)refundItem(resultSlot);
            resultGrowth.reset();
            resultGrowthLevel=0;
        }
        ++resultSlot;
    }
    enterResultStage(ResultStage::ReturnPrompt,60);
}
void OriginalBattle::stepOutcome(uint8_t pressed){
    switch(resultStage){
    case ResultStage::EscapeNotice:case ResultStage::WalkOff:
    case ResultStage::ReturnPrompt:case ResultStage::Fade:stepResultExit(pressed);return;
    default:break;
    }
    if(pressed&0xf0)resultTicks=1;
    if(--resultTicks)return;
    switch(resultStage){
    case ResultStage::VictoryNotice:
        resultShare=xpReward/unsigned(living(true).size());
        view.resultNotice(BattleNotice::Experience,0,resultShare);
        enterResultStage(ResultStage::Experience,180);
        return;
    case ResultStage::Experience:
        view.resultNotice(BattleNotice::Gold,0,goldReward);
        enterResultStage(ResultStage::Rewards,180);
        return;
    case ResultStage::Rewards:
        if(resultLootIndex<lootRewards.size()){
            view.resultLoot(lootRewards[resultLootIndex++]);
            resultTicks=180;
        }else enterResultStage(ResultStage::Growth,1);
        return;
    case ResultStage::Growth:case ResultStage::LevelNotice:case ResultStage::LearnedNotice:
        stepGrowthResult();
        // The result exit timer starts on the frame that finishes applying growth.
        if(resultStage==ResultStage::ReturnPrompt)stepResultExit(pressed);
        return;
    default:throw std::logic_error("Invalid victory stage");
    }
}
}
