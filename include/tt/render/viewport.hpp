#pragma once
#include <cstddef>
#include <stdexcept>

namespace tt {
struct FrameSize {
    int width, height;
    constexpr bool contains(int x, int y) const {
        return x >= 0 && y >= 0 && x < width && y < height;
    }
    constexpr std::size_t pixels() const {
        if(width <= 0 || height <= 0) throw std::invalid_argument("Invalid frame dimensions");
        return std::size_t(width) * height;
    }
    constexpr std::size_t offset(int x, int y) const { return std::size_t(y) * width + x; }
};

// Original content coordinates, independent of the window and presentation backend.
inline constexpr FrameSize gameFrame{ 320, 224 };
inline constexpr unsigned battleDetailScale = 4;
inline constexpr int menuPlaneWidth = 256;
}
