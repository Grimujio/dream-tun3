#include "tt/rules/random.hpp"
#include <stdexcept>

namespace tt {
int referenceAtbPeriod(const Json& tables,unsigned speed) {
    const auto& limits=tables.at("atb_speed_thresholds");const auto& periods=tables.at("atb_periods");
    for(size_t i=0;i<limits.size();++i)if(speed<=limits[i].get<unsigned>())return periods.at(i);
    throw std::runtime_error("Speed outside verified ATB table");
}
static unsigned draw(uint8_t input,uint8_t raster,unsigned low,unsigned bound,unsigned stride) {
    unsigned value=input;
    for(unsigned i=0;i<512;++i){value=(value+raster+i*stride)&255;if(value>=low&&value<bound)return value;}
    throw std::runtime_error("Random sampler did not converge");
}
void ReferenceRandom::clockStep(){++frame;accumulator=uint8_t(accumulator+3);}
unsigned ReferenceRandom::sample20(uint8_t raster){unsigned value=draw(accumulator,raster,0,20,3);accumulator=uint8_t(accumulator+value);return value;}
bool ReferenceRandom::probability(const Json& tables,unsigned group,bool critical,uint8_t raster) {
    group&=255;if(!group)return false;if(group>20)throw std::runtime_error("Probability group out of range");
    unsigned sample=sample20(raster);return tables.at(critical?"critical_rows_20x20":"hit_rows_20x20").at(group-1).at(sample).get<int>()!=0;
}
}
