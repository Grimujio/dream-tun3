#include "tt/render/battle_view.hpp"
#include <algorithm>
#include <stdexcept>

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
            const unsigned bits = (unsigned(left[row]) >> 4) << 8 | (unsigned(right[row]) >> 4);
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
    auto drawRewardDigits = [&](unsigned tile, uint64_t amount) {
        const auto& digits = art->rewardDigits();
        const auto decimal = std::to_string(amount);
        const auto& banner = banners.at(3);
        if(banner.width < 2 || banner.height < 3 || banner.cells.size() / banner.width < 3)
            throw std::runtime_error("Invalid battle result banner");
        const auto rowBegin = banner.cells.begin() + banner.width;
        const auto rowEnd = rowBegin + banner.width - 1;
        const auto firstDigit = std::find_if(rowBegin, rowEnd, [tile](const auto& cell) { return cell.tile == tile; });
        if(firstDigit == rowEnd) throw std::runtime_error("Missing first digit tile in battle result banner");
        const auto columns = size_t(rowEnd - firstDigit);
        constexpr unsigned background = 11;
        if(decimal.size() <= columns) {
            // A previous long reward can have occupied every mapped digit tile.
            for(unsigned row = 0; row < 2; ++row)
                for(size_t column = 0; column < columns; ++column) {
                    const auto target = (firstDigit + row * banner.width + column)->tile;
                    for(unsigned i = 0; i < tilePixelCount; ++i)
                        atlas.at(size_t(target) * tilePixelCount + i) = background;
                }
            for(char digit : decimal) {
                const unsigned from = unsigned(digit - '0') * tilePixelCount * 2;
                for(unsigned i = 0; i < tilePixelCount; ++i) {
                    atlas[tile * tilePixelCount + i] = digits.at(from + i);
                    atlas[(tile + 2) * tilePixelCount + i] = digits.at(from + tilePixelCount + i);
                }
                if(!(tile & 1)) tile += 2;
                ++tile;
            }
        } else {
            constexpr unsigned advance = 4, ink = 3, outline = 1;
            constexpr std::array<unsigned, 4> edges{ 0, 2, 5, 8 };
            const auto width = columns * 8;
            std::string shown = decimal;
            const size_t maxDigits = width / advance;
            if(shown.size() > maxDigits) shown.assign(maxDigits, '9');
            const auto size = shown.size() * advance;
            for(unsigned y = 0; y < 16; ++y)
                for(size_t x = 0; x < width; ++x) {
                    unsigned color = background;
                    if(x >= width - size) {
                        const auto offset = x - (width - size);
                        const auto column = offset % advance;
                        if(column < 3) {
                            const auto from = unsigned(shown[offset / advance] - '0') * tilePixelCount * 2 + y * 8;
                            for(unsigned source = edges[column]; source < edges[column + 1]; ++source) {
                                const auto sample = digits.at(from + source);
                                if(sample == ink) {
                                    color = ink;
                                    break;
                                }
                                if(sample == outline) color = outline;
                            }
                        }
                    }
                    const auto target = (firstDigit + x / 8 + y / 8 * banner.width)->tile;
                    atlas.at(size_t(target) * tilePixelCount + (y % 8) * 8 + x % 8) = uint8_t(color);
                }
        }
    };
    if(notice == BattleNotice::Experience || notice == BattleNotice::Gold)
        drawRewardDigits(notice == BattleNotice::Experience ? 0x443 : 0x43f, value);
    if(notice == BattleNotice::Level && value > 0) {
        const auto& left = content.dialogueGlyph(unsigned(' '));
        const auto& right = content.dialogueGlyph(unsigned('+'));
        for(unsigned t = 0; t < 4; ++t)
            for(unsigned y = 0; y < 8; ++y) {
                const auto row = (t / 2) * 8 + y;
                const unsigned bits = (unsigned(left[row]) >> 4) << 8 | (unsigned(right[row]) >> 4);
                for(unsigned x = 0; x < 8; ++x) {
                    const unsigned shift = 15 - ((t % 2) * 8 + x);
                    atlas.at((0x43b + t) * tilePixelCount + y * 8 + x) = uint8_t((bits & (1u << shift)) ? 2 : 11);
                }
            }
        drawRewardDigits(0x43f, value);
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
