#pragma once
#include "tt/core/content.hpp"
namespace tt {
int referenceAtbPeriod(const Json& tables,unsigned speed);
struct ReferenceRandom {
    uint8_t frame=0,accumulator=0;
    void clockStep();
    unsigned sample20(uint8_t raster);
    bool probability(const Json& tables,unsigned group,bool critical,uint8_t raster);
};
}
