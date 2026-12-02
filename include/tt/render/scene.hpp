#pragma once
#include "tt/core/resource_bundle.hpp"
#include <array>

namespace tt {
struct Scene {
    int width=0,height=0,entryX=0,entryY=0;
    std::vector<uint8_t> layout,attributes,tiles,blocks,palette,metadata;
    void load(const ResourceBundle& resources,const std::string& directory);
    // A palette override replaces the baked scene colours; row offsets shift one screen row each.
    std::vector<uint32_t> render(int cameraX,int cameraY,int w,int h,
                                 const std::array<uint16_t,64>* paletteOverride=nullptr,
                                 const std::vector<int>* rowOffsets=nullptr) const;
    // Whether the map cell at a world position draws a foreground pixel over the actors.
    bool hasForegroundPixel(int worldX,int worldY) const;
};
}
