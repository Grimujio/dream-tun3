#pragma once
#include "tt/core/content.hpp"
#include "tt/core/tile_data.hpp"
#include "tt/content/character_resources.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace tt {

// Non-owning views over decoded tile maps and glyph lists. The owning layouts
// below live as long as InterfaceAssets, which outlives every render frame.
struct TileMapView {
    const TileCell* data = nullptr;
    size_t size = 0;
    template <size_t N> TileMapView(const std::array<TileCell, N>& value) : data(value.data()), size(N) {}
    TileMapView(const std::vector<TileCell>& value) : data(value.data()), size(value.size()) {}
    const TileCell& operator[](size_t index) const { return data[index]; }
};

struct GlyphListView {
    const uint32_t* data = nullptr;
    size_t size = 0;
    template <size_t N> GlyphListView(const std::array<uint32_t, N>& value) : data(value.data()), size(N) {}
    GlyphListView(const std::vector<uint32_t>& value) : data(value.data()), size(value.size()) {}
    uint32_t operator[](size_t index) const { return data[index]; }
};

template <size_t N> using TileCells = std::array<TileCell, N>;

struct BattleInterfaceLayout {
    TileCells<81> enemyWindow{};
    TileCells<81> commandWindow{};
    TileCells<81> compactWindow{};
    TileCells<198> partyWindow{};
    TileCells<198> listWindow{};
    TileCells<9> divider{};
    std::array<uint32_t, 16> partyNames{};
    std::array<uint16_t, 8> partyTiles{};
    std::array<uint32_t, 429> enemyNames{};
    std::array<uint16_t, 12> enemyTiles{};
    std::array<uint32_t, 30> commandFonts{};
    std::array<int, 12> commandXy{};
    std::array<int, 16> numberOffsets{};
    std::array<int, 8> levelOffsets{};
    TileCells<6> meterFull{};
    TileCells<6> chargeFull{};
    TileCells<6> meterEmpty{};
    std::array<uint16_t, 5> windowTiles{};
    std::array<uint16_t, 3> numberTiles{};
    std::array<uint16_t, 4> meterTiles{};
    uint16_t packedNumberTileBase = 0;
    uint16_t listTextTileBase = 0;
    uint16_t listDigitTileBase = 0;
    std::array<int, 8> meterOffsets{};
    TileCells<168> listMap{};
    std::vector<uint8_t> listDigits;
};

struct MenuInterfaceLayout {
    std::array<uint32_t, 64> palette{};
    std::array<uint32_t, 72> labels{};
    TileCells<72> rootMap{};
    TileCells<21> status{};
    std::array<uint16_t, 10> smallDigits{};
    TileCells<36> actions{};
    TileCells<56> description{};
    TileCells<120> equipment{};
    TileCells<110> attributes{};
    std::array<int, 12> iconXy{};
    std::array<int, 12> cursorXy{};
    TileCells<16> useName{};
    TileCells<2> minus{};
    TileCells<100> prompts{};
    TileCells<396> bagMap{};
    TileCells<112> candidateMap{};
    TileCells<204> statusMap{};
    TileCells<136> statusLeft{};
    TileCells<460> skillBank{};
    TileCells<74> skillLevels{};
    TileCells<8> statusIcons{};
    TileCells<672> keyMap{};
    TileCells<32> displayMap{};
    TileCells<20> recordActions{};
    TileCells<24> recordTime{};
    uint16_t textTileBase = 0;
    uint16_t skillTileBase = 0;
    uint16_t skillTileEnd = 0;
};

struct ShopInterfaceLayout {
    std::array<uint32_t, 64> palette{};
    std::string uiTilesFile;
    std::string backTilesFile;
    TileCells<960> backMap{};
    std::array<uint32_t, 12> labels{};
    TileCells<80> maps{};
    TileCells<96> listMap{};
    TileCells<16> quantityMap{};
    TileCells<20> digitMap{};
    TileCells<2> currency{};
    TileCells<48> icons{};
    TileCells<12> compare{};
    uint16_t listNameTileBase = 0;
    uint16_t quantityNameTileBase = 0;
};

struct TacticsInterfaceLayout {
    TileCells<16> icons{};
    TileCells<24> actions{};
};

struct TreasureInterfaceLayout {
    TileCells<56> popup{};
    TileCells<60> selection{};
    std::vector<std::array<uint32_t, 2>> partyNames;
};

struct CharacterInterface {
    std::string file;
    std::array<uint32_t, 2> nameGlyphs{};
    std::array<uint16_t, 2> glyphTiles{};
    TileCells<8> nameMap{};
    uint16_t battleNameBackground = 0;
    uint16_t shopSpacing = 32;
    uint16_t recordSpacing = 32;
};

struct InterfaceAssets {
    explicit InterfaceAssets(const Content& content);
    std::shared_ptr<const OriginalCharacterResources> characterResources;
    BattleInterfaceLayout battle;
    MenuInterfaceLayout menu;
    ShopInterfaceLayout shop;
    TacticsInterfaceLayout tactics;
    TreasureInterfaceLayout treasure;
    std::vector<std::vector<uint32_t>> keyNameGlyphs;
    std::vector<std::vector<uint32_t>> cashSkillNames;
    std::vector<std::vector<uint32_t>> prompts;
    std::map<std::string, std::vector<uint8_t>> banks;
    std::map<unsigned, std::vector<uint32_t>> itemNames;
    std::map<unsigned, std::vector<uint32_t>> itemDescriptions;
    std::map<unsigned, unsigned> itemIcons;
    std::map<unsigned, std::vector<uint32_t>> skillNames;
    std::map<unsigned, std::vector<uint32_t>> skillDescriptions;
    std::map<unsigned, unsigned> skillCosts;
    std::map<unsigned, unsigned> skillIcons;
    std::vector<CharacterInterface> characterPresentations;
    std::map<unsigned, CharacterInterface> characterInterfaces;
    std::map<unsigned, CharacterInterface> worldActorInterfaces;
    // The ten battle menu digits, decoded once: each digit owns two 8x8 tiles of the packed sheet.
    std::vector<uint8_t> battleListDigits;

    const CharacterInterface& characterInterface(unsigned id) const;
    const CharacterInterface& worldActorInterface(unsigned id) const;
    const CharacterInterface* findWorldActorInterface(unsigned id) const;
};
} // namespace tt
