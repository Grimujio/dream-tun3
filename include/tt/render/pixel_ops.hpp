#pragma once
#include <algorithm>
#include <cstdint>

namespace tt {
// The battle area is 256 pixels wide, centred inside the 320-pixel playfield.
inline constexpr int battleAreaWidth = 256;
// A Mega Drive palette word holds three 3-bit levels; each expands to an 8-bit channel.
inline uint32_t mdColorToRgb(unsigned word){
    const auto expand=[](unsigned level){return (level<<5)|(level<<2)|(level>>1);};
    return (expand((word>>1)&7)<<16)|(expand((word>>5)&7)<<8)|expand((word>>9)&7);
}
// Source-over blend of two RGB colours.
inline uint32_t blendRgb(uint32_t background,uint32_t foreground,unsigned alpha){
    if(alpha==255)return foreground&0xffffff;
    uint32_t value=0;
    for(unsigned shift:{0u,8u,16u})value|=((((foreground>>shift)&255)*alpha+((background>>shift)&255)*(255-alpha)+127)/255)<<shift;
    return value;
}
// A colour wash over an RGB value, as a flash or a spell tint.
inline uint32_t tintRgb(uint32_t rgb,uint32_t tintColor,unsigned alpha){
    return blendRgb(rgb,tintColor,alpha);
}
// A brightness shift in palette steps; colours that sit on a palette level keep its spacing.
inline uint32_t gradeRgbBrightness(uint32_t rgb,int brightness){
    if(!brightness)return rgb&0xffffff;
    const auto expand=[](int level){return (level<<5)|(level<<2)|(level>>1);};
    uint32_t transformed=0;
    for(unsigned shift:{0u,8u,16u}){
        const int channel=(rgb>>shift)&255,level=(channel*7+127)/255;
        const int graded=channel==expand(level)?expand(std::clamp(level+brightness,0,7)):std::clamp(channel+brightness*255/7,0,255);
        transformed|=uint32_t(graded)<<shift;
    }
    return transformed;
}
}
