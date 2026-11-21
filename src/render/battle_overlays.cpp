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
    }
}

void BattleOverlays::FloatingNumber::reveal(const std::array<int,4>& bounds){
    const int offset=sprite.kind==5?20:int(std::to_string(sprite.amount).size()*4);
    sprite.xOffset=int(int8_t(uint8_t(bounds[2]/2-offset)));
    sprite.depth=bounds[1]+((bounds[3]+1)&255);
    sprite.y=sprite.depth-9;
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

void BattleOverlays::showPopup(unsigned slot,unsigned amount,unsigned kind,bool waitingForImpact,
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

void BattleOverlays::stepPopup(unsigned slot,bool impactActive,const std::array<int,4>& bounds,
                               std::array<uint16_t,64>& palette){
    auto& track=popups.at(slot);
    if(!track.current){
        if(track.waiting.empty())return;
        track.current=track.waiting.front();
        track.waiting.pop_front();
        reveal(*track.current,bounds,palette);
        return;
    }
    if(!track.current->visible){
        if(!impactActive)reveal(*track.current,bounds,palette);
        return;
    }
    if(!track.current->advance(path))track.current.reset();
}

const BattlePopup* BattleOverlays::popup(unsigned slot) const{
    const auto& current=popups.at(slot).current;
    return current&&current->visible?&current->sprite:nullptr;
}

bool BattleOverlays::hasPopup(unsigned slot) const{
    const auto& track=popups.at(slot);
    return track.current||!track.waiting.empty();
}

bool BattleOverlays::hasPopups() const{
    return std::any_of(popups.begin(),popups.end(),[](const PopupTrack& track){
        return track.current||!track.waiting.empty();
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
