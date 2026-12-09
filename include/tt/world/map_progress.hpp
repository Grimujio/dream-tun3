#pragma once
#include "tt/content/world_map_catalog.hpp"
#include "tt/world/terrain.hpp"

namespace tt {
class Campaign;
MapTriggers sceneTriggers(const WorldMapCatalog& catalog, unsigned map, unsigned visual, size_t cells);
void applyMapProgress(const WorldMapCatalog& catalog, uint16_t mapId, const Campaign& progress,
                      std::vector<uint8_t>& attributes, MapTriggers& triggers);
}
