#pragma once
#include "tt/core/content.hpp"


namespace tt {
class Campaign;
void applyMapProgress(const Json& rules,uint16_t mapId,const Campaign& progress,std::vector<uint8_t>& attributes);
}
