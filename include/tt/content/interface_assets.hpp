#pragma once
#include "tt/core/content.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include <cstdint>
#include <map>
#include <vector>

namespace tt {
struct InterfaceAssets {
    explicit InterfaceAssets(const Content& content);
    std::shared_ptr<const Json> definitions;
    std::shared_ptr<const OriginalCharacterResources> characterResources;
    std::map<std::string,SpriteBank> characterImages;
    std::map<std::string,std::vector<uint8_t>> banks;
    std::map<unsigned,Json> itemNames;
    std::map<unsigned,Json> itemDescriptions;
    std::map<unsigned,unsigned> itemIcons;
    std::map<unsigned,Json> skillNames;
    std::map<unsigned,Json> skillDescriptions;
    std::map<unsigned,unsigned> skillCosts;
    std::map<unsigned,unsigned> skillIcons;
    // The ten battle menu digits, decoded once: each digit owns two 8x8 tiles of the packed sheet.
    std::vector<uint8_t> battleListDigits;
};
}
