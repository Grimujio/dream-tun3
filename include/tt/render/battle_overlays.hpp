#pragma once
#include "tt/core/content.hpp"
#include <array>
#include <deque>
#include <optional>
#include <vector>

namespace tt {
struct BattlePopup {
    unsigned kind=0;
    uint64_t amount=0;
    int xOffset=0,y=0,depth=0;
};

class BattleOverlays {
public:
    explicit BattleOverlays(const Json& presentation);
    void begin();
    void end() noexcept;
    void showPopup(unsigned slot,uint64_t amount,unsigned kind,bool waitingForImpact,
                   const std::array<int,4>& bounds,std::array<uint16_t,64>& palette);
    void showStaggeredPopup(unsigned slot,uint64_t amount,unsigned kind,unsigned delayAfterPrimary,
                            int offsetX,int offsetY,const std::array<int,4>& bounds,
                            std::array<uint16_t,64>& palette,bool nonBlocking=true);
    void stepPopup(unsigned slot,bool impactActive,const std::array<int,4>& bounds,
                   std::array<uint16_t,64>& palette);
    const BattlePopup* popup(unsigned slot) const;
    std::vector<BattlePopup> slotPopups(unsigned slot) const;
    bool hasPopup(unsigned slot) const;
    bool hasActiveTrack(unsigned slot) const;
    bool hasPopups() const;
    void stepIcon(unsigned slot,unsigned source);
    unsigned iconFrame(unsigned slot,unsigned source) const;
private:
    struct FloatingNumber {
        BattlePopup sprite;
        size_t step=0;
        unsigned hold=6;
        bool visible=false;
        unsigned delay=0;
        int staggerX=0,staggerY=0;
        bool nonBlocking=false;
        bool waitPrimaryReveal=false;
        void reveal(const std::array<int,4>& bounds);
        bool advance(const std::vector<int>& path);
    };
    struct PopupTrack {
        std::optional<FloatingNumber> current;
        std::deque<FloatingNumber> waiting;
        std::vector<FloatingNumber> concurrent;
    };
    struct IconClip {
        std::vector<std::array<unsigned,2>> frames;
        bool loop=false;
    };
    struct Icon {
        unsigned source=0,index=0;
        uint8_t ticks=0;
        bool stopped=false;
        void step(unsigned frame,const IconClip& clip);
    };
    void reveal(FloatingNumber& number,const std::array<int,4>& bounds,
                std::array<uint16_t,64>& palette) const;

    std::vector<int> path;
    std::array<uint16_t,5> colors;
    std::map<unsigned,IconClip> clips;
    std::array<PopupTrack,8> popups;
    std::array<Icon,8> icons{};
    bool active=false;
};
}
