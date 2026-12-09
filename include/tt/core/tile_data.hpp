#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt {
inline constexpr unsigned tileWidth = 8;
inline constexpr unsigned tileHeight = 8;
inline constexpr unsigned tilePixelCount = tileWidth * tileHeight;
inline constexpr unsigned interfaceTileCapacity = 2048;
inline constexpr unsigned interfaceAtlasBytes = interfaceTileCapacity * tilePixelCount;
inline constexpr uint16_t characterNameTileBase = 0x600;
inline constexpr unsigned characterNameTileStride = 8;
inline constexpr uint16_t emptyTile = 0xffff;

inline std::vector<uint8_t> decodeHexTiles(const std::string& hex, size_t minimum, const char* location) {
    if(hex.size() % 2) throw std::runtime_error(std::string("Invalid ") + location);
    std::vector<uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    for(size_t at = 0; at < hex.size(); at += 2) {
        const auto digit = [](char value) -> int {
            if(value >= '0' && value <= '9') return value - '0';
            if(value >= 'a' && value <= 'f') return value - 'a' + 10;
            if(value >= 'A' && value <= 'F') return value - 'A' + 10;
            return -1;
        };
        const int high = digit(hex[at]), low = digit(hex[at + 1]);
        if(high < 0 || low < 0) throw std::runtime_error(std::string("Invalid ") + location);
        bytes.push_back(uint8_t(high * 16 + low));
    }
    if(bytes.size() < minimum || bytes.size() % 64)
        throw std::runtime_error(std::string("Invalid ") + location);
    return bytes;
}

// One 8x8 map cell. The compiler resolves every VDP attribute bit into
// explicit fields, so runtime drawing never decodes a packed tile word.
struct TileCell {
    uint16_t tile = emptyTile;
    uint8_t paletteBank = 0;
    bool flipX = false;
    bool flipY = false;
    bool foreground = false;
    bool operator==(const TileCell& other) const {
        return tile == other.tile && paletteBank == other.paletteBank && flipX == other.flipX && flipY == other.flipY &&
               foreground == other.foreground;
    }
};

// A versioned, decoded 8x8 tile atlas. Each tile owns 64 palette indices.
struct TileAtlas {
    unsigned columns = 0;
    std::vector<uint8_t> pixels;

    unsigned tileCount() const { return unsigned(pixels.size() / tilePixelCount); }
    uint8_t pixel(unsigned tile, unsigned x, unsigned y) const {
        if(tile >= tileCount()) throw std::runtime_error("Tile atlas index outside atlas");
        return pixels[size_t(tile) * tilePixelCount + y * tileWidth + x];
    }
    static TileAtlas load(const std::vector<uint8_t>& bytes, const std::string& name) {
        const auto invalid = [&]() { return std::runtime_error("Invalid tile atlas " + name); };
        if(bytes.size() < 16 || bytes[0] != 'T' || bytes[1] != 'T' || bytes[2] != 'A' || bytes[3] != 'T')
            throw invalid();
        const auto word = [&](size_t at) { return unsigned(bytes.at(at)) | (unsigned(bytes.at(at + 1)) << 8); };
        const auto dword = [&](size_t at) {
            return uint32_t(bytes.at(at)) | (uint32_t(bytes.at(at + 1)) << 8) | (uint32_t(bytes.at(at + 2)) << 16) |
                   (uint32_t(bytes.at(at + 3)) << 24);
        };
        if(word(4) != 1 || word(6) != 16) throw invalid();
        TileAtlas atlas;
        const auto count = dword(8);
        atlas.columns = word(12);
        if(!count || count > 65536 || bytes.size() != 16 + size_t(count) * tilePixelCount) throw invalid();
        atlas.pixels.assign(bytes.begin() + 16, bytes.end());
        return atlas;
    }
};

struct Viewport {
    static constexpr int width = 320;
    static constexpr int height = 224;
    static constexpr int contentWidth = 256;
    static constexpr int contentHeight = 224;
    static constexpr int left = 32;
    static constexpr int top = 0;
};
} // namespace tt
