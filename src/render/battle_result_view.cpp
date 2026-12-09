#include "tt/render/battle_view.hpp"
#include <algorithm>

namespace tt {
void BattleView::resultLoot(const LootLine& reward){
    currentLoot=reward;
    const auto& labels = art->resultLabels();
    std::vector<uint32_t> glyphs = reward.received ? labels.received : labels.pending;
    const auto& itemGlyphs = art->itemNameGlyphs(reward.item.item);
    glyphs.insert(glyphs.end(), itemGlyphs.begin(), itemGlyphs.end());
    for(unsigned i = 0; i < 15; ++i) loadNameGlyph(i < glyphs.size() ? glyphs.at(i) : 0x3000u, 0x41b + i * 4, 2, 11);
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
void BattleView::resultNotice(BattleNotice notice,unsigned actor,uint64_t value,unsigned skill,bool enemy){
    currentLoot.reset();
    auto commands = [&](const std::vector<BattleGlyph>& rows) {
        for(const auto& row : rows) loadNameGlyph(row.code, row.tile, 2, 11);
    };
    if(notice==BattleNotice::Level)commands(characterLevelNames.at(actor));
    commands(art->resultNotice(unsigned(notice)));
    if(notice==BattleNotice::Experience||notice==BattleNotice::Gold){
        const auto& digits = art->rewardDigits();
        unsigned tile = notice == BattleNotice::Experience ? 0x443 : 0x43f;
        const auto decimal = std::to_string(value);
        for(char digit : decimal) {
            const unsigned from = unsigned(digit - '0') * tilePixelCount * 2;
            for(unsigned i = 0; i < tilePixelCount; ++i) {
                atlas[tile * tilePixelCount + i] = digits.at(from + i);
                atlas[(tile + 2) * tilePixelCount + i] = digits.at(from + tilePixelCount + i);
            }
            if(!(tile & 1)) tile += 2;
            ++tile;
        }
    }
    if(notice == BattleNotice::Learned) {
        const auto& name = art->skillNameGlyphs(skill);
        for(unsigned i = 0; i < 4; ++i) loadNameGlyph(name.at(i), 0x437 + i * 4, 4, 11);
    }
    bannerKind=notice==BattleNotice::Defeat||notice==BattleNotice::Escaped?2:
        notice==BattleNotice::EscapeAttempt||notice==BattleNotice::EscapeFailed?(enemy?1:0):notice==BattleNotice::EnemyDeparture?1:3;
}
void BattleView::fadeOut(){
    partyBrightness=std::max(-7,partyBrightness-1);
    for(auto& word : palette) word = approachColor(word, 0);
}
}
