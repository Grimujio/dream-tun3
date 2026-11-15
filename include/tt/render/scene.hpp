#pragma once
#include "tt/core/resource_bundle.hpp"

namespace tt {
struct Scene {
    int width=0,height=0,entryX=0,entryY=0;
    std::vector<uint8_t> layout,attributes,tiles,blocks,palette,metadata;
    void load(const ResourceBundle& resources,const std::string& directory);
    std::vector<uint32_t> render(int cameraX,int cameraY,int w,int h) const;
};
}
