#pragma once
#include "tt/core/content.hpp"
#include "tt/world/terrain.hpp"


namespace tt {
class Campaign;
MapTriggers sceneTriggers(const Json& catalog,unsigned map,unsigned visual,size_t cells);
void applyMapProgress(const Json& rules,const Json& triggerChanges,uint16_t mapId,const Campaign& progress,
                      std::vector<uint8_t>& attributes,MapTriggers& triggers);
}
