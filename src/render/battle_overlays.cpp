#include "tt/render/battle_overlays.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
BattleOverlays::BattleOverlays(const Json& presentation)
    :path(presentation.at("popup_y").get<std::vector<int>>()),
     colors(presentation.at("popup_colors").get<std::array<uint16_t,5>>()){
    for(const auto& source:presentation.at("status_animations")){
        IconClip clip{source.at("frames").get<std::vector<std::array<unsigned,2>>>(),
                      source.at("loop").get<bool>()};
        if(clip.frames.empty())throw std::runtime_error("Empty battle status animation");
        const unsigned first=clip.frames.front()[0];
        if(!clips.emplace(first,std::move(clip)).second)throw std::runtime_error("Duplicate battle status animation");
    }
}

void BattleOverlays::begin(){
    end();
    active=true;
}

void BattleOverlays::end() noexcept{
    active=false;
    icons={};
    for(auto& track:popups){
        track.current.reset();
        track.waiting.clear();
        track.concurrent.clear();
    }
}

void BattleOverlays::FloatingNumber::reveal(const std::array<int,4>& bounds){
    const int offset=sprite.kind==5?20:int(std::to_string(sprite.amount).size()*4);
    const int bottom = bounds[1] + ((bounds[3] + 1) & 255);
    sprite.xOffset=bounds[2]/2-offset+staggerX;
    sprite.y = bottom - 9 + staggerY;
    // Battle sprites are sorted from greater depth to smaller depth, and earlier
    // sprites claim occupied pixels first. Keep the number strictly in front of
    // its target model's bottom without moving its authored float origin.
    sprite.depth = bounds[1] + bounds[3] + 1;
    visible=true;
}

bool BattleOverlays::FloatingNumber::advance(const std::vector<int>& path){
    if(step<path.size())sprite.y+=path[step++];
    else if(hold)--hold;
    else return false;
    return true;
}

void BattleOverlays::reveal(FloatingNumber& number,const std::array<int,4>& bounds,
                            std::array<uint16_t,64>& palette) const {
    number.reveal(bounds);
    if(number.sprite.kind<5){
        palette[49]=0;
        palette[50]=colors.at(number.sprite.kind);
    }
}

void BattleOverlays::showPopup(unsigned slot,uint64_t amount,unsigned kind,bool waitingForImpact,
                               const std::array<int,4>& bounds,std::array<uint16_t,64>& palette){
    if(kind<1||kind>5||!active)throw std::runtime_error("Invalid battle popup");
    auto& track=popups.at(slot);
    FloatingNumber number{{kind,amount}};
    if(track.current||!track.waiting.empty()){
        track.waiting.push_back(number);
        return;
    }
    track.current=number;
    if(!waitingForImpact)reveal(*track.current,bounds,palette);
}

void BattleOverlays::showStaggeredPopup(unsigned slot,uint64_t amount,unsigned kind,unsigned delayAfterPrimary,
                                        int offsetX,int offsetY,const std::array<int,4>& bounds,
                                        std::array<uint16_t,64>& palette,bool nonBlocking){
    if(kind<1||kind>5||!active)throw std::runtime_error("Invalid battle popup");
    auto& track=popups.at(slot);
    FloatingNumber number{{kind,amount}};
    number.delay=delayAfterPrimary;
    number.staggerX=offsetX;
    number.staggerY=offsetY;
    number.nonBlocking=nonBlocking;
    number.waitPrimaryReveal=track.current&&!track.current->visible;
    if(!number.waitPrimaryReveal&&number.delay==0)reveal(number,bounds,palette);
    track.concurrent.push_back(std::move(number));
}

void BattleOverlays::stepPopup(unsigned slot,bool impactActive,const std::array<int,4>& bounds,
                               std::array<uint16_t,64>& palette){
    auto& track=popups.at(slot);
    if(!track.current){
        if(!track.waiting.empty()){
            track.current=track.waiting.front();
            track.waiting.pop_front();
            reveal(*track.current,bounds,palette);
        }
    }else if(!track.current->visible){
        if(!impactActive)reveal(*track.current,bounds,palette);
    }else if(!track.current->advance(path)){
        track.current.reset();
    }
    for(auto it=track.concurrent.begin();it!=track.concurrent.end();){
        auto& item=*it;
        if(!item.visible){
            if(item.waitPrimaryReveal){
                if(!track.current||track.current->visible)item.waitPrimaryReveal=false;
                ++it;
                continue;
            }
            if(item.delay&&--item.delay){
                ++it;
                continue;
            }
            reveal(item,bounds,palette);
            ++it;
            continue;
        }
        if(!item.advance(path))it=track.concurrent.erase(it);
        else ++it;
    }
}

const BattlePopup* BattleOverlays::popup(unsigned slot) const{
    const auto& current=popups.at(slot).current;
    return current&&current->visible?&current->sprite:nullptr;
}

std::vector<BattlePopup> BattleOverlays::slotPopups(unsigned slot) const{
    std::vector<BattlePopup> result;
    const auto& track=popups.at(slot);
    if(track.current&&track.current->visible)result.push_back(track.current->sprite);
    for(const auto& item:track.concurrent)if(item.visible)result.push_back(item.sprite);
    return result;
}

bool BattleOverlays::hasActiveTrack(unsigned slot) const{
    const auto& track=popups.at(slot);
    return track.current||!track.waiting.empty()||!track.concurrent.empty();
}

bool BattleOverlays::hasPopup(unsigned slot) const{
    const auto& track=popups.at(slot);
    if(track.current||!track.waiting.empty())return true;
    return std::any_of(track.concurrent.begin(),track.concurrent.end(),
                       [](const FloatingNumber& item){return !item.nonBlocking;});
}

bool BattleOverlays::hasPopups() const{
    return std::any_of(popups.begin(),popups.end(),[](const PopupTrack& track){
        if(track.current||!track.waiting.empty())return true;
        return std::any_of(track.concurrent.begin(),track.concurrent.end(),
                           [](const FloatingNumber& item){return !item.nonBlocking;});
    });
}

void BattleOverlays::Icon::step(unsigned frame,const IconClip& clip){
    if(frame!=source){
        source=frame;
        index=0;
        ticks=uint8_t(clip.frames.front()[1]);
        stopped=false;
    }
    if(stopped||--ticks)return;
    const unsigned next=index+1;
    if(next>=clip.frames.size()&&!clip.loop){
        stopped=true;
        return;
    }
    index=next<clip.frames.size()?next:0;
    ticks=uint8_t(clip.frames[index][1]);
}

void BattleOverlays::stepIcon(unsigned slot,unsigned source){
    auto& icon=icons.at(slot);
    const auto clip=clips.find(source);
    if(!active||clip==clips.end()){
        icon={};
        return;
    }
    icon.step(source,clip->second);
}

unsigned BattleOverlays::iconFrame(unsigned slot,unsigned source) const{
    if(!active)return 0;
    const auto clip=clips.find(source);
    if(clip==clips.end())return 0;
    const auto& icon=icons.at(slot);
    return icon.source==source?clip->second.frames[icon.index][0]:source;
}
}
