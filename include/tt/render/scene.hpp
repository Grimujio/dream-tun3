#pragma once
#include "tt/content/passage.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/palette.hpp"
#include "tt/core/tile_data.hpp"
#include <array>

namespace tt {
struct Scene {
    int width=0,height=0,entryX=0,entryY=0;
    int cameraX = 0, cameraY = 0;
    uint8_t facing = 0, pose = 0;
    std::vector<Passage> passage;
    std::vector<TileCell> cells;
    std::vector<uint8_t> tilePixels;
    Palette palette{};
    void load(const ResourceBundle& resources,const std::string& directory);
    // Reuses the caller's buffer; a sufficient capacity performs no heap allocation.
    void renderInto(std::vector<uint32_t>& out, int cameraX, int cameraY, int w, int h,
                    const Palette* paletteOverride = nullptr, const std::vector<int>* rowOffsets = nullptr) const;
    // A palette override replaces the baked scene colours; row offsets shift one screen row each.
    std::vector<uint32_t> render(int cameraX, int cameraY, int w, int h, const Palette* paletteOverride = nullptr,
                                 const std::vector<int>* rowOffsets = nullptr) const;
    // Whether the map cell at a world position draws a foreground pixel over the actors.
    bool hasForegroundPixel(int worldX,int worldY) const;
};
}
