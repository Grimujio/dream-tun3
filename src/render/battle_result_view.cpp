#include "tt/render/battle_view.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>

namespace tt {
void OriginalBattleView::resultLoot(const LootLine& reward){
    currentLoot=reward;
    const ResourceBundle resources(content);
    const auto labels=resources.json("economy.json").at("labels");
    Json glyphs=labels.at(reward.received?"received":"pending");
    for(const auto& glyph:itemNameGlyphs.at(reward.item.item))glyphs.push_back(glyph);
    for(unsigned i = 0; i < 15; ++i)
        loadNameGlyph(i < glyphs.size() ? glyphs.at(i).get<unsigned>() : 0x3000u, 0x41b + i * 4, 2, 11);
    // Two standard 8px ASCII glyphs share one cell, keeping a full uint32 count visible.
    const auto quantity="x"+std::to_string(reward.item.quantity);
    for(unsigned i=0;i<quantity.size();i+=2){
        const auto& left = content.dialogueGlyph(unsigned(quantity[i]));
        const auto& right = content.dialogueGlyph(i + 1 < quantity.size() ? unsigned(quantity[i + 1]) : unsigned(' '));
        const unsigned tile=0x41b+(unsigned(glyphs.size())+i/2)*4;
        for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){
            const auto row=(t/2)*8+y;
            const unsigned bits=((unsigned(left[row])>>4)&255)<<8|
                ((unsigned(right[row])>>4)&255);
            for(unsigned x = 0; x < 8; ++x) {
                const unsigned shift = 15 - ((t % 2) * 8 + x);
                atlas.at((tile + t) * tilePixelCount + y * 8 + x) = uint8_t((bits & (1u << shift)) ? 2 : 11);
            }
        }
    }
    bannerKind=3;
}
void OriginalBattleView::resultNotice(BattleNotice notice,unsigned actor,uint64_t value,unsigned skill,bool enemy){
    currentLoot.reset();
    static const char* names[]={"victory","experience","gold","level","learned","defeat","escape_attempt","escape_failed","escaped","enemy_departure"};
    const auto& fonts=definitions.at("presentation").at("result_fonts");
    auto commands=[&](const Json& rows){for(const auto& row:rows)loadNameGlyph(row.at(0),row.at(1),2,11);};
    if(notice==BattleNotice::Level)commands(characterLevelNames.at(actor));
    commands(fonts.at(names[unsigned(notice)]));
    if(notice==BattleNotice::Experience||notice==BattleNotice::Gold){
        const auto& digits=definitions.at("presentation").at("reward_digits");unsigned tile=notice==BattleNotice::Experience?0x443:0x43f;
        const auto decimal = std::to_string(value);
        for(char digit : decimal) {
            const unsigned from = unsigned(digit - '0') * tilePixelCount * 2;
            for(unsigned i = 0; i < tilePixelCount; ++i) {
                atlas[tile * tilePixelCount + i] = uint8_t(digits.at(from + i).get<unsigned>());
                atlas[(tile + 2) * tilePixelCount + i] = uint8_t(digits.at(from + tilePixelCount + i).get<unsigned>());
            }
            if(!(tile & 1)) tile += 2;
            ++tile;
        }
    }
    if(notice==BattleNotice::Learned){const auto& name=skillNameGlyphs.at(skill);for(unsigned i=0;i<4;++i)loadNameGlyph(name.at(i),0x437+i*4,4,11);}
    bannerKind=notice==BattleNotice::Defeat||notice==BattleNotice::Escaped?2:
        notice==BattleNotice::EscapeAttempt||notice==BattleNotice::EscapeFailed?(enemy?1:0):notice==BattleNotice::EnemyDeparture?1:3;
}
void OriginalBattleView::fadeOut(){
    partyBrightness=std::max(-7,partyBrightness-1);
    for(auto& word : palette) word = approachColor(word, 0);
}
}
