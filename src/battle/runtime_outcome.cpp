#include "tt/battle/battle.hpp"

namespace tt {
void BattleRuntime::enterResultStage(ResultStage stage,unsigned delay){
    resultStage=stage;
    resultTicks=delay;
}
void BattleRuntime::beginOutcome(BattlePhase result){
    phase=outcome=result;
    diagnose(std::string("outcome=") + (result == BattlePhase::Victory  ? "victory"
                                        : result == BattlePhase::Defeat ? "defeat"
                                                                        : "escaped"));
    resultSlot=resultShare=resultFadeSteps=resultLootIndex=resultGrowthLevel=0;
    resultLearnedSkills.clear();
    resultLearnedIndex = 0;
    resultGrowth.reset();
    if(result==BattlePhase::Victory){
        enterResultStage(ResultStage::VictoryNotice,16);
        requestAudio(MusicId::Victory);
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
void BattleRuntime::finishOutcome(){
    refundItems();
    view.end();
    phase=BattlePhase::Finished;
}
void BattleRuntime::stepResultExit(InputActions pressed){
    switch(resultStage){
    case ResultStage::EscapeNotice:
        if(--resultTicks)return;
        for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].down()){
            refundItem(i);
            state.units[i].ailment.clear();
        }
        resultFadeSteps=7;
        enterResultStage(ResultStage::WalkOff,7);
        return;
    case ResultStage::WalkOff:
        if(!resultFadeSteps){finishOutcome();return;}
        view.walkOff(state);
        if(!--resultTicks){view.fadeOut();--resultFadeSteps;resultTicks=8;}
        return;
    case ResultStage::ReturnPrompt:
        if(--resultTicks&&(!(pressed.any(dismissActions))||resultTicks>178))return;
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
void BattleRuntime::stepGrowthResult(){
    const unsigned totalSlots = state.clock.allyCount + unsigned(reserveParty.size());
    if(resultStage == ResultStage::LearnedNotice) {
        if(resultLearnedIndex < resultLearnedSkills.size()) {
            const unsigned actorId = resultSlot < state.clock.allyCount
                                         ? state.party[resultSlot].id
                                         : reserveParty[resultSlot - state.clock.allyCount].id;
            view.resultNotice(BattleNotice::Learned, actorId, 0, resultLearnedSkills[resultLearnedIndex++]);
            enterResultStage(ResultStage::LearnedNotice, 60);
            return;
        }
        resultLearnedSkills.clear();
        resultLearnedIndex = 0;
        resultGrowth.reset();
        resultGrowthLevel = 0;
        ++resultSlot;
        resultStage = ResultStage::Growth;
    }
    while(resultSlot < totalSlots) {
        const bool active = resultSlot < state.clock.allyCount;
        CharacterCombatData& character =
            active ? static_cast<CharacterCombatData&>(state.party[resultSlot])
                   : static_cast<CharacterCombatData&>(reserveParty[resultSlot - state.clock.allyCount]);
        const bool eligible =
            active ? !state.units[resultSlot].outOfFight() : reserveParty[resultSlot - state.clock.allyCount].hp > 0;
        if(eligible) {
            const uint64_t reserveBaseShare = state.clock.allyCount ? (xpReward / state.clock.allyCount) : 0;
            const uint64_t share = active ? resultShare : (reserveBaseShare * 80 / 100);
            resultGrowth = rules.gainExperience(character, share);
            character = resultGrowth->character;
            if(resultGrowth->restoreResources) {
                if(active) {
                    state.units[resultSlot].hp = character.maxHp;
                    state.units[resultSlot].mp = character.maxMp;
                } else {
                    auto& reserve = reserveParty[resultSlot - state.clock.allyCount];
                    reserve.hp = reserve.maxHp;
                    reserve.mp = reserve.maxMp;
                }
            }
            if(active) refundItem(resultSlot);
            if(!resultGrowth->levels.empty()) {
                resultLearnedSkills.clear();
                resultLearnedIndex = 0;
                for(const auto& lvl : resultGrowth->levels)
                    if(lvl.learnedSkill) resultLearnedSkills.push_back(*lvl.learnedSkill);
                view.resultNotice(BattleNotice::Level, character.id, uint64_t(resultGrowth->levels.size()));
                enterResultStage(ResultStage::LearnedNotice, 60);
                return;
            }
            resultGrowth.reset();
            resultGrowthLevel = 0;
        }
        ++resultSlot;
    }
    enterResultStage(ResultStage::ReturnPrompt, 60);
}
void BattleRuntime::stepOutcome(InputActions pressed){
    switch(resultStage){
    case ResultStage::EscapeNotice:case ResultStage::WalkOff:
    case ResultStage::ReturnPrompt:case ResultStage::Fade:stepResultExit(pressed);return;
    default:break;
    }
    if(pressed.any(dismissActions))resultTicks=1;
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
