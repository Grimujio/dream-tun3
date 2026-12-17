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
    bool flash = false;
    Palette palette{};
    std::vector<int16_t> waveRows;
    std::function<void(std::vector<uint32_t>&, std::vector<uint32_t>&)> renderMapLayers;
    std::function<void(std::vector<uint32_t>&, std::vector<uint32_t>&, int, int, int, int)> renderMapRegion;
    std::vector<LayeredSprite> sprites;
    // Optional 320x224 ARGB8888 screen-space overlay (dialogue box, treasure/tactic popup).
    std::vector<uint32_t> uiOverlay;
};
}
