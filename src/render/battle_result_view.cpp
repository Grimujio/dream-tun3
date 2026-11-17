#include "tt/original_battle_view.hpp"
#include "tt/core/resource_bundle.hpp"

namespace tt {
void OriginalBattleView::resultLoot(const LootLine& reward){
    currentLoot=reward;
    const ResourceBundle resources(content);
    const auto labels=resources.json("economy.json").at("labels");
    const auto names=resources.json("original_interface.json").at("item_names");
    Json glyphs=labels.at(reward.received?"received":"pending");
    for(const auto& glyph:names.at(reward.item.item))glyphs.push_back(glyph);
    for(unsigned i=0;i<15;++i)loadNameGlyph(i<glyphs.size()?glyphs.at(i).get<unsigned>():0x13000u,0x41b+i*4,2,11);
    // Two standard 8px ASCII glyphs share one cell, keeping a full uint32 count visible.
    const auto quantity="x"+std::to_string(reward.item.quantity);
    for(unsigned i=0;i<quantity.size();i+=2){
        const auto& left=content.dialogueGlyphRows(0x10000u+unsigned(quantity[i]));
        const auto& right=content.dialogueGlyphRows(0x10000u+(i+1<quantity.size()?unsigned(quantity[i+1]):unsigned(' ')));
        const unsigned tile=0x41b+(unsigned(glyphs.size())+i/2)*4;
        for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){
            const auto row=(t/2)*8+y;
            const unsigned bits=((unsigned(std::stoul(left.at(row).get<std::string>(),nullptr,16))>>4)&255)<<8|
                ((unsigned(std::stoul(right.at(row).get<std::string>(),nullptr,16))>>4)&255);
            for(unsigned x=0;x<8;x+=2){const unsigned shift=15-((t%2)*8+x);
                atlas.at((tile+t)*32+y*4+x/2)=uint8_t(((bits&(1u<<shift))?2:11)<<4|((bits&(1u<<(shift-1)))?2:11));
            }
        }
    }
    bannerKind=3;
}
void OriginalBattleView::resultNotice(BattleNotice notice,unsigned actor,unsigned value,unsigned skill,bool enemy){
    currentLoot.reset();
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
