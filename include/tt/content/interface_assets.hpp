#pragma once
#include "tt/core/content.hpp"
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
    const uint16_t* data = nullptr;
    size_t size = 0;
    template <size_t N> TileMapView(const std::array<uint16_t, N>& value) : data(value.data()), size(N) {}
    TileMapView(const std::vector<uint16_t>& value) : data(value.data()), size(value.size()) {}
    uint16_t operator[](size_t index) const { return data[index]; }
};

struct GlyphListView {
    const uint32_t* data = nullptr;
    size_t size = 0;
    template <size_t N> GlyphListView(const std::array<uint32_t, N>& value) : data(value.data()), size(N) {}
    GlyphListView(const std::vector<uint32_t>& value) : data(value.data()), size(value.size()) {}
    uint32_t operator[](size_t index) const { return data[index]; }
};

template <size_t N> using TileWords = std::array<uint16_t, N>;

struct BattleInterfaceLayout {
    std::array<uint16_t, 81> enemyWindow{};
    std::array<uint16_t, 81> commandWindow{};
    std::array<uint16_t, 81> compactWindow{};
    std::array<uint16_t, 198> partyWindow{};
    std::array<uint16_t, 198> listWindow{};
    std::array<uint16_t, 9> divider{};
    std::array<uint32_t, 16> partyNames{};
    std::array<uint16_t, 8> partyTiles{};
    std::array<uint32_t, 429> enemyNames{};
    std::array<uint16_t, 12> enemyTiles{};
    std::array<uint32_t, 30> commandFonts{};
    std::array<int, 12> commandXy{};
    std::array<int, 16> numberOffsets{};
    std::array<int, 8> levelOffsets{};
    std::array<uint16_t, 6> meterFull{};
    std::array<uint16_t, 6> chargeFull{};
    std::array<uint16_t, 6> meterEmpty{};
    std::array<int, 8> meterOffsets{};
    std::array<uint16_t, 168> listMap{};
    std::vector<uint8_t> listDigits;
};

struct MenuInterfaceLayout {
    std::array<uint32_t, 64> palette{};
    std::array<uint32_t, 72> labels{};
    std::array<uint16_t, 72> rootMap{};
    std::array<uint16_t, 21> status{};
    std::array<uint16_t, 10> smallDigits{};
    std::array<uint16_t, 36> actions{};
    std::array<uint16_t, 56> description{};
    std::array<uint16_t, 120> equipment{};
    std::array<uint16_t, 110> attributes{};
    std::array<int, 12> iconXy{};
    std::array<int, 12> cursorXy{};
    TileWords<16> useName{};
    std::array<uint16_t, 2> minus{};
    std::array<uint16_t, 100> prompts{};
    std::array<uint16_t, 396> bagMap{};
    std::array<uint16_t, 112> candidateMap{};
    std::array<uint16_t, 204> statusMap{};
    std::array<uint16_t, 136> statusLeft{};
    std::array<uint16_t, 460> skillBank{};
    std::array<uint16_t, 74> skillLevels{};
    std::array<uint16_t, 8> statusIcons{};
    std::array<uint16_t, 672> keyMap{};
    std::array<uint16_t, 32> displayMap{};
    std::array<uint16_t, 20> recordActions{};
    std::array<uint16_t, 24> recordTime{};
};

struct ShopInterfaceLayout {
    std::array<uint32_t, 64> palette{};
    std::string uiTilesFile;
    std::string backTilesFile;
    std::array<uint16_t, 960> backMap{};
    std::array<uint32_t, 12> labels{};
    std::array<uint16_t, 80> maps{};
    std::array<uint16_t, 96> listMap{};
    TileWords<16> quantityMap{};
    std::array<uint16_t, 20> digitMap{};
    std::array<uint16_t, 2> currency{};
    std::array<uint16_t, 48> icons{};
    std::array<uint16_t, 12> compare{};
};

struct TacticsInterfaceLayout {
    TileWords<16> icons{};
    std::array<uint16_t, 24> actions{};
    std::array<uint16_t, 21> scroll{};
    std::array<uint16_t, 7> nameSlots{};
};

struct TreasureInterfaceLayout {
    std::array<uint16_t, 56> popup{};
    std::array<uint16_t, 60> selection{};
    std::vector<std::array<uint32_t, 2>> partyNames;
};

struct CharacterInterface {
    std::string file;
    std::array<uint32_t, 2> nameGlyphs{};
    std::array<uint16_t, 2> glyphTiles{};
    std::array<uint16_t, 8> nameMap{};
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
