#pragma once
#include "tt/content/passage.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/palette.hpp"
#include "tt/core/tile_data.hpp"
#include <array>

namespace tt {
struct SceneBody {
    int width = 0, height = 0;
    std::vector<Passage> passage;
    std::vector<TileCell> cells;
    std::vector<uint8_t> tilePixels;
    Palette palette{};
};
struct Scene {
    // TTSC stores entry coordinates in 16-bit pixels at 32 pixels per map cell.
    static constexpr int maxSideCells = (1 << 16) / 32;
    static constexpr unsigned maxPassageCells = 16384;

    static bool validExtent(int width, int height) {
        return width > 0 && height > 0 && width <= maxSideCells && height <= maxSideCells &&
               unsigned(width * height) <= maxPassageCells;
    }

    int width = 0, height = 0, entryX = 0, entryY = 0;
    int cameraX = 0, cameraY = 0;
    uint8_t facing = 0, pose = 0;
    Scene() = default;
    explicit Scene(SceneBody body);
    const SceneBody& body() const { return *definition; }
    void load(const ResourceBundle& resources,const std::string& directory);
    // Reuses the caller's buffer; a sufficient capacity performs no heap allocation.
    void renderInto(std::vector<uint32_t>& out, int cameraX, int cameraY, int w, int h,
                    const Palette* paletteOverride = nullptr, const int16_t* rowOffsets = nullptr) const;
    // A palette override replaces the baked scene colours; row offsets shift one screen row each.
    std::vector<uint32_t> render(int cameraX, int cameraY, int w, int h, const Palette* paletteOverride = nullptr,
                                 const int16_t* rowOffsets = nullptr) const;
    // Rasterize the full scene into an opaque background buffer and an ARGB8888 foreground occlusion mask.
    void renderLayers(std::vector<uint32_t>& background, std::vector<uint32_t>& foreground,
                      const Palette* paletteOverride = nullptr) const;
    // Rasterize a sub-rectangle [regionX, regionX+regionW) x [regionY, regionY+regionH) of the scene layers.
    void renderLayerRegion(std::vector<uint32_t>& background, std::vector<uint32_t>& foreground, int regionX,
                           int regionY, int regionW, int regionH, const Palette* paletteOverride = nullptr) const;
    // Whether the map cell at a world position draws a foreground pixel over the actors.
    bool hasForegroundPixel(int worldX,int worldY) const;

private:
    std::shared_ptr<const SceneBody> definition;
};
}
