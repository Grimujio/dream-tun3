#pragma once
// The shared plane of the interface panels: the glyph helpers and the tile
// canvas that the menu, shop and battle views draw with.
#include "tt/core/content.hpp"
#include "tt/core/tile_data.hpp"
#include "tt/content/interface_assets.hpp"
#include "tt/inventory/equipment_upgrade.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/render/sprite_bank.hpp"
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>

namespace tt {
// A glyph occupies four 8x8 tiles in the decoded tile atlas.
inline void rasterGlyph(std::vector<uint8_t>& tiles, const Content& content, unsigned id, unsigned tile,
                        unsigned ink = 2, unsigned background = 0) {
    if(!id) return;
    if(size_t(tile) + 4 > tiles.size() / tilePixelCount) throw std::out_of_range("Interface glyph outside atlas");
    const auto& rows = content.dialogueGlyph(id);
    for(unsigned t = 0; t < 4; ++t)
        for(unsigned y = 0; y < 8; ++y) {
            const unsigned bits = rows[(t / 2) * 8 + y];
            for(unsigned x = 0; x < 8; ++x) {
                const unsigned shift = 15 - ((t % 2) * 8 + x);
                tiles[(tile + t) * tilePixelCount + y * 8 + x] = uint8_t((bits & (1u << shift)) ? ink : background);
            }
        }
}
struct TextPage {
    size_t first = 0, end = 0;
    bool multiple = false;
};
inline int glyphWidth(uint32_t id, bool compactAscii) { return compactAscii && id < 0x80 ? 8 : 16; }
inline TextPage textPage(GlyphListView glyphs, int availableWidth, unsigned frame, bool compactAscii) {
    if(availableWidth < 16 || !glyphs.size) return {};
    int width = 0;
    size_t fit = 0;
    for(; fit < glyphs.size; ++fit) {
        const auto id = glyphs[fit];
        width += glyphWidth(id, compactAscii);
        if(id == '\n' || width > availableWidth) break;
    }
    if(fit == glyphs.size) return { 0, glyphs.size };

    std::vector<TextPage> pages;
    size_t first = 0;
    width = 0;
    for(size_t i = 0; i < glyphs.size; ++i) {
        const auto id = glyphs[i];
        if(id == '\n') {
            pages.push_back({ first, i });
            first = i + 1;
            width = 0;
            continue;
        }
        const int advance = glyphWidth(id, compactAscii);
        if(width + advance > availableWidth) {
            pages.push_back({ first, i });
            first = i;
            width = 0;
        }
        width += advance;
    }
    pages.push_back({ first, glyphs.size });
    // Give each page time to be read, including the last partial page.
    constexpr unsigned pageFrames = 120;
    auto page = pages[frame / pageFrames % pages.size()];
    page.multiple = true;
    return page;
}
inline void panelText(const Content& content, std::vector<uint32_t>& pixels, GlyphListView glyphs, int x, int y,
                      uint32_t ink, int right = 280, unsigned frame = 0) {
    const auto page = textPage(glyphs, right - x, frame, true);
    for(size_t i = page.first; i < page.end; ++i) {
        const auto id = glyphs[i];
        const bool ascii = id < 0x80;
        const int width = ascii ? 8 : 16;
        const auto& rows = content.dialogueGlyph(id);
        for(int row = 0; row < 16; ++row) {
            const auto bits = rows[size_t(row)];
            for(int col = 0; col < width; ++col)
                if((bits & (1u << (15 - col - (ascii ? 4 : 0)))) && x + col >= 0 && y + row >= 0 && y + row < 224)
                    pixels[(y + row) * 320 + x + col] = ink;
        }
        x += width;
    }
}
inline std::vector<unsigned> utf8Glyphs(const std::string& text) {
    std::vector<unsigned> result;
    for(size_t i = 0; i < text.size();) {
        const uint8_t b0 = uint8_t(text[i]);
        uint32_t cp = 0;
        if((b0 & 0x80u) == 0) {
            cp = b0;
            i += 1;
        } else if((b0 & 0xe0u) == 0xc0u && i + 1 < text.size()) {
            cp = ((b0 & 0x1fu) << 6) | (uint8_t(text[i + 1]) & 0x3fu);
            i += 2;
        } else if((b0 & 0xf0u) == 0xe0u && i + 2 < text.size()) {
            cp = ((b0 & 0x0fu) << 12) | ((uint8_t(text[i + 1]) & 0x3fu) << 6) | (uint8_t(text[i + 2]) & 0x3fu);
            i += 3;
        } else if((b0 & 0xf8u) == 0xf0u && i + 3 < text.size()) {
            cp = ((b0 & 0x07u) << 18) | ((uint8_t(text[i + 1]) & 0x3fu) << 12) | ((uint8_t(text[i + 2]) & 0x3fu) << 6) |
                 (uint8_t(text[i + 3]) & 0x3fu);
            i += 4;
        } else {
            ++i;
            continue;
        }
        result.push_back(cp);
    }
    return result;
}
inline void panelUtf8Line(const Content& content, std::vector<uint32_t>& pixels, const std::string& text, int x, int y,
                          int maxX, uint32_t ink) {
    for(const unsigned id : utf8Glyphs(text)) {
        const bool ascii = id < 0x80;
        const int width = ascii ? 8 : 16;
        if(x + width > maxX) break;
        const auto& rows = content.dialogueGlyph(id);
        for(int row = 0; row < 16; ++row) {
            const auto bits = rows[size_t(row)];
            for(int col = 0; col < width; ++col)
                if((bits & (1u << (15 - col - (ascii ? 4 : 0)))) && x + col >= 0 && y + row >= 0 && y + row < 224)
                    pixels[(y + row) * 320 + x + col] = ink;
        }
        x += width;
    }
}
inline void panelUtf8Wrapped(const Content& content, std::vector<uint32_t>& pixels, const std::string& text, int leftX,
                             int topY, int maxWidth, int maxLines, uint32_t ink) {
    int x = leftX, y = topY, line = 0;
    for(const unsigned id : utf8Glyphs(text)) {
        const bool ascii = id < 0x80;
        const int width = ascii ? 8 : 16;
        if(x + width > leftX + maxWidth) {
            if(++line >= maxLines) break;
            x = leftX;
            y += 16;
        }
        const auto& rows = content.dialogueGlyph(id);
        for(int row = 0; row < 16; ++row) {
            const auto bits = rows[size_t(row)];
            for(int col = 0; col < width; ++col)
                if((bits & (1u << (15 - col - (ascii ? 4 : 0)))) && x + col >= 0 && y + row >= 0 && y + row < 224)
                    pixels[(y + row) * 320 + x + col] = ink;
        }
        x += width;
    }
}
inline void characterSprite(std::vector<uint32_t>& out, const SpriteBank& images, const std::string& frame, int left,
                            int top, const std::vector<bool>* foreground = nullptr) {
    for(const auto& part : images.frame(frame).parts)
        for(unsigned y = 0; y < part.height; ++y)
            for(unsigned x = 0; x < part.width; ++x) {
                const int dx = left + part.x + int(x), dy = top + part.y + int(y);
                if(dx < 0 || dx >= 256 || dy < 0 || dy >= 224) continue;
                if(foreground && foreground->at(dy * 256 + dx) && !part.priority) continue;
                const auto pixel = images.rgba(part, x, y);
                if(pixel >> 24) {
                    auto& target = out[dy * 320 + dx + 32];
                    target = blendRgb(target, pixel, pixel >> 24);
                }
            }
}

struct Plane {
    const Content& content;
    unsigned textFrame = 0;
    const InterfaceAssets& assets;
    const MenuInterfaceLayout& menu;
    const ShopInterfaceLayout& shop;
    const std::map<std::string, std::vector<uint8_t>>& banks;
    std::vector<uint8_t> tiles;
    std::array<TileCell, 1024> front{};
    std::array<uint32_t, 64> palette{};
    Plane(const Content& c, const InterfaceAssets& a, bool shopMode, const std::vector<uint8_t>& base)
        : content(c), assets(a), menu(a.menu), shop(a.shop), banks(a.banks), tiles(base) {
        if(tiles.size() % tilePixelCount) throw std::invalid_argument("Incomplete interface tile");
        palette = shopMode ? shop.palette : menu.palette;
    }
    unsigned allocateTiles(unsigned count) {
        const auto first = tiles.size() / tilePixelCount;
        if(first >= emptyTile || count > emptyTile - first)
            throw std::length_error("Interface tile reference overflow");
        tiles.resize((first + count) * tilePixelCount);
        return unsigned(first);
    }
    void characterName(const CharacterInterface& character, int x, int y) {
        const auto start = allocateTiles(unsigned(character.nameGlyphs.size()) * 4);
        TileCells<8> cells{};
        for(unsigned i = 0; i < character.nameGlyphs.size(); ++i) {
            const auto tile = start + i * 4;
            glyph(character.nameGlyphs[i], tile);
            for(unsigned part = 0; part < 4; ++part)
                cells[(part / 2) * 4 + i * 2 + part % 2] = TileCell{ uint16_t(tile + part) };
        }
        map(cells, 4, 2, x, y);
    }
    void glyph(unsigned id, unsigned tile, unsigned ink = 2, unsigned background = 0) {
        rasterGlyph(tiles, content, id, tile, ink, background);
    }
    void text(GlyphListView glyphs, unsigned tile, unsigned cells = 4, unsigned ink = 2, unsigned background = 0) {
        const auto page = textPage(glyphs, int(cells * 16), textFrame, false);
        if(page.multiple) {
            const size_t start = size_t(tile) * tilePixelCount;
            const size_t count = size_t(cells) * 4 * tilePixelCount;
            if(start > tiles.size() || count > tiles.size() - start)
                throw std::out_of_range("Interface text page outside atlas");
            std::fill_n(tiles.begin() + start, count, uint8_t(background));
        }
        for(size_t i = page.first; i < page.end; ++i)
            glyph(glyphs[i], tile + unsigned(i - page.first) * 4, ink, background);
    }
    void map(TileMapView cells, unsigned width, unsigned height, int x, int y, unsigned offset = 0,
             int paletteBank = -1, bool foreground = false) {
        if(offset + width * height > cells.size) throw std::runtime_error("Interface tile map outside resource");
        for(unsigned row = 0; row < height; ++row)
            for(unsigned col = 0; col < width; ++col)
                if(x + int(col) >= 0 && x + int(col) < 32 && y + int(row) >= 0 && y + int(row) < 32) {
                    TileCell cell = cells[offset + row * width + col];
                    if(paletteBank >= 0) cell.paletteBank = uint8_t(paletteBank);
                    cell.foreground = cell.foreground || foreground;
                    front[(y + row) * 32 + x + col] = cell;
                }
    }
    void frame(int x, int y, unsigned w, unsigned h) {
        constexpr uint16_t corner = 0x144, horizontal = 0x145, vertical = 0x146;
        const auto set = [&](int col, int row, uint16_t tile, bool flipX, bool flipY) {
            if(x + col >= 0 && x + col < 32 && y + row >= 0 && y + row < 32)
                front[(y + row) * 32 + x + col] = TileCell{ tile, 0, flipX, flipY, true };
        };
        for(unsigned col = 0; col <= w; ++col) {
            const bool right = col == w;
            set(int(col), 0, col == 0 || right ? corner : horizontal, right, false);
            set(int(col), int(h), col == 0 || right ? corner : horizontal, right, true);
        }
        for(unsigned row = 1; row < h; ++row) {
            set(0, int(row), vertical, false, false);
            set(int(w), int(row), vertical, true, false);
        }
    }
    void clear(int x, int y, unsigned w, unsigned h) {
        for(unsigned row = 0; row < h; ++row)
            for(unsigned col = 0; col < w; ++col) front[(y + row) * 32 + x + col] = TileCell{};
    }
    void abbreviateNumber(std::string& decimal, unsigned capacity) const {
        if(decimal.size() <= capacity) return;
        constexpr char units[] = " KMBTPE";
        // Pick the smallest unit that fits the slot so the value keeps as many
        // significant digits as possible (1234K instead of 1M).
        const auto maxGroup = (decimal.size() - 1) / 3;
        unsigned group = 1;
        while(group < maxGroup && decimal.size() - group * 3 + 1 > capacity) ++group;
        decimal.resize(decimal.size() - group * 3);
        decimal += units[group];
    }
    template <class Glyph> unsigned packedNumber(std::string decimal, unsigned width, unsigned rows, Glyph glyph) {
        const auto pixels = width * 8;
        abbreviateNumber(decimal, pixels / 3);
        const auto start = allocateTiles(width * rows);
        const auto advance = std::min<unsigned>(8, pixels / unsigned(decimal.size()));
        const auto left = pixels - advance * unsigned(decimal.size());
        for(unsigned row = 0; row < rows; ++row) {
            // The packed area is transparent: digit tiles use 0 as their
            // background and any other value is glyph ink. Sampling a corner
            // pixel would pick up the digit outline instead of the background.
            constexpr unsigned background = 0;
            unsigned ink = 0;
            for(unsigned y = 0; y < 8 && !ink; ++y)
                for(unsigned x = 0; x < 8 && !ink; ++x) ink = rawPixel(glyph(8, row), x, y);
            for(unsigned y = 0; y < 8; ++y)
                for(unsigned x = 0; x < pixels; ++x) {
                    unsigned color = background;
                    if(x >= left) {
                        const auto letter = decimal[(x - left) / advance];
                        const auto first = (x - left) % advance * 8 / advance;
                        const auto last = ((x - left) % advance + 1) * 8 / advance;
                        if(letter >= '0' && letter <= '9') {
                            for(unsigned src = first; src < last; ++src) {
                                const auto sample = rawPixel(glyph(unsigned(letter - '0'), row), src, y);
                                if(sample != background) {
                                    color = sample;
                                    break;
                                }
                            }
                        } else {
                            const auto& glyphRows = content.dialogueGlyph(unsigned(letter));
                            const auto bits = glyphRows[rows == 1 ? 2 * y : 8 * row + y];
                            for(unsigned src = first; src < last; ++src)
                                if(bits & (1u << (11 - src))) {
                                    color = ink;
                                    break;
                                }
                        }
                    }
                    tiles[size_t(start + row * width + x / 8) * tilePixelCount + y * 8 + x % 8] = uint8_t(color);
                }
        }
        return start;
    }
    void packedSmall(std::string decimal, unsigned width, int left, int y, unsigned bank, bool leftAlign) {
        constexpr std::array<unsigned, 4> columns{ 1, 3, 4, 6 };
        constexpr std::array<unsigned, 4> oneColumns{ 2, 3, 4, 6 };
        constexpr unsigned advance = 5;
        abbreviateNumber(decimal, (8 * width + 1) / advance);
        const auto start = allocateTiles(width);
        std::fill_n(tiles.begin() + start * tilePixelCount, width * tilePixelCount, 0);
        auto x = leftAlign ? 0 : int(8 * width + 1) - int(advance * decimal.size());
        for(char character : decimal) {
            const bool digit = character >= '0' && character <= '9';
            const auto tile = digit ? unsigned(menu.smallDigits[unsigned(character - '0')]) : 0;
            const auto& sourceColumns = character == '1' ? oneColumns : columns;
            for(unsigned row = 0; row < 8; ++row) {
                const auto bits = digit ? 0 : content.dialogueGlyph(unsigned(character))[2 * row];
                for(size_t column = 0; column < columns.size(); ++column) {
                    const auto pixelX = x + int(column);
                    const auto color = digit ? rawPixel(tile, sourceColumns[column], row)
                                             : ((bits & (1u << (10 - 2 * column))) ? 13u : 0u);
                    tiles[size_t(start + unsigned(pixelX) / 8) * tilePixelCount + row * 8 + unsigned(pixelX) % 8] =
                        uint8_t(color);
                }
            }
            x += int(advance);
        }
        for(unsigned i = 0; i < width; ++i) front[y * 32 + left + i] = TileCell{ uint16_t(start + i), uint8_t(bank) };
    }
    void number(uint64_t value, unsigned width, int right, int y, unsigned bank = 0, bool zeroes = false) {
        const auto& digits = shop.digitMap;
        const auto decimal = std::to_string(value);
        if(decimal.size() > width) {
            const auto start = packedNumber(decimal, width, 2, [&](unsigned digit, unsigned row) {
                return unsigned(digits[digit * 2 + row].tile);
            });
            for(unsigned row = 0; row < 2; ++row)
                for(unsigned i = 0; i < width; ++i)
                    front[(y + row) * 32 + right - int(width) + 1 + i] =
                        TileCell{ uint16_t(start + row * width + i), uint8_t(bank) };
            return;
        }
        for(unsigned i = 0; i < width; ++i) {
            const unsigned digit = value % 10;
            front[y * 32 + right - i] =
                (value || !i || zeroes) ? TileCell{ digits[digit * 2].tile, uint8_t(bank) } : TileCell{};
            front[(y + 1) * 32 + right - i] =
                (value || !i || zeroes) ? TileCell{ digits[digit * 2 + 1].tile, uint8_t(bank) } : TileCell{};
            value /= 10;
        }
    }
    void small(uint64_t value, unsigned width, int right, int y, unsigned bank = 0) {
        const auto& digits = menu.smallDigits;
        auto decimal = std::to_string(value);
        if(decimal.size() > width) {
            packedSmall(std::move(decimal), width, right - int(width) + 1, y, bank, false);
            return;
        }
        for(unsigned i = 0; i < width; ++i) {
            front[y * 32 + right - i] = (value || !i) ? TileCell{ digits[value % 10], uint8_t(bank) } : TileCell{};
            value /= 10;
        }
    }
    // Left-aligned variant for slots that sit right after a label: long values
    // start at the label edge and leave the gap before the separator.
    void smallLeft(uint64_t value, unsigned width, int left, int y, unsigned bank = 0) {
        auto decimal = std::to_string(value);
        if(decimal.size() > width) {
            packedSmall(std::move(decimal), width, left, y, bank, true);
            return;
        }
        for(unsigned i = 0; i < width; ++i) {
            const bool used = i < decimal.size();
            front[y * 32 + left + i] =
                used ? TileCell{ menu.smallDigits[unsigned(decimal[i] - '0')], uint8_t(bank) } : TileCell{};
        }
    }
    unsigned rawPixel(unsigned tile, unsigned x, unsigned y) const {
        return tiles.at(size_t(tile) * tilePixelCount + y * 8 + x);
    }
    unsigned pixel(const TileCell& cell, unsigned x, unsigned y) const {
        if(cell.tile == emptyTile) return 0;
        if(cell.flipX) x = 7 - x;
        if(cell.flipY) y = 7 - y;
        const auto value = rawPixel(cell.tile, x, y);
        return value ? cell.paletteBank * 16 + value : 0;
    }
    std::vector<uint32_t> render() const {
        std::vector<uint32_t> out(size_t(Viewport::width) * Viewport::height, 0);
        const auto& back = shop.backMap;
        for(unsigned y = 0; y < Viewport::contentHeight; ++y)
            for(unsigned x = 0; x < Viewport::contentWidth; ++x) {
                unsigned v = pixel(front[(y / 8) * 32 + x / 8], x & 7, y & 7);
                if(!v) v = pixel(back[(y / 8) * 32 + x / 8], x & 7, y & 7);
                out[size_t(y) * Viewport::width + x + Viewport::left] = palette[v];
            }
        return out;
    }
    void sprite(std::vector<uint32_t>& out, const std::vector<uint8_t>& bytes, unsigned at, int left, int top,
                unsigned width, unsigned height, unsigned bank, bool high = false, bool flip = false,
                bool flipY = false) const {
        for(unsigned y = 0; y < height; ++y)
            for(unsigned x = 0; x < width; ++x) {
                const int dx = left + int(x), dy = top + int(y);
                if(dx < 0 || dx >= Viewport::contentWidth || dy < 0 || dy >= Viewport::contentHeight) continue;
                const unsigned sx = flip ? width - 1 - x : x, sy = flipY ? height - 1 - y : y;
                const unsigned tile = (sx / 8) * (height / 8) + sy / 8;
                const auto value = bytes.at(at + tile * tilePixelCount + (sy % 8) * 8 + sx % 8);
                if(!value) continue;
                const auto& cell = front[(dy / 8) * 32 + dx / 8];
                if(!high && cell.foreground && pixel(cell, unsigned(dx) & 7, unsigned(dy) & 7)) continue;
                out[size_t(dy) * Viewport::width + dx + Viewport::left] = palette[bank * 16 + value];
            }
    }
    void cursor(std::vector<uint32_t>& out, int x, int y, unsigned frame, bool blink = true) const {
        const auto& bytes = banks.at(shop.uiTilesFile);
        sprite(out, bytes, 0, x + (blink && (frame & 15) > 7 ? 2 : 0), y, 16, 16, 0, true);
    }
    bool isUpgradeableEquipment(unsigned id) const {
        if(!id) return false;
        const auto base = equipmentBaseId(id);
        return base && base < kEquipmentTierStride &&
               assets.itemNames.find(upgradedEquipmentId(base, 1)) != assets.itemNames.end();
    }
    void levelBadge(unsigned tier, int x, int y, unsigned bank = 0) {
        map(menu.status, 2, 1, x, y, 0, int(bank));
        smallLeft(tier, 2, x + 2, y, bank);
    }
    void miniLevelBadge(unsigned tier, int x, int y, unsigned bank = 0) {
        static constexpr uint8_t miniGlyphs[12][5] = {
            { 7, 5, 5, 5, 7 }, // 0
            { 2, 6, 2, 2, 7 }, // 1
            { 7, 1, 7, 4, 7 }, // 2
            { 7, 1, 7, 1, 7 }, // 3
            { 5, 5, 7, 1, 1 }, // 4
            { 7, 4, 7, 1, 7 }, // 5
            { 7, 4, 7, 5, 7 }, // 6
            { 7, 1, 2, 2, 2 }, // 7
            { 7, 5, 7, 5, 7 }, // 8
            { 7, 5, 7, 1, 7 }, // 9
            { 4, 4, 4, 4, 7 }, // L (10)
            { 5, 5, 5, 5, 2 }, // V (11)
        };
        const unsigned start = allocateTiles(2);
        auto plot = [&](int px, int py, uint8_t color) {
            if(px < 0 || px >= 16 || py < 0 || py >= 8) return;
            tiles[size_t(start + unsigned(px) / 8) * tilePixelCount + unsigned(py) * 8 + unsigned(px) % 8] = color;
        };
        std::vector<unsigned> seq{ 10u, 11u };
        if(tier >= 10) {
            seq.push_back((tier / 10) % 10);
            seq.push_back(tier % 10);
        } else {
            seq.push_back(tier % 10);
        }
        int cursorX = seq.size() == 3 ? 2 : 0;
        for(size_t idx = 0; idx < seq.size(); ++idx) {
            const unsigned glyph = seq[idx];
            const bool isLabel = idx < 2;
            for(int r = 0; r < 5; ++r) {
                for(int c = 0; c < 3; ++c) {
                    if(!(miniGlyphs[glyph][r] & (4u >> c))) continue;
                    plot(cursorX + c + 1, 2 + r + 1, 1);
                }
            }
            for(int r = 0; r < 5; ++r) {
                const uint8_t ink = isLabel ? (r < 2 ? 11u : 14u) : 13u;
                for(int c = 0; c < 3; ++c) {
                    if(!(miniGlyphs[glyph][r] & (4u >> c))) continue;
                    plot(cursorX + c, 2 + r, ink);
                }
            }
            cursorX += 4;
        }
        front[y * 32 + x] = TileCell{ uint16_t(start), uint8_t(bank) };
        front[y * 32 + x + 1] = TileCell{ uint16_t(start + 1), uint8_t(bank) };
    }
    void name(unsigned id, unsigned tile) {
        const auto found = assets.itemNames.find(id);
        if(found == assets.itemNames.end()) return;
        const auto tier = equipmentTier(id);
        const auto base = tier ? assets.itemNames.find(equipmentBaseId(id)) : found;
        if(base == assets.itemNames.end()) return;
        auto glyphs = base->second;
        while(!glyphs.empty() && glyphs.back() == 0x3000) glyphs.pop_back();
        text(glyphs, tile);
    }
    void item(unsigned id, unsigned quantity, unsigned tile, int x, int y, bool muted = false) {
        name(id, tile);
        const auto iconIt = assets.itemIcons.find(id);
        const unsigned type = iconIt != assets.itemIcons.end() ? iconIt->second : 0;
        const unsigned bank = muted && !(type >= 10 && type <= 11) ? 1u : 0u;
        if(id && type && type <= 12) map(shop.icons, 2, 2, x, y, (type - 1) * 4, bank ? 1 : -1);
        if(isUpgradeableEquipment(id)) miniLevelBadge(equipmentTier(id), x + 10, y + 1, bank);
        if(quantity) number(quantity, 2, x + 13, y, bank, true);
    }
};
} // namespace tt
