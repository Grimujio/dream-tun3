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
std::shared_ptr<const SceneBody> decodeBody(const ResourceBundle& resources, const std::string& name) {
    const auto invalid = [&](const char* message) {
        return ResourceError("Scene body " + name + " in " + resources.identity() + ": " + message);
    };
    const auto& packed = resources.bytes(name);
    if(packed.size() < 8 || packed.compare(0, 4, "TTZ1") != 0) throw invalid("Bad compressed scene body header");
    constexpr size_t maximumBodySize = 36 + 4096 * 4 + Scene::maxPassageCells * (1 + 16 * 4) + 65535 * 64;
    if(dword(reinterpret_cast<const uint8_t*>(packed.data()), 4) > maximumBodySize)
        throw invalid("Scene body exceeds maximum size");
    const auto raw = decompressResourceShared(packed);
    if(raw->size() < 36 || raw->compare(0, 4, "TTSC") != 0) throw invalid("Bad scene body header");
    if(sha256(*raw) != name.substr(std::string_view("assets/scene_bodies/").size(), 64))
        throw invalid("Scene body digest mismatch");
    const auto* bytes = reinterpret_cast<const uint8_t*>(raw->data());
    if(word(bytes, 4) != 2 || word(bytes, 6) != 36 ||
       std::any_of(bytes + 12, bytes + 22, [](uint8_t value) { return value != 0; }))
        throw invalid("Unsupported scene body version or entry metadata");
    SceneBody next;
    next.width = word(bytes, 8);
    next.height = word(bytes, 10);
    const auto tileCount = word(bytes, 22);
    const auto paletteCount = word(bytes, 24);
    const auto cellCount = dword(bytes, 28);
    const auto attributeCount = dword(bytes, 32);
    if(!Scene::validExtent(next.width, next.height) || paletteCount < Palette::standardSize ||
       paletteCount % Palette::rowSize || paletteCount / Palette::rowSize > 256 || !tileCount ||
       cellCount != size_t(next.width) * next.height * 16 || attributeCount != size_t(next.width) * next.height)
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
    return std::make_shared<const SceneBody>(std::move(next));
}
} // namespace

Scene::Scene(SceneBody body)
    : width(body.width), height(body.height), definition(std::make_shared<const SceneBody>(std::move(body))) {}

void Scene::load(const ResourceBundle& resources, const std::string& directory) {
    const auto invalid = [&](const char* message) {
        return ResourceError("Scene " + directory + " in " + resources.identity() + ": " + message);
    };
    const auto& entry = resources.bytes(directory + "/scene.ttsc");
    if(entry.size() != 82 || entry.compare(0, 4, "TTSC") != 0) throw invalid("Bad scene entry header");
    const auto* bytes = reinterpret_cast<const uint8_t*>(entry.data());
    if(word(bytes, 4) != 3 || word(bytes, 6) != entry.size()) throw invalid("Unsupported scene entry version");
    const auto digest = entry.substr(18);
    if(digest.find_first_not_of("0123456789abcdef") != std::string::npos) throw invalid("Bad scene body digest");
    Scene next;
    next.definition = resources.sceneBody("assets/scene_bodies/" + digest + ".ttsc", decodeBody);
    next.width = next.body().width;
    next.height = next.body().height;
    next.cameraX = int16_t(word(bytes, 8));
    next.cameraY = int16_t(word(bytes, 10));
    next.entryX = word(bytes, 12);
    next.entryY = word(bytes, 14);
    next.facing = bytes[16];
    next.pose = bytes[17];
    *this = std::move(next);
}
void Scene::renderInto(std::vector<uint32_t>& out, int cx, int cy, int w, int h, const Palette* paletteOverride,
                       const int16_t* rowOffsets) const {
    if(w < 1 || h < 1 || w > 4096 || h > 4096) throw std::runtime_error("Invalid render dimensions");
    const auto& source = body();
    const auto& colors = paletteOverride ? *paletteOverride : source.palette;
    if(colors.size() < source.palette.size()) throw std::invalid_argument("Scene colour override is too short");
    out.assign(size_t(w) * h, colors[0]);
    const int cellsWide = width * 4;
    const int mapWidth = width * 32, mapHeight = height * 32;
    const auto* cellsData = source.cells.data();
    const auto* tileData = source.tilePixels.data();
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
void Scene::renderLayers(std::vector<uint32_t>& background, std::vector<uint32_t>& foreground,
                         const Palette* paletteOverride) const {
    renderLayerRegion(background, foreground, 0, 0, width * 32, height * 32, paletteOverride);
}
void Scene::renderLayerRegion(std::vector<uint32_t>& background, std::vector<uint32_t>& foreground, int regionX,
                              int regionY, int regionW, int regionH, const Palette* paletteOverride) const {
    const auto& source = body();
    const auto& colors = paletteOverride ? *paletteOverride : source.palette;
    if(colors.size() < source.palette.size()) throw std::invalid_argument("Scene colour override is too short");
    const int mapWidth = width * 32, mapHeight = height * 32;
    if(regionW <= 0 || regionH <= 0 || regionX < 0 || regionY < 0 || regionX + regionW > mapWidth ||
       regionY + regionH > mapHeight)
        throw std::invalid_argument("Invalid scene layer region");
    const size_t total = size_t(regionW) * size_t(regionH);
    background.assign(total, 0xff000000u | (colors[0] & 0xffffffu));
    foreground.assign(total, 0u);
    const int cellsWide = width * 4;
    const int txBegin = regionX / 8, txEnd = (regionX + regionW + 7) / 8;
    const int tyBegin = regionY / 8, tyEnd = (regionY + regionH + 7) / 8;
    const auto* cellsData = source.cells.data();
    const auto* tileData = source.tilePixels.data();
    for(int ty = tyBegin; ty < tyEnd; ++ty) {
        const int pyBegin = std::max(0, regionY - ty * 8);
        const int pyEnd = std::min(8, regionY + regionH - ty * 8);
        for(int tx = txBegin; tx < txEnd; ++tx) {
            const auto& cell = cellsData[size_t(ty) * cellsWide + size_t(tx)];
            if(cell.tile == emptyTile) continue;
            const uint8_t* tile = tileData + size_t(cell.tile) * 64;
            const unsigned bankOffset = unsigned(cell.paletteBank) * 16;
            const bool fg = cell.foreground;
            const int pxBegin = std::max(0, regionX - tx * 8);
            const int pxEnd = std::min(8, regionX + regionW - tx * 8);
            for(int py = pyBegin; py < pyEnd; ++py) {
                const unsigned sy = cell.flipY ? 7u - unsigned(py) : unsigned(py);
                const size_t rowOffset = size_t(ty * 8 + py - regionY) * size_t(regionW) + size_t(tx * 8 - regionX);
                for(int px = pxBegin; px < pxEnd; ++px) {
                    const unsigned sx = cell.flipX ? 7u - unsigned(px) : unsigned(px);
                    const uint8_t value = tile[sy * 8 + sx];
                    const uint32_t rgb = colors[value ? bankOffset + value : 0] & 0xffffffu;
                    const size_t idx = rowOffset + size_t(px);
                    background[idx] = 0xff000000u | rgb;
                    if(fg && value) foreground[idx] = 0xff000000u | rgb;
                }
            }
        }
    }
}
bool Scene::hasForegroundPixel(int worldX, int worldY) const {
    if(worldX < 0 || worldY < 0 || worldX >= width * 32 || worldY >= height * 32) return false;
    const auto& source = body();
    const auto& cell = source.cells.at(size_t(worldY / 8) * width * 4 + size_t(worldX / 8));
    if(!cell.foreground || cell.tile == emptyTile) return false;
    const unsigned px = cell.flipX ? 7 - unsigned(worldX & 7) : unsigned(worldX & 7);
    const unsigned py = cell.flipY ? 7 - unsigned(worldY & 7) : unsigned(worldY & 7);
    return source.tilePixels.at(size_t(cell.tile) * 64 + py * 8 + px) != 0;
}
} // namespace tt
