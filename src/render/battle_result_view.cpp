#include "tt/original_battle_view.hpp"

namespace tt {
void OriginalBattleView::resultNotice(BattleNotice notice,unsigned actor,unsigned value,unsigned skill,bool enemy){
    static const char* names[]={"victory","experience","gold","level","learned","defeat","escape_attempt","escape_failed","escaped","enemy_departure"};
    const auto& fonts=definitions.at("presentation").at("result_fonts");
    auto commands=[&](const Json& rows){for(const auto& row:rows)loadNameGlyph(row.at(0),row.at(1),2,11);};
    if(notice==BattleNotice::Level){if(!definitions.at("party").contains(std::to_string(actor)))throw std::runtime_error("Invalid result actor");commands(fonts.at("level_names").at(actor-1));}
    commands(fonts.at(names[unsigned(notice)]));
    if(notice==BattleNotice::Experience||notice==BattleNotice::Gold){
        const auto& digits=definitions.at("presentation").at("reward_digits");unsigned tile=notice==BattleNotice::Experience?0x443:0x43f;
        std::string decimal=std::to_string(uint16_t(value));for(char digit:decimal){unsigned from=unsigned(digit-'0')*64;for(unsigned i=0;i<32;++i){atlas[tile*32+i]=digits.at(from+i);atlas[(tile+2)*32+i]=digits.at(from+32+i);}if(!(tile&1))tile+=2;++tile;}
    }
    if(notice==BattleNotice::Learned){const auto& name=definitions.at("presentation").at("skill_names").at(skill);for(unsigned i=0;i<4;++i)loadNameGlyph(name.at(i),0x437+i*4,4,11);}
    bannerKind=notice==BattleNotice::Defeat||notice==BattleNotice::Escaped?2:
        notice==BattleNotice::EscapeAttempt||notice==BattleNotice::EscapeFailed?(enemy?1:0):notice==BattleNotice::EnemyDeparture?1:3;
}
void OriginalBattleView::fadeOut(){
    for(unsigned i=16;i<sharedPartyPalette.size();++i){auto& word=sharedPartyPalette[i];unsigned result=0;for(unsigned shift:{1u,5u,9u}){unsigned v=(word>>shift)&7;result|=(v?v-1:0)<<shift;}word=uint16_t(result);}
    for(auto& word:palette){unsigned red=word&14,green=word&0xe0,blue=word&0xe00;if(red)red-=2;if(green)green-=0x20;if(blue)blue-=0x200;word=uint16_t(red|green|blue);}
}
}
