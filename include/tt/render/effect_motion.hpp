#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <stdexcept>
#include <optional>
#include <algorithm>
#include <limits>
#include <utility>
namespace tt {
inline int moveEffectCoordinate(int position, int64_t delta) {
    const auto moved = int64_t(position) + delta;
    if(moved < std::numeric_limits<int>::min() || moved > std::numeric_limits<int>::max())
        throw std::overflow_error("Effect coordinate exceeds the viewport coordinate type");
    return int(moved);
}
// One source phase per invocation, independent of how often a frame calls it.
class LineScroll {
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
class LineReveal {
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
            line = int16_t(line + delta);
        }
        if(!any)running=false;
    }
    const std::array<int16_t,144>& values()const{return lines;}
    bool active()const{return running;}
    void clear(){running=initialized=false;lines={};waits={};}
private:
    std::array<int16_t,144> lines{};std::array<uint8_t,144> waits{};unsigned size=0,first=0;int16_t target=0,delta=0;bool running=false,initialized=false;
};

// Stop at the next complete trajectory, preserving the source's final displacement.
class TargetShake {
public:
    void begin(const std::vector<std::array<int, 2>>& deltas, std::optional<unsigned> cycles = {}) {
        if(deltas.empty() || (cycles && !*cycles)) throw std::runtime_error("Invalid shake trajectory");
        path=deltas;index=0;offset={};running=true;stopRequested=false;bounded=cycles.has_value();remaining=cycles.value_or(0);
    }
    void requestStop(){stopRequested=true;}
    std::array<int,2> step(){
        if(!running)return {};
        if(index==path.size()){
            if((bounded && !--remaining) || stopRequested) {
                running = false;
                return {};
            }
            index=0;
        }
        const auto delta=path[index++];
        for(unsigned i = 0; i < 2; ++i) offset[i] = moveEffectCoordinate(offset[i], delta[i]);
        return delta;
    }
    bool active()const{return running;}
    const std::array<int,2>& displacement()const{return offset;}
    void clear(){running=false;stopRequested=false;index=0;offset={};}
private:
    std::vector<std::array<int,2>> path;
    std::array<int,2> offset{};
    unsigned index=0;
    unsigned remaining = 0;
    bool running=false,stopRequested=false,bounded=false;
};

// The battle interrupt alternates the window between line zero and line 144.
class WindowFlash {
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

// A trajectory advances on its own delay, frame period and blink clock.
class EffectPath {
public:
    struct Clip {std::vector<std::array<int,2>> steps;bool repeats=false,removes=false;int blinkFrom=-1;};
    void begin(Clip value, unsigned period, unsigned firstTick, unsigned delay = 0, bool mirrorX = false,
               bool mirrorY = false) {
        if(value.steps.empty() || !period || !firstTick) throw std::runtime_error("Invalid effect trajectory");
        clip=std::move(value);rate=period;ticks=firstTick;wait=delay;flipX=mirrorX;flipY=mirrorY;index=0;running=true;blink=false;
    }
    void step(int& x,int& y,bool& present,bool& hidden){
        if(!running||!present)return;
        if(wait) {
            if(--wait) return;
            hidden = false;
        }
        if(blink)hidden=!hidden;
        if(--ticks) return;
        ticks = rate;
        if(index==clip.steps.size()){
            if(clip.repeats)index=0;
            else {running=false;if(clip.removes)present=false;return;}
        }
        if(clip.blinkFrom>=0&&index>=unsigned(clip.blinkFrom))blink=true;
        const int64_t dx = clip.steps[index][0], dy = clip.steps[index][1];
        x = moveEffectCoordinate(x, flipX ? -dx : dx);
        y = moveEffectCoordinate(y, flipY ? -dy : dy);
        ++index;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    Clip clip;
    unsigned index = 0, rate = 0, ticks = 0, wait = 0;
    bool running=false,blink=false,flipX=false,flipY=false;
};

// Integer line motion distributes the minor movement along the major axis.
class EffectLine {
public:
    enum class Mode {Once,Return,ContinuousReverse};
    void begin(int destinationX, int destinationY, unsigned speed, bool fixedDepth, Mode travel = Mode::Once) {
        if(!speed)throw std::runtime_error("Zero effect line speed");
        targetX = destinationX;
        targetY = destinationY;
        rate = speed;
        fixed = fixedDepth;
        mode = travel;
        initialized=false;running=true;returnLeg=false;
    }
    void step(int& x,int& y,int& depth,bool spritePresent=true){
        if(!running)return;
        if(!spritePresent){running=false;return;}
        if(!initialized){
            const int64_t sx = int64_t(targetX) - x, sy = int64_t(targetY) - y;
            uint64_t major = uint64_t(sx < 0 ? -sx : sx), minor = uint64_t(sy < 0 ? -sy : sy);
            negativeX=sx<0;negativeY=sy<0;swapped=major<minor;if(swapped)std::swap(major,minor);
            const auto steps = major / rate;
            if(!steps) {
                running = false;
                return;
            }
            minorRate = minor / steps;
            remainder = minor % steps;
            error = 0;
            left = period = steps;
            if(mode==Mode::ContinuousReverse){negativeX=!negativeX;negativeY=!negativeY;}
            initialized=true;return;
        }
        int64_t dx = rate, dy = int64_t(minorRate);
        error += remainder;
        if(error >= period) {
            error -= period;
            ++dy;
        }
        if(swapped)std::swap(dx,dy);
        if(negativeX) dx = -dx;
        if(negativeY) dy = -dy;
        x = moveEffectCoordinate(x, dx);
        y = moveEffectCoordinate(y, dy);
        if(!fixed) depth = moveEffectCoordinate(depth, dy);
        if(mode==Mode::ContinuousReverse)return;
        if(--left) return;
        if(mode==Mode::Return){if(!returnLeg){returnLeg=true;left=period;negativeX=!negativeX;negativeY=!negativeY;return;}}
        else {x=targetX;y=targetY;}
        running=false;
    }
    bool active()const{return running;}
    void clear(){running=false;}
private:
    int targetX = 0, targetY = 0;
    unsigned rate = 0;
    uint64_t minorRate = 0, remainder = 0, error = 0, left = 0, period = 0;
    Mode mode=Mode::Once;
    bool initialized=false,running=false,fixed=false,returnLeg=false,negativeX=false,negativeY=false,swapped=false;
};

inline std::array<int64_t, 2> effectOrbit(const std::array<uint16_t, 91>& sine, unsigned angle, unsigned radius) {
    const unsigned quadrant=(angle/90)&3,offset=angle%90;
    const auto s = int64_t(sine[offset]) * radius / 10000, c = int64_t(sine[90 - offset]) * radius / 10000;
    switch(quadrant){
    case 0: return { c, -s };
    case 1: return { -s, -c };
    case 2: return { -c, s };
    default: return { s, c };
    }
}
}
