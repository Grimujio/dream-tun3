#pragma once
#include "tt/core/content.hpp"
#include <set>

namespace tt {
void applyMapProgress(const Json& rules,uint16_t mapId,const std::set<std::string>& flags,std::vector<uint8_t>& attributes);
}
