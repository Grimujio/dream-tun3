#pragma once
#include "tt/core/input.hpp"
#include "tt/core/tile_data.hpp"
#include <array>
#include <cstdint>

namespace tt {
// Original 103EAE initializes separate clocks; 105C54 advances only visible
// cursors, before menu input. Hiding or moving a cursor preserves its phase.
struct BattleCursor {
    uint8_t remaining=6;
    bool alternate=false;
    void step(bool visible){if(visible&&!--remaining){remaining=6;alternate=!alternate;}}
};
struct BattleReadyMarker {
    uint8_t remaining=9;
    bool visible=false,alternate=false,selecting=false;
    unsigned actor=0;
    void step(){if(visible&&!--remaining){remaining=9;alternate=!alternate;}}
};
struct BattleScrollArrows {
    uint8_t remaining=1;
    bool up=false,down=false,upAlternate=false,downAlternate=false;
    void step(bool enabled, unsigned first, unsigned count) {
        if(!enabled)return;
        up = first != 0;
        down = first + 6 < count;
        if(--remaining)return;
        remaining=6;
        if(up){upAlternate=!upAlternate;if(down)downAlternate=upAlternate;}
        else if(down)downAlternate=!downAlternate;
    }
    void hide(){up=down=false;}
};
// 105296/1053DA move the TOP rows of each window down while shrinking,
// then expand the replacement from its top row. This is a tile-plane change,
// not a screen-space clip or an eight-frame delay before a static redraw.
struct BattleWindow {
    unsigned phase=8;
    bool paired=false;
    bool active()const{return phase<8;}
    void begin(bool both){paired=both;phase=0;}
    void advance(){if(active())++phase;}
    void compose(std::array<TileCell, 1024>& plane, const std::array<TileCell, 1024>& oldPlane,
                 const std::array<TileCell, 1024>& newPlane) const {
        if(!active())return;
        unsigned first=phase<4?20+phase*2:32-phase*2;
        const auto& source=phase<4?oldPlane:newPlane;
        for(unsigned y=18;y<27;++y)for(unsigned x=0;x<32;++x){
            if(x==9||(!paired&&x>=10))continue;
            plane[y * 32 + x] = y < first ? TileCell{} : source[(18 + y - first) * 32 + x];
        }
    }
};
// Six visible positions in a two-column scrolling window. The cursor can
// rest on an empty position, but only a populated row may be confirmed.
struct BattleList {
    unsigned cursor = 0, first = 0;
    uint8_t repeat = 9;
    std::array<int,6> rows{{-1,-1,-1,-1,-1,-1}};
    unsigned index() const { return first + cursor; }
    bool hasSelectedEntry() const { return rows[cursor] >= 0; }
    void begin(unsigned selected,unsigned count){
        if(selected>=count)selected=0;
        cursor = selected % 6;
        first = selected - cursor;
        repeat = 9;
        if(count > 6 && first + 6 > count) {
            const unsigned shift = (first + 6 - count) / 2 * 2;
            cursor += shift;
            first -= shift;
        }
        refreshRows(count);
    }
    void scroll(bool up,unsigned count){
        first = up ? first - 2 : first + 2;
        refreshRows(count);
    }
    bool move(const InputFrame& input,unsigned count){
        for(unsigned direction=0;direction<inputDirections.size();++direction){
            const auto action=inputDirections[direction];
            if(!input.isPressed(action)){if(!input.isHeld(action))continue;if(--repeat)return false;repeat=2;}
            if(direction==0){if(cursor>=2)cursor-=2;else {if(!first)return false;scroll(true,count);}return true;}
            if(direction == 1) {
                if(cursor < 4)
                    cursor += 2;
                else {
                    if(first + 6 >= count) return false;
                    scroll(false, count);
                }
                return true;
            }
            if(direction==2){if(cursor)--cursor;else {if(!first)return false;scroll(true,count);cursor=1;}return true;}
            if(cursor != 5)
                ++cursor;
            else {
                if(first + 6 >= count) return false;
                scroll(false, count);
                cursor = 4;
            }
            return true;
        }
        repeat=9;return false;
    }

private:
    void refreshRows(unsigned count) {
        for(unsigned i = 0; i < rows.size(); ++i) rows[i] = first + i < count ? int(first + i) : -1;
    }
};
enum class BattlePanel {Enemy,Command,List};
// Declarative UI transfer phases, not emulated RAM/VDP state. Initial list
// preparation precedes the two video transfers; scrolling transfers once.
struct BattleMenuPresentation {
    enum class Stage {Stable,ListInitialize,ListBuild,ListRequest,ListFirstUpload,ListSecondUpload,Window,CommandInitialize};
    bool listTextReady=false,scrollPending=false;
    unsigned ring=0,pendingRing=0;
    BattlePanel panel=BattlePanel::Enemy,from=BattlePanel::Enemy,to=BattlePanel::Enemy;
    Stage stage=Stage::Stable;
    BattleWindow window;
    BattleList displayedList,pendingList;
    BattleReadyMarker readyMarker;
    BattleScrollArrows arrows;
    bool busy()const{return stage!=Stage::Stable;}
    bool completing()const{return stage==Stage::Window&&window.phase==7;}
    bool listClockOpen()const{return panel==BattlePanel::List||(stage==Stage::Window&&window.paired);}
    void begin(BattlePanel destination){
        from=panel;to=destination;scrollPending=false;
        if(destination==BattlePanel::List){ring=pendingRing=0;listTextReady=false;stage=Stage::ListInitialize;}
        else{window.begin(from==BattlePanel::List);stage=Stage::Window;}
    }
    // Returns whether the frame may process menu input. Window completion
    // initializes commands; the list's map becomes visible on the next frame.
    bool advance(){
        if(scrollPending){displayedList=pendingList;ring=pendingRing;scrollPending=false;}
        switch(stage){
        case Stage::Stable:return true;
        case Stage::ListInitialize:stage=Stage::ListBuild;break;
        case Stage::ListBuild:stage=Stage::ListRequest;break;
        case Stage::ListRequest:stage=Stage::ListFirstUpload;break;
        case Stage::ListFirstUpload:displayedList=pendingList;stage=Stage::ListSecondUpload;break;
        case Stage::ListSecondUpload:window.begin(true);stage=Stage::Window;break;
        case Stage::CommandInitialize:stage=Stage::Stable;return true;
        case Stage::Window:
            window.advance();
            if(!window.active()){
                panel=to;
                if(to==BattlePanel::List){listTextReady=true;displayedList=pendingList;stage=Stage::Stable;return true;}
                stage=from==BattlePanel::List?Stage::CommandInitialize:Stage::Stable;
                return from!=BattlePanel::List;
            }
            break;
        }
        return false;
    }
};
}
