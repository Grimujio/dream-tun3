#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace tt {
// A bounded palette transition, independent of source addresses and game state.
class OriginalPaletteFade {
public:
    void begin(unsigned first,const std::vector<uint16_t>& colors,uint8_t interval,uint8_t cycles){
        if(colors.empty()||first>64||colors.size()>64-first)throw std::runtime_error("Palette fade outside palette");
        offset=first;count=unsigned(colors.size());
        for(unsigned i=0;i<count;++i)target[i]=colors[i];
        delay=ticks=interval;remaining=cycles;running=true;
    }
    void step(std::array<uint16_t,64>& palette){
        if(!running)return;
        ticks=uint8_t(ticks-1);if(ticks)return;
        ticks=delay;
        for(unsigned i=0;i<count;++i){
            const unsigned current=palette[offset+i],goal=target[i];unsigned result=0;
            for(unsigned shift=0;shift<=8;shift+=4){
                const unsigned mask=15u<<shift,step=2u<<shift;unsigned value=current&mask,wanted=goal&mask;
                if(wanted<value)value=(value-step)&65535;
                else if(wanted>value)value=(value+step)&65535;
                result|=value;
            }
            palette[offset+i]=uint16_t(result);
        }
        remaining=uint8_t(remaining-1);if(!remaining)running=false;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    std::array<uint16_t,64> target{};
    unsigned offset=0,count=0;
    uint8_t delay=0,ticks=0,remaining=0;
    bool running=false;
};

class OriginalPaletteFlash {
public:
    void begin(const std::vector<uint16_t>& colors,bool repeat=false){
        if(colors.size()!=14)throw std::runtime_error("Effect flash requires fourteen colors");
        for(unsigned i=0;i<14;++i)target[i]=colors[i];
        running=true;initialized=false;ticks=1;remaining=60;continuous=repeat;
    }
    void step(std::array<uint16_t,64>& palette){
        if(!running)return;
        if(!initialized){palette[48]=palette[49]=0;for(unsigned i=0;i<14;++i)palette[50+i]=target[i];initialized=true;}
        if(!--ticks){ticks=2;auto first=palette[50];for(unsigned i=50;i<63;++i)palette[i]=palette[i+1];palette[63]=first;}
        if(!continuous&&!--remaining)running=false;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    std::array<uint16_t,14> target{};
    unsigned ticks=0,remaining=0;
    bool running=false,initialized=false,continuous=false;
};

// Repeated fades share the same transition clock as their owning effect.
// A stop request first forces a restore, then waits for it to finish.
class OriginalPaletteAlternation {
public:
    void begin(unsigned first,const std::vector<uint16_t>& colors,uint8_t interval,uint8_t cycles,uint8_t pause){
        if(colors.empty()||first>64||colors.size()>64-first)throw std::runtime_error("Palette pulse outside palette");
        offset=first;bright=colors;delay=interval;rounds=cycles;gap=pause;
        ticks=1;running=true;initialized=lit=stopping=forced=false;
    }
    void step(std::array<uint16_t,64>& palette,OriginalPaletteFade& fade){
        if(!running)return;
        if(!initialized){saved.assign(palette.begin()+offset,palette.begin()+offset+bright.size());initialized=true;}
        if(stopping&&!forced){forced=true;lit=false;fade.begin(offset,saved,delay,rounds);return;}
        if(fade.active())return;
        if(lit){lit=false;fade.begin(offset,saved,delay,rounds);return;}
        if(stopping){running=false;return;}
        ticks=uint8_t(ticks-1);if(ticks)return;
        ticks=gap;lit=true;fade.begin(offset,bright,delay,rounds);
    }
    void requestStop(){stopping=true;}
    bool active()const{return running;}
    void clear(){running=false;}
private:
    std::vector<uint16_t> bright,saved;
    unsigned offset=0;
    uint8_t delay=0,rounds=0,gap=0,ticks=0;
    bool running=false,initialized=false,lit=false,stopping=false,forced=false;
};

// One flash followed by restoration; overlapping impact requests share the flash.
class OriginalPaletteBurst {
public:
    void begin(unsigned first,const std::vector<uint16_t>& colors,uint8_t interval,uint8_t cycles){
        if(stage)return;
        if(colors.empty()||first>64||colors.size()>64-first)throw std::runtime_error("Palette burst outside palette");
        offset=first;bright=colors;delay=interval;rounds=cycles;stage=1;
    }
    void step(std::array<uint16_t,64>& palette,OriginalPaletteFade& fade){
        if(stage==1){saved.assign(palette.begin()+offset,palette.begin()+offset+bright.size());fade.begin(offset,bright,delay,rounds);stage=2;}
        else if(stage==2&&!fade.active()){fade.begin(offset,saved,delay,rounds);stage=3;}
        else if(stage==3&&!fade.active())stage=0;
    }
    bool active()const{return stage!=0;}
    void clear(){stage=0;}
private:
    std::vector<uint16_t> bright,saved;unsigned offset=0,stage=0;uint8_t delay=0,rounds=0;
};

class OriginalPaletteCycle {
public:
    void begin(unsigned first,unsigned colors,uint8_t interval,bool backwards=false){
        if(!colors||first>64||colors>64-first)throw std::runtime_error("Palette cycle outside palette");
        offset=first;count=colors;delay=interval;ticks=1;reverse=backwards;running=true;
    }
    void step(std::array<uint16_t,64>& palette){
        if(!running)return;
        ticks=uint8_t(ticks-1);if(ticks)return;ticks=delay;
        if(reverse){auto last=palette[offset+count-1];for(unsigned i=count-1;i>0;--i)palette[offset+i]=palette[offset+i-1];palette[offset]=last;}
        else {auto first=palette[offset];for(unsigned i=1;i<count;++i)palette[offset+i-1]=palette[offset+i];palette[offset+count-1]=first;}
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    unsigned offset=0,count=0;
    uint8_t delay=0,ticks=0;
    bool running=false,reverse=false;
};
}
