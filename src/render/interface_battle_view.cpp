#include "tt/render/interface_view.hpp"
#include "tt/render/viewport.hpp"
#include "interface_plane.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
std::vector<uint32_t> InterfaceView::battle(const BattleHudPresentation& hud, std::vector<uint32_t>& background,
                                            bool withCursors) const {
    // The HUD still uses logical pixels, including cursors over the battle area.
    constexpr uint32_t transparent = 0x1000000;
    std::vector<uint32_t> overlay;
    if(background.size() == gameFrame.pixels() * battleDetailScale * battleDetailScale)
        overlay.assign(gameFrame.pixels(), transparent);
    auto& out = overlay.empty() ? background : overlay;
    auto compose = [&]() {
        if(!overlay.empty()) {
            constexpr unsigned stride = gameFrame.width * battleDetailScale;
            for(unsigned i = 0; i < overlay.size(); ++i) {
                if(overlay[i] == transparent) continue;
                const auto start = (i / gameFrame.width * stride + i % gameFrame.width) * battleDetailScale;
                for(unsigned row = 0; row < battleDetailScale; ++row)
                    std::fill_n(background.begin() + start + row * stride, battleDetailScale, overlay[i]);
            }
        }
        return background;
    };
    Plane v(content, *this->assets, false, *hud.atlas);
    v.textFrame = hud.frame;
    const auto& a = assets->battle;
    for(unsigned i = 0; i < 64; ++i) v.palette[i] = (*hud.palette)[i];
    auto font=[&](unsigned id,unsigned tile,unsigned ink){v.glyph(id,tile,ink,11);};
    const auto& ui=hud.menu;
    const auto includesPanel=[&](BattlePanel panel){
        return ui.panel==panel||(ui.busy()&&(ui.from==panel||ui.to==panel));
    };
    const bool commands=includesPanel(BattlePanel::Command);
    const bool listing=includesPanel(BattlePanel::List);
    auto enemy = a.enemyWindow;
    auto command = a.commandWindow;
    auto right = a.partyWindow;
    auto compact = a.compactWindow;
    for(unsigned i = 0; i < hud.allies.size(); ++i) {
        const auto& c = hud.allies[i];
        for(unsigned j = 0; j < 2; ++j) {
            unsigned tile = a.partyTiles[i * 2 + j], ink = c.ready ? 2 : 9;
            const auto& ui = assets->characterInterface(c.characterId);
            v.glyph(ui.nameGlyphs[j], tile, ink, ui.battleNameBackground);
        }

        unsigned d = 28 + i * 44;
        right[d] = TileCell{ a.windowTiles[0] };
        right[d + 1] = TileCell{ a.windowTiles[1] };
        right[d + 5] = TileCell{ a.windowTiles[2] };
        right[d + 6] = TileCell{ a.windowTiles[3] };
        right[d + 10] = TileCell{ a.windowTiles[4] };
        right[d + 11] = TileCell{ a.windowTiles[3] };
        compact[14 + i * 18] = TileCell{ a.windowTiles[2] };
        compact[23 + i * 18] = TileCell{ a.windowTiles[4] };
        auto number = [&](uint64_t value, uint64_t threshold, const auto& offsets, unsigned at, bool level) {
            const unsigned base = !value ? a.numberTiles[0] : value <= threshold ? a.numberTiles[1] : a.numberTiles[2];
            const int dest = int16_t(offsets[at]) / 2, simple = int16_t(offsets[at + 1]) / 2;
            const unsigned width=level?2:3;
            const auto decimal=std::to_string(value);
            if(decimal.size()>width){
                const auto start=v.packedNumber(decimal,width,1,[&](unsigned digit,unsigned){return base+digit;});
                for(unsigned j = 0; j < width; ++j) {
                    right[dest + j] = TileCell{ uint16_t(start + j) };
                    if(!level) compact[simple + j] = TileCell{ uint16_t(start + j) };
                }
                return;
            }
            for(unsigned j = 0; j < width; ++j) {
                const auto digit = unsigned(value % 10);
                value /= 10;
                right[dest + width - 1 - j] = TileCell{ uint16_t(base + digit) };
                if(!level) compact[simple + width - 1 - j] = TileCell{ uint16_t(base + digit) };
            }
        };
        number(c.hp, combat_arithmetic::percent(c.maxHp, 30), a.numberOffsets, i * 2, false);
        number(c.mp, combat_arithmetic::percent(c.maxMp, 30), a.numberOffsets, 8 + i * 2, false);
        number(c.level, 0, a.levelOffsets, i * 2, true);
        for(unsigned style = 0; style < 2; ++style) {
            unsigned value = style ? c.recoveryMeter : c.meter;
            auto bar = value >= 33 ? (style ? a.chargeFull : a.meterFull) : a.meterEmpty;
            if(value && value < 33) {
                for(unsigned j = 0; j < value / 8; ++j)
                    bar[1 + j] = TileCell{ uint16_t(style ? a.meterTiles[0] : a.meterTiles[1]) };
                if(value & 7)
                    bar[1 + value / 8] =
                        TileCell{ uint16_t((style ? a.meterTiles[2] : a.meterTiles[3]) + (value & 7)) };
            }
            int dest = int16_t(a.meterOffsets[i * 2 + style]) / 2;
            for(unsigned j = 0; j < 6; ++j) right[dest + j] = bar[j];
        }
    }
    const unsigned commandIndex = battleCommandGridIndex(hud.command);
    const unsigned commandPage = commandIndex / 6;
    if(commandPage > 0) {
        for(unsigned r = 1; r < 9; ++r)
            for(unsigned c = 0; c < 9; ++c) command[r * 9 + c] = TileCell{ 259 };
        for(unsigned r = 1; r <= 2; ++r)
            for(unsigned c = 0; c < 4; ++c) command[r * 9 + c] = a.commandWindow[r * 9 + c];
    }
    if(commands) {
        if(commandPage == 0) {
            for(unsigned i = 0; i < 6; ++i) {
                const unsigned ink = hud.commandEnabled[i] ? 2u : 7u;
                if(i == 4) {
                    font(0x53D8u, a.commandFonts[4 * 5 + 1], ink);
                    font(0x9635u, a.commandFonts[4 * 5 + 3], ink);
                } else {
                    for(unsigned j = 0; j < 2; ++j)
                        font(a.commandFonts[i * 5 + j * 2], a.commandFonts[i * 5 + j * 2 + 1], ink);
                }
            }
        } else {
            const unsigned ink = hud.commandEnabled[6] ? 2u : 7u;
            font(a.commandFonts[4 * 5 + 0], a.commandFonts[0 * 5 + 1], ink);
            font(a.commandFonts[4 * 5 + 2], a.commandFonts[0 * 5 + 3], ink);
        }
    }
    struct EnemyBarRow { unsigned row=0,slot=4; std::vector<unsigned> glyphs; uint64_t hp=0,maxHp=0,meter=0; };
    std::vector<EnemyBarRow> enemyBarRows;
    for(unsigned r = 1; r < 9; ++r)
        for(unsigned c = 0; c < 9; ++c) enemy[r * 9 + c] = TileCell{ 0x103 };
    {
        unsigned packed = 0;
        for(const auto& enemy : hud.enemies) {
            std::vector<unsigned> glyphs;
            for(const auto glyph : a.enemyNames.at(enemy.enemyId)) {
                if(!glyph || glyph == 0x3000u || glyph == 0x20u) continue;
                glyphs.push_back(glyph);
            }
            enemyBarRows.push_back({ packed, enemy.slot, std::move(glyphs), enemy.hp, enemy.maxHp, enemy.meter });
            ++packed;
        }
    }
    v.map(enemy, 9, 9, 0, 18);
    v.map(a.divider, 1, 9, 9, 18);
    v.map(right, 22, 9, 10, 18);
    const auto enemyPlane=v.front;v.map(command,9,9,0,18);const auto commandPlane=v.front;
    auto listPlain=commandPlane,listPlane=commandPlane;
    static constexpr uint8_t miniFont3[13][5] = { { 7, 5, 5, 5, 7 }, { 2, 6, 2, 2, 7 }, { 7, 1, 7, 4, 7 },
                                                  { 7, 1, 7, 1, 7 }, { 5, 5, 7, 1, 1 }, { 7, 4, 7, 1, 7 },
                                                  { 7, 4, 7, 5, 7 }, { 7, 1, 2, 2, 2 }, { 7, 5, 7, 5, 7 },
                                                  { 7, 5, 7, 1, 7 }, { 5, 5, 6, 5, 5 }, { 5, 7, 5, 5, 5 },
                                                  { 0, 0, 0, 0, 0 } };
    if(listing){
        const auto& ids=hud.listIds;
        const auto& costs=hud.listValues;
        const auto& display=ui.displayedList;
        v.map(compact, 9, 9, 0, 18);
        v.map(a.listWindow, 22, 9, 10, 18);
        listPlain = v.front;
        if(ui.listTextReady) {
            auto textMap = a.listMap;
            if(ui.ring)
                for(auto& entry : textMap) {
                    unsigned tile = entry.tile;
                    if(tile >= a.listTextTileBase && tile < a.listTextTileBase + 96u) {
                        unsigned relative = tile - a.listTextTileBase;
                        tile = a.listTextTileBase + ((relative / 16 + ui.ring * 2) % 6) * 16 + relative % 16;
                    } else if(tile >= a.listDigitTileBase && tile < (a.listDigitTileBase + 24u)) {
                        unsigned relative = tile - a.listDigitTileBase;
                        tile = a.listDigitTileBase + ((relative / 4 + ui.ring * 2) % 6) * 4 + relative % 4;
                    }
                    entry.tile = uint16_t(tile);
                }
            v.map(textMap,21,8,11,19);
        }
        listPlane=v.front;
        std::fill_n(v.tiles.begin() + a.listTextTileBase * tilePixelCount, 96 * tilePixelCount, 11);
        std::fill_n(v.tiles.begin() + a.listDigitTileBase * tilePixelCount, 24 * tilePixelCount, 11);
        const auto& digits = this->assets->battleListDigits;
        for(unsigned logical = 0; logical < 6; ++logical) {
            unsigned row = (logical + ui.ring * 2) % 6;
            int entry = display.rows[logical];
            if(entry < 0 || unsigned(entry) >= ids.size()) continue;
            unsigned id = ids[unsigned(entry)];
            if(hud.command == BattleCommandKind::Switch) {
                v.text(assets->characterInterface(id).nameGlyphs, assets->battle.listTextTileBase + row * 16, 4, 2, 11);
            } else {
                const auto& glyphs =
                    (hud.command == BattleCommandKind::Item ? this->assets->itemNames : this->assets->skillNames)
                        .at(id);
                v.text(glyphs, assets->battle.listTextTileBase + row * 16, 4, 2, 11);
            }
            const auto value = costs.at(unsigned(entry));
            if(value > 99) {
                // Two 8x16 cells, stored column first. Keep the original sheet for one or two digits.
                auto text = std::to_string(value);
                v.abbreviateNumber(text, 5);
                const auto advance = text.size() <= 4 ? 4u : 3u;
                unsigned left = 16 - (unsigned(text.size()) - 1) * advance - 3;
                for(char digit : text) {
                    const unsigned glyph = digit == 'K' ? 10u : digit == 'M' ? 11u : unsigned(digit - '0');
                    for(unsigned y = 0; y < 10; ++y)
                        for(unsigned x = 0; x < 3; ++x) {
                            if(!(miniFont3[glyph][y / 2] & (4u >> x))) continue;
                            const auto column = left + x;
                            const auto tile = a.listDigitTileBase + row * 4 + column / 8 * 2 + (y + 3) / 8;
                            v.tiles.at(tile * tilePixelCount + (y + 3) % 8 * 8 + column % 8) = 3;
                        }
                    left += advance;
                }
                continue;
            }
            if(value)
                for(unsigned j = 0; j < 2; ++j) {
                    unsigned digit = j ? value % 10 : value / 10;
                    for(unsigned k = 0; k < tilePixelCount * 2; ++k)
                        v.tiles[(assets->battle.listDigitTileBase + row * 4 + j * 2) * tilePixelCount + k] =
                            digits[digit * tilePixelCount * 2 + k];
                }
        }
    }
    auto panel = [&](BattlePanel kind, bool plain) -> const std::array<TileCell, 1024>& {
        return kind == BattlePanel::Enemy     ? enemyPlane
               : kind == BattlePanel::Command ? commandPlane
               : plain                                ? listPlain
                                                      : listPlane;
    };
    if(ui.stage==BattleMenuPresentation::Stage::Window){v.front=panel(ui.from,true);ui.window.compose(v.front,panel(ui.from,true),panel(ui.to,true));}
    else v.front=panel(ui.panel,false);
    for(unsigned y=144;y<216;++y)for(unsigned x=0;x<256;++x){unsigned p=v.pixel(v.front[(y/8)*32+x/8],x&7,y&7);out[y*320+x+32]=v.palette[p];}
    if(!ui.busy()&&ui.panel==BattlePanel::Enemy&&!enemyBarRows.empty()){
        static constexpr uint8_t miniFont4[13][5]={
            {15,9,9,9,15},{2,6,2,2,7},{15,1,15,8,15},{15,1,15,1,15},{9,9,15,1,1},
            {15,8,15,1,15},{15,8,15,9,15},{15,1,2,4,4},{15,9,15,9,15},{15,9,15,1,15},
            {9,10,12,10,9},{9,15,15,9,9},{0,0,0,0,0}
        };
        auto drawMiniHp=[&](uint64_t hp,int left,int right,int top,uint32_t ink){
            std::string label=std::to_string(hp);
            if(label.size()>6){
                if(hp>=1000000ull)label=std::to_string(hp/1000000ull)+"M";
                else label=std::to_string(hp/1000ull)+"K";
            }
            const int n=int(label.size());
            const int avail=right-left;
            const bool wide=n<=4;
            const int glyphW=wide?4:3;
            int gap=1;
            if(n>1){
                const int maxGap=wide?4:2;
                gap=std::clamp((avail-n*glyphW)/(n-1),1,maxGap);
            }
            const int totalW=n*glyphW+(n-1)*gap;
            int x=left+(avail-totalW)/2;
            for(char ch:label){
                const int idx=(ch>='0'&&ch<='9')?(ch-'0'):(ch=='K'?10:(ch=='M'?11:12));
                for(int r=0;r<5;++r){
                    const uint8_t bits=wide?miniFont4[idx][r]:miniFont3[idx][r];
                    for(int c=0;c<glyphW;++c){
                        if(!(bits&(1u<<(glyphW-1-c))))continue;
                        const int dx=x+c,dy=top+r;
                        if(dx+1<256&&dy+1<224)out[unsigned(dy+1)*320+unsigned(dx+1)+32]=0x081018;
                        if(dx>=0&&dx<256&&dy>=0&&dy<224)out[unsigned(dy)*320+unsigned(dx)+32]=ink;
                    }
                }
                x+=glyphW+gap;
            }
        };
        const int barLeft=49,barRight=73;
        const int innerW=barRight-barLeft-2;
        const uint32_t cBorder=v.palette[2],cBg=v.palette[11];
        const uint32_t cEnemyEdge=0xd84830,cEnemyCore=0xffb868,cEnemyFullTop=0xfff0a0,cEnemyFullBot=0xff5838;
        for(const auto& row:enemyBarRows){
            const int y0=152+int(row.row)*16;
            const int nameW=int(row.glyphs.size())*16;
            const int nameX=1+(48-nameW)/2;
            for(size_t g=0;g<row.glyphs.size();++g){
                const auto& rows=content.dialogueGlyph(row.glyphs[g]);
                const int gx=nameX+int(g)*16;
                for(int py=0;py<16;++py){
                    const unsigned bits=rows[size_t(py)];
                    for(int px=0;px<16;++px){
                        if(bits&(1u<<(15-px))){
                            const int dx=gx+px,dy=y0+py;
                            if(dx>=0&&dx<256&&dy>=0&&dy<224)out[unsigned(dy)*320+unsigned(dx)+32]=cBorder;
                        }
                    }
                }
            }
            const uint64_t maxHp=row.maxHp;
            const uint32_t hpInk=(maxHp&&row.hp<=combat_arithmetic::percent(maxHp,30))?0xffd060:cBorder;
            drawMiniHp(row.hp,barLeft,barRight,y0+1,hpInk);
            const int barTop=y0+8;
            const unsigned value=row.meter;
            const bool full=value>=33;
            const int fillW=full?innerW:int((value*unsigned(innerW))/33u);
            for(int py=0;py<7;++py){
                const int dy=barTop+py;
                for(int dx=barLeft;dx<barRight;++dx){
                    const bool leftCap=dx==barLeft,rightCap=dx==barRight-1;
                    if((leftCap||rightCap)&&(py==0||py==6))continue;
                    uint32_t col=cBg;
                    if(py==0||py==6||leftCap||rightCap){
                        col=(leftCap||rightCap)&&(py==1||py==5)?cEnemyEdge:cBorder;
                    }else{
                        const int ix=dx-barLeft-1;
                        if(ix<fillW){
                            if(full){
                                if(py==2||py==4)col=cEnemyFullBot;
                                else if(py==3)col=cEnemyFullTop;
                            }else{
                                if(py==2||py==4)col=cEnemyEdge;
                                else if(py==3)col=cEnemyCore;
                            }
                        }
                    }
                    out[unsigned(dy)*320+unsigned(dx)+32]=col;
                }
            }
        }
    }
    if(!withCursors) return compose();
    auto cursor = [&](unsigned tile, int x, int y, bool flip = false) {
        v.sprite(out, *hud.atlas, tile * tilePixelCount, x, y, 16, 16, 0, true, flip);
    };
    // Target selection retains a static copy of the command/list cursor
    // (10402A/1042BC/1046B8), while the active cursor has its own clock.
    const bool commandCursor=(!ui.busy()&&ui.panel==BattlePanel::Command&&hud.stage!=BattleMenuStage::Ready)||
        (ui.busy()&&ui.to==BattlePanel::List&&!ui.completing())||
        (ui.completing()&&ui.to==BattlePanel::Command&&ui.from!=BattlePanel::List)||
        ui.stage==BattleMenuPresentation::Stage::CommandInitialize;
    const bool listCursor=(!ui.busy()&&ui.panel==BattlePanel::List&&hud.stage>=BattleMenuStage::List)||(ui.completing()&&ui.to==BattlePanel::List);
    const bool pendingTarget=hud.stage==BattleMenuStage::Target&&!hud.targetMenuInitialized;
    if(commandCursor) {
        const unsigned localIndex = commandIndex % 6;
        const bool animate =
            hud.stage == BattleMenuStage::Command || pendingTarget || (ui.busy() && ui.to == BattlePanel::List);
        cursor(0x7c8, a.commandXy[localIndex * 2],
               a.commandXy[localIndex * 2 + 1] - (animate && hud.menuCursorAlternate ? 2 : 0));
    }
    if(listCursor){
        const int selected=int(hud.listCursor);
        cursor(0x7c4,76+(selected&1)*88-((hud.stage==BattleMenuStage::List||pendingTarget)&&hud.menuCursorAlternate?2:0),152+(selected/2)*24);
    }
    if(hud.anyReady && !ui.busy() && hud.stage == BattleMenuStage::Target && hud.targetMenuInitialized) {
        if(hud.target < 8) {
            const bool alternate = hud.targetAlly ? hud.menuCursorAlternate : hud.enemyCursorAlternate;
            cursor(0x7c4, hud.targetPosition[0] - (alternate ? 2 : 0), hud.targetPosition[1], !hud.targetAlly);
        }
    }
    if(ui.arrows.down)
        v.sprite(out, *hud.atlas, (0x7c0 + (ui.arrows.downAlternate ? 2 : 0)) * tilePixelCount, 232, 213, 16, 8, 0,
                 true);
    if(ui.arrows.up)
        v.sprite(out, *hud.atlas, (0x7c0 + (ui.arrows.upAlternate ? 2 : 0)) * tilePixelCount, 232, 145, 16, 8, 0, true,
                 false, true);
    if(ui.readyMarker.visible && ui.readyMarker.actor < hud.allies.size()) {
        unsigned slot = ui.readyMarker.actor;
        // CombatSetup coordinates are already normalized to the battle viewport.
        // Centre the 16px marker over the 32px ally sprite and sit it just above
        // the 40px sprite's head, instead of reapplying the old 128-pixel origin.
        v.sprite(out, *hud.atlas, (0x7cc + (ui.readyMarker.alternate ? 2 : 0)) * tilePixelCount, hud.unitX[slot] + 8,
                 hud.unitY[slot] - 7, 16, 8, 0, true);
    }
    return compose();
}
}
