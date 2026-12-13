#pragma once
#include <algorithm>
#include <cstdint>

namespace tt {
// Convert wall time to 60 Hz simulation ticks without rounding each interval.
// Focus pauses discard elapsed time; a long stall catches up at most 250 ms.
class FramePacer {
    uint64_t last=0,remainder=0;
    bool initialized=false,active=false;
public:
    void reset(){initialized=active=false;remainder=0;}
    unsigned due(uint64_t nanoseconds,bool running){
        if(!initialized||!running||!active||nanoseconds<last){last=nanoseconds;remainder=0;initialized=true;active=running;return 0;}
        const uint64_t elapsed=std::min<uint64_t>(nanoseconds-last,250000000);last=nanoseconds;
        remainder+=elapsed*60;unsigned ticks=unsigned(remainder/1000000000);remainder%=1000000000;return ticks;
    }
    double alpha() const { return double(remainder) / 1000000000.0; }
};
}
