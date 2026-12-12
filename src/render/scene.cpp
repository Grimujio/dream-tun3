#include "tt/render/scene.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/render/pixel_ops.hpp"
#include <stdexcept>
namespace tt {
namespace {
uint16_t word(const uint8_t* bytes, size_t at) {
    return uint16_t(unsigned(bytes[at]) | (unsigned(bytes[at + 1]) << 8));
}
uint32_t dword(const uint8_t* bytes, size_t at) {
    return uint32_t(bytes[at]) | (uint32_t(bytes[at + 1]) << 8) | (uint32_t(bytes[at + 2]) << 16) |
           (uint32_t(bytes[at + 3]) << 24);
}
} // namespace
void Scene::load(const ResourceBundle& resources, const std::string& directory) {
    const auto invalid = [&](const char* message) {
        return ResourceError("Scene " + directory + " in " + resources.identity() + ": " + message);
    };
    const auto raw = decompressResourceShared(resources.bytes(directory + "/scene.ttsc"));
    if(raw->size() < 36 || (*raw)[0] != 'T' || (*raw)[1] != 'T' || (*raw)[2] != 'S' || (*raw)[3] != 'C')
        throw invalid("Bad scene header");
    const auto* bytes = reinterpret_cast<const uint8_t*>(raw->data());
    if(word(bytes, 4) != 2 || word(bytes, 6) != 36) throw invalid("Unsupported scene version");
    Scene next;
    next.width = word(bytes, 8);
    next.height = word(bytes, 10);
    next.cameraX = int16_t(word(bytes, 12));
    next.cameraY = int16_t(word(bytes, 14));
    next.entryX = word(bytes, 16);
    next.entryY = word(bytes, 18);
    next.facing = bytes[20];
    next.pose = bytes[21];
    const auto tileCount = word(bytes, 22);
    const auto paletteCount = word(bytes, 24);
    const auto cellCount = dword(bytes, 28);
    const auto attributeCount = dword(bytes, 32);
    if(next.width < 1 || next.height < 1 || size_t(next.width) * next.height > 16384 ||
       paletteCount < Palette::standardSize || paletteCount % Palette::rowSize ||
       paletteCount / Palette::rowSize > 256 || !tileCount || cellCount != size_t(next.width) * next.height * 16 ||
       attributeCount != size_t(next.width) * next.height)
        throw invalid("Invalid scene dimensions");
    const size_t expected = 36 + size_t(paletteCount) * 4 + attributeCount + cellCount * 4 + size_t(tileCount) * 64;
    if(raw->size() != expected) throw invalid("Invalid scene lengths");
    size_t at = 36;
    next.palette = Palette(paletteCount);
    for(unsigned i = 0; i < paletteCount; ++i, at += 4) next.palette[i] = dword(bytes, at) & 0xffffff;
    next.passage.reserve(attributeCount);
    for(size_t index = 0; index < attributeCount; ++index) {
        if(bytes[at + index] > 2) throw invalid("Invalid semantic passage");
        next.passage.push_back(Passage(bytes[at + index]));
    }
    at += attributeCount;
    next.cells.reserve(cellCount);
    for(size_t i = 0; i < cellCount; ++i, at += 4) {
        TileCell cell;
        cell.tile = word(bytes, at);
        cell.paletteBank = bytes[at + 2];
        const auto flags = bytes[at + 3];
        cell.flipX = (flags & 1) != 0;
        cell.flipY = (flags & 2) != 0;
        cell.foreground = (flags & 4) != 0;
        if(cell.paletteBank >= paletteCount / Palette::rowSize) throw invalid("Invalid scene palette bank");
        if(cell.tile != emptyTile && cell.tile >= tileCount) throw invalid("Tile reference out of bounds");
        next.cells.push_back(cell);
    }
    next.tilePixels.assign(bytes + at, bytes + raw->size());
    if(std::any_of(next.tilePixels.begin(), next.tilePixels.end(),
                   [](auto color) { return color >= Palette::rowSize; }))
        throw invalid("Invalid scene colour index");
    *this = std::move(next);
}
void Scene::renderInto(std::vector<uint32_t>& out, int cx, int cy, int w, int h, const Palette* paletteOverride,
                       const int16_t* rowOffsets) const {
    if(w < 1 || h < 1 || w > 4096 || h > 4096) throw std::runtime_error("Invalid render dimensions");
    const auto& colors = paletteOverride ? *paletteOverride : palette;
    if(colors.size() < palette.size()) throw std::invalid_argument("Scene colour override is too short");
    out.assign(size_t(w) * h, colors[0]);
    const int cellsWide = width * 4;
    const int mapWidth = width * 32, mapHeight = height * 32;
    const auto* cellsData = cells.data();
    const auto* tileData = tilePixels.data();
    for(int y = 0; y < h; ++y)
        for(int x = 0; x < w; ++x) {
            int wx = cx + x, wy = cy + y;
            if(rowOffsets) wx -= rowOffsets[y];
            if(wx < 0 || wy < 0 || wx >= mapWidth || wy >= mapHeight) continue;
            const auto& cell = cellsData[size_t(wy / 8) * cellsWide + size_t(wx / 8)];
            if(cell.tile == emptyTile) continue;
            const unsigned px = cell.flipX ? 7 - unsigned(wx & 7) : unsigned(wx & 7);
            const unsigned py = cell.flipY ? 7 - unsigned(wy & 7) : unsigned(wy & 7);
            const auto value = tileData[size_t(cell.tile) * 64 + py * 8 + px];
            out[size_t(y) * w + x] = colors[value ? cell.paletteBank * 16 + value : 0];
        }
}
std::vector<uint32_t> Scene::render(int cx, int cy, int w, int h, const Palette* paletteOverride,
                                    const int16_t* rowOffsets) const {
    std::vector<uint32_t> out;
    renderInto(out, cx, cy, w, h, paletteOverride, rowOffsets);
    return out;
}
bool Scene::hasForegroundPixel(int worldX, int worldY) const {
    if(worldX < 0 || worldY < 0 || worldX >= width * 32 || worldY >= height * 32) return false;
    const auto& cell = cells.at(size_t(worldY / 8) * width * 4 + size_t(worldX / 8));
    if(!cell.foreground || cell.tile == emptyTile) return false;
    const unsigned px = cell.flipX ? 7 - unsigned(worldX & 7) : unsigned(worldX & 7);
    const unsigned py = cell.flipY ? 7 - unsigned(worldY & 7) : unsigned(worldY & 7);
    return tilePixels.at(size_t(cell.tile) * 64 + py * 8 + px) != 0;
}
} // namespace tt
