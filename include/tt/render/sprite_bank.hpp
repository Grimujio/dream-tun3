#pragma once
#include "tt/original_character_resources.hpp"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace tt {
// One published image region inside a frame. Its geometry is fixed when the bank loads.
struct SpritePart {
    int x = 0, y = 0;
    uint16_t width = 0, height = 0;
    uint32_t offset = 0;
    uint8_t cost = 1;
    bool priority = false;
    bool wrap = false;
};
// A frame is a publication list of parts; a full-screen image also declares its size.
struct SpriteFrame {
    std::vector<SpritePart> parts;
    uint16_t width = 0, height = 0;
};
// The only runtime character image format. Source tiles/palettes never enter this decoder.
class SpriteBank {
public:
    SpriteBank(const OriginalCharacterResources& resources,const std::string& descriptor);
    // The descriptor document, for initialization-time metadata such as clips and hit animations.
    const Json& document()const{return *definition;}
    const SpriteFrame& frame(const std::string& key)const{return parsedFrames.at(key);}
    uint32_t rgba(const SpritePart& part,unsigned x,unsigned y)const;
    uint16_t binding(const SpritePart& part,unsigned x,unsigned y)const;
    uint32_t color(const SpritePart& part,unsigned x,unsigned y,const std::vector<uint32_t>& dynamic,int brightness=0)const;
    // A pure colour bank carries no palette bindings; every pixel is unbound.
    bool isPureRgba()const{return !bindings;}
private:
    std::shared_ptr<const Json> definition;
    std::shared_ptr<const std::string> pixels,bindings;
    std::unordered_map<std::string,SpriteFrame> parsedFrames;
};
}
