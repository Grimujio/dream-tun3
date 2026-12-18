#pragma once
#include "tt/ui/field_state.hpp"
#include <array>
#include <optional>
#include <vector>

namespace tt {
struct MenuTrait {
    uint16_t id=0;
    uint64_t minLevel=1;
    bool unlocked=false;
    std::string name,description;
};
struct MenuActor {
    bool present=false,rear=false;
    uint32_t sprite = 0;
    uint64_t level=0;
    uint64_t hp=0,maxHp=0,mp=0,maxMp=0;
    uint64_t strength = 0, defense = 0, magicDefense = 0, intelligence = 0, speed = 0;
    uint64_t xp=0,remainingXp=0;
    std::vector<uint32_t> tactics;
    std::array<unsigned,6> equipmentItems{};
    std::array<uint64_t, 6> equipmentMaxHp{};
    EquipmentStats equipmentStats;
    std::vector<unsigned> specialSkills;
    std::vector<MenuTrait> traits;
    std::vector<std::optional<InventoryEntryView>> equipmentOptions;
    std::optional<EquipmentStats> equipmentPreview;
};
struct MenuPresentation {
    MenuState state;
    GoldBalance gold = 0;
    uint32_t frame = 0;
    std::vector<MenuActor> actors;
    std::vector<MenuActor> barracksActors;
    std::vector<InventoryEntryView> bagEntries;
    InventoryEntryView selectedEntry;
    bool selectedItemGroup=false,selectedTacticGroup=false;
    std::vector<KeyItemView> keyItems;
    std::array<std::array<uint32_t, PartyRoster::recordPreviewCapacity>, 3> recordActors{};
};
}
