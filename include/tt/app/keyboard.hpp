#pragma once
#include <cstdint>
namespace tt {
struct KeyboardBindings {
    static bool titleConfirm(unsigned key){return key==13||key=='J'||key=='L'||key==32;}
    static bool titleCancel(unsigned key){return key==27||key=='K';}
    template<class Down> static uint8_t buttons(Down down){
        uint8_t held=0;
        if(down(0x26)||down('W'))held|=1;
        if(down(0x28)||down('S'))held|=2;
        if(down(0x25)||down('A'))held|=4;
        if(down(0x27)||down('D'))held|=8;
        if(down('K')||down(27))held|=16;
        if(down('L'))held|=32;
        if(down('J')||down(13))held|=64;
        if(down('1')||down(0x61)||down('N'))held|=128;
        return held;
    }
};
}
