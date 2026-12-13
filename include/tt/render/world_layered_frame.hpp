#pragma once
#include "tt/core/palette.hpp"
#include <cstdint>
#include <functional>
#include <vector>

namespace tt {
struct LayeredSprite {
    double x = 0.0, y = 0.0;
    int width = 0, height = 0;
    bool overForeground = false;
    bool screenSpace = false;
    // ARGB8888 pixels (width * height), alpha in high byte.
    std::vector<uint32_t> pixels;
};

struct WorldLayeredFrame {
    const void* sceneKey = nullptr;
    int mapWidth = 0, mapHeight = 0;
    double cameraX = 0.0, cameraY = 0.0;
    Palette palette{};
    std::function<void(std::vector<uint32_t>&, std::vector<uint32_t>&)> renderMapLayers;
    std::vector<LayeredSprite> sprites;
};
}
