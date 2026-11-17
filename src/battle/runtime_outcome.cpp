#include "tt/original_battle.hpp"

namespace tt {
void OriginalBattle::beginOutcome(BattlePhase result){
    phase=outcome=result;resultSlot=resultShare=resultRemaining=resultFadeSteps=resultLootIndex=0;resultGrew=false;
    if(result==BattlePhase::Victory){
        resultStage=0;resultTicks=16;emitSound(0x13);view.resultNotice(BattleNotice::Victory);
        for(unsigned i=0;i<state.clock.allyCount;++i)if(!(state.units[i].flags&64)){state.units[i].flags&=0xe0;state.units[i].statusFrame=0;view.pose(state,i,"victory");}
    }else if(result==BattlePhase::Defeat){resultStage=5;resultTicks=180;view.resultNotice(BattleNotice::Defeat);}
    else {resultStage=7;resultTicks=8;view.resultNotice(BattleNotice::Escaped);}
}
void OriginalBattle::stepOutcome(uint8_t pressed){
    auto finish=[&]{if(outcome!=BattlePhase::Victory)for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].flags&64)state.party[i].hp=1;refundItems();phase=BattlePhase::Finished;};
    if(resultStage==7){if(--resultTicks)return;resultStage=9;resultTicks=7;resultFadeSteps=7;for(unsigned i=0;i<state.clock.allyCount;++i)if(state.units[i].flags&64){refundItem(i);state.units[i].flags&=0xe0;state.units[i].statusFrame=0;state.party[i].hp=state.units[i].hp=1;}return;}
    if(resultStage==9){if(!resultFadeSteps){finish();return;}for(unsigned i=0;i<state.clock.allyCount;++i)if(!(state.units[i].flags&64))view.offsetX[i]+=3;if(!--resultTicks){resultTicks=8;view.fadeOut();--resultFadeSteps;}return;}
    if(resultStage==6){if(!--resultTicks){view.fadeOut();resultTicks=3;if(!--resultFadeSteps)finish();}return;}
    if(resultStage==5){if(--resultTicks&&(!(pressed&0xf0)||resultTicks>178))return;resultStage=6;resultTicks=1;resultFadeSteps=8;return;}
    if(pressed&0xf0)resultTicks=1;
    if(--resultTicks)return;
    if(resultStage==0){resultShare=xpReward/unsigned(living(true).size());view.resultNotice(BattleNotice::Experience,0,resultShare);resultStage=1;resultTicks=180;return;}
    if(resultStage==1){view.resultNotice(BattleNotice::Gold,0,goldReward);resultStage=10;resultRemaining=resultShare;resultTicks=180;return;}
    if(resultStage==10){
        if(resultLootIndex<lootRewards.size()){view.resultLoot(lootRewards[resultLootIndex++]);resultTicks=180;return;}
        resultStage=2;resultTicks=1;return;
    }
    resultTicks=60;
    if(resultStage==3){auto& c=state.party[resultSlot];++c.level;view.resultNotice(BattleNotice::Level,state.units[resultSlot].id&127);resultStage=4;return;}
    if(resultStage==4){
        auto& c=state.party[resultSlot];const auto& row=rules.characterDefinition(c.id).at("growth_by_level").at(c.level-1);const auto& gains=row.at("attribute_gains");
        c.maxHp=uint16_t(c.maxHp+gains.at("max_hp").get<unsigned>());c.maxMp=uint16_t(c.maxMp+gains.at("max_mp").get<unsigned>());c.strength=uint16_t(c.strength+gains.at("strength").get<unsigned>());c.defense=uint16_t(c.defense+gains.at("defense").get<unsigned>());c.intelligence=uint16_t(c.intelligence+gains.at("intelligence").get<unsigned>());c.speed=uint16_t(c.speed+gains.at("speed").get<unsigned>());c.remainingXp=row.at("xp_requirement_table_word");
        for(const auto& learned:rules.characterDefinition(c.id).at("special_notifications"))if(learned.at("level")==c.level){view.resultNotice(BattleNotice::Learned,c.id,0,learned.at("special_name_index"));break;}
        resultStage=2;return;
    }
    while(resultSlot<state.clock.allyCount){auto& c=state.party[resultSlot];auto& unit=state.units[resultSlot];
        if(unit.flags&64)c.hp=unit.hp=1;
        else if(c.level<99){
            if(c.remainingXp<=resultRemaining){c.xp+=c.remainingXp;resultRemaining-=c.remainingXp;resultGrew=true;resultStage=3;return;}
            if(resultGrew){c.hp=unit.hp=c.maxHp;c.mp=unit.mp=c.maxMp;resultGrew=false;}
            c.remainingXp=uint16_t(c.remainingXp-resultRemaining);c.xp+=resultRemaining;refundItem(resultSlot);
        }
        ++resultSlot;resultRemaining=resultShare;
    }
    resultStage=5;resultTicks=60;
    // The return fade timer is serviced on this same source frame.
    stepOutcome(pressed);
}
}
