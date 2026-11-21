#pragma once
#include "tt/core/input.hpp"
namespace tt {
struct KeyboardBindings {
    static bool titleConfirm(unsigned key){return key==13||key=='J'||key=='L'||key==32;}
    static bool titleCancel(unsigned key){return key==27||key=='K';}
    template<class Down> static InputActions actions(Down down){
        InputActions held;
        if(down(0x26)||down('W'))held|=InputAction::North;
        if(down(0x28)||down('S'))held|=InputAction::South;
        if(down(0x25)||down('A'))held|=InputAction::West;
        if(down(0x27)||down('D'))held|=InputAction::East;
        if(down('K')||down(27))held|=InputAction::Cancel;
        if(down('L'))held|=InputAction::Menu;
        if(down('J')||down(13))held|=InputAction::Confirm;
        if(down('1')||down(0x61)||down('N'))held|=InputAction::WorldMap;
        return held;
    }
};
}
