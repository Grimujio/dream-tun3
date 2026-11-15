#pragma once
#include "tt/core/content.hpp"
#include <stdexcept>

namespace tt {
// Preserve the sampled white frame when an event retriggers a pending flash.
class SceneFlash {
public:
    bool visible() const {return phase==Phase::Visible||phase==Phase::Retriggered;}
    void begin(){phase=visible()?Phase::Retriggered:Phase::Queued;}
    void step(){if(phase==Phase::Visible)phase=Phase::Off;else if(phase==Phase::Queued||phase==Phase::Retriggered)phase=Phase::Visible;}
    void reset(){phase=Phase::Off;}
    Json snapshot() const {
        switch(phase){case Phase::Off:return "off";case Phase::Queued:return "queued";case Phase::Visible:return "visible";case Phase::Retriggered:return "retriggered";}
        throw std::runtime_error("Unknown scene flash phase");
    }
    void restore(const Json& state){
        if(state=="off")phase=Phase::Off;
        else if(state=="queued")phase=Phase::Queued;
        else if(state=="visible")phase=Phase::Visible;
        else if(state=="retriggered")phase=Phase::Retriggered;
        else throw std::runtime_error("Unknown scene flash phase");
    }
private:
    enum class Phase {Off,Queued,Visible,Retriggered};
    Phase phase=Phase::Off;
};
}
