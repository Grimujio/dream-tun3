#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <stdexcept>
#include <optional>
#include <algorithm>
#include <utility>
namespace tt {
// One source phase per invocation, independent of how often a frame calls it.
class OriginalLineScroll {
public:
    void begin(const std::vector<int>& values){
        if(values.empty()||values.size()>256)throw std::runtime_error("Invalid line-scroll period");
        for(auto value:values)if(value< -128||value>=127)throw std::runtime_error("Invalid line-scroll displacement");
        path=values;phase=0;lines={};running=true;
    }
    void step(){
        if(!running)return;
        for(unsigned y=0;y<lines.size();++y)lines[y]=int16_t(path[(phase+y)%path.size()]);
        phase=(phase+1)%unsigned(path.size());
    }
    const std::array<int16_t,144>& values()const{return lines;}
    bool active()const{return running;}
    void clear(){running=false;phase=0;lines={};}
private:
    std::vector<int> path;
    std::array<int16_t,144> lines{};
    unsigned phase=0;
    bool running=false;
};

// Each invocation advances eligible lines once; the owning frame may call twice.
class OriginalLineReveal {
public:
    void begin(unsigned count,uint8_t distance,bool reverse=false,unsigned firstLine=0){
        if(!count||count>144||firstLine+count>144)throw std::runtime_error("Invalid line reveal extent");
        size=count;first=firstLine;target=int16_t(reverse?-int(distance)*16:int(distance)*16);delta=reverse?-8:8;lines={};waits={};running=true;initialized=false;
    }
    void step(){
        if(!running)return;
        if(!initialized){for(unsigned i=0;i<size;++i)waits[i]=uint8_t(i);initialized=true;return;}
        bool any=false;for(unsigned i=0;i<size;++i){auto& line=lines[first+i];if(line==target)continue;any=true;
            if(waits[i]&&--waits[i])continue;
            line=int16_t(uint16_t(line+delta));}
        if(!any)running=false;
    }
    const std::array<int16_t,144>& values()const{return lines;}
    bool active()const{return running;}
    void clear(){running=initialized=false;lines={};waits={};}
private:
    std::array<int16_t,144> lines{};std::array<uint8_t,144> waits{};unsigned size=0,first=0;int16_t target=0,delta=0;bool running=false,initialized=false;
};

// Stop at the next complete trajectory, preserving the source's final displacement.
class OriginalTargetShake {
public:
    void begin(const std::vector<std::array<int,2>>& deltas,std::optional<uint8_t> cycles={}){
        if(deltas.empty())throw std::runtime_error("Empty shake trajectory");
        path=deltas;index=0;offset={};running=true;stopRequested=false;bounded=cycles.has_value();remaining=cycles.value_or(0);
    }
    void requestStop(){stopRequested=true;}
    std::array<int,2> step(){
        if(!running)return {};
        if(index==path.size()){
            if((bounded&&!(remaining=uint8_t(remaining-1)))||stopRequested){running=false;return {};}
            index=0;
        }
        const auto delta=path[index++];
        for(unsigned i=0;i<2;++i)offset[i]=int16_t(uint16_t(offset[i]+delta[i]));
        return delta;
    }
    bool active()const{return running;}
    const std::array<int,2>& displacement()const{return offset;}
    void clear(){running=false;stopRequested=false;index=0;offset={};}
private:
    std::vector<std::array<int,2>> path;
    std::array<int,2> offset{};
    unsigned index=0;
    uint8_t remaining=0;
    bool running=false,stopRequested=false,bounded=false;
};

// The battle interrupt alternates the window between line zero and line 144.
class OriginalWindowFlash {
public:
    void begin(){running=true;stopping=false;phase=false;}
    void step(){
        if(!running)return;
        if(stopping){clear();return;}
        top=phase?144:0;phase=!phase;
    }
    void requestStop(){stopping=true;}
    void clear(){running=stopping=phase=false;top=144;}
    bool active()const{return running;}
    unsigned position()const{return top;}
private:
    bool running=false,stopping=false,phase=false;
    unsigned top=144;
};

// Declarative byte trajectories retain their own delay, tick and blink clocks.
class OriginalEffectPath {
public:
    struct Clip {std::vector<std::array<int,2>> steps;bool repeats=false,removes=false;int blinkFrom=-1;};
    void begin(Clip value,uint8_t period,uint8_t firstTick,uint8_t delay=0,bool mirrorX=false,bool mirrorY=false){
        if(value.steps.empty())throw std::runtime_error("Empty effect trajectory");
        clip=std::move(value);rate=period;ticks=firstTick;wait=delay;flipX=mirrorX;flipY=mirrorY;index=0;running=true;blink=false;
    }
    void step(int& x,int& y,bool& present,bool& hidden){
        if(!running||!present)return;
        if(wait){wait=uint8_t(wait-1);if(wait)return;hidden=false;}
        if(blink)hidden=!hidden;
        ticks=uint8_t(ticks-1);if(ticks)return;ticks=rate;
        if(index==clip.steps.size()){
            if(clip.repeats)index=0;
            else {running=false;if(clip.removes)present=false;return;}
        }
        if(clip.blinkFrom>=0&&index>=unsigned(clip.blinkFrom))blink=true;
        int8_t dx=int8_t(clip.steps[index][0]),dy=int8_t(clip.steps[index][1]);
        if(flipX)dx=int8_t(uint8_t(-int(dx)));
        if(flipY)dy=int8_t(uint8_t(-int(dy)));
        x=uint16_t(x+dx);y=uint16_t(y+dy);++index;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    Clip clip;unsigned index=0;uint8_t rate=0,ticks=0,wait=0;
    bool running=false,blink=false,flipX=false,flipY=false;
};

// Integer line motion preserves the original WORD positions and byte accumulators.
class OriginalEffectLine {
public:
    enum class Mode {Once,Return,ContinuousReverse};
    void begin(int destinationX,int destinationY,uint8_t speed,bool fixedDepth,Mode travel=Mode::Once){
        if(!speed)throw std::runtime_error("Zero effect line speed");
        targetX=uint16_t(destinationX);targetY=uint16_t(destinationY);rate=speed;fixed=fixedDepth;mode=travel;
        initialized=false;running=true;returnLeg=false;
    }
    void step(int& x,int& y,int& depth,bool spritePresent=true){
        if(!running)return;
        if(!spritePresent){running=false;return;}
        if(!initialized){
            int sx=int16_t(uint16_t(targetX-uint16_t(x))),sy=int16_t(uint16_t(targetY-uint16_t(y)));
            unsigned major=unsigned(sx<0?-sx:sx),minor=unsigned(sy<0?-sy:sy);
            negativeX=sx<0;negativeY=sy<0;swapped=major<minor;if(swapped)std::swap(major,minor);
            unsigned steps=major/rate;if(!steps){running=false;return;}
            minorRate=uint8_t(minor/steps);remainder=uint8_t(minor%steps);error=0;left=period=uint8_t(steps);
            if(mode==Mode::ContinuousReverse){negativeX=!negativeX;negativeY=!negativeY;}
            initialized=true;return;
        }
        uint8_t dx=rate,dy=minorRate,value=uint8_t(remainder+error);
        if(value){if(value>=period){value=uint8_t(value-period);dy=uint8_t(dy+1);}error=value;}
        if(swapped)std::swap(dx,dy);
        if(negativeX)dx=uint8_t(0-dx);
        if(negativeY)dy=uint8_t(0-dy);
        x=uint16_t(x+int8_t(dx));y=uint16_t(y+int8_t(dy));if(!fixed)depth=uint16_t(depth+int8_t(dy));
        if(mode==Mode::ContinuousReverse)return;
        left=uint8_t(left-1);if(left)return;
        if(mode==Mode::Return){if(!returnLeg){returnLeg=true;left=period;negativeX=!negativeX;negativeY=!negativeY;return;}}
        else {x=targetX;y=targetY;}
        running=false;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    uint16_t targetX=0,targetY=0;
    uint8_t rate=0,minorRate=0,remainder=0,error=0,left=0,period=0;
    Mode mode=Mode::Once;
    bool initialized=false,running=false,fixed=false,returnLeg=false,negativeX=false,negativeY=false,swapped=false;
};

inline std::array<uint16_t,2> originalEffectOrbit(const std::array<uint16_t,91>& sine,uint16_t angle,uint16_t radius){
    const unsigned quadrant=(angle/90)&3,offset=angle%90;
    const unsigned s=unsigned(sine[offset])*radius/10000,c=unsigned(sine[90-offset])*radius/10000;
    switch(quadrant){
    case 0:return {uint16_t(c),uint16_t(0-s)};
    case 1:return {uint16_t(0-s),uint16_t(0-c)};
    case 2:return {uint16_t(0-c),uint16_t(s)};
    default:return {uint16_t(s),uint16_t(c)};
    }
}
}
