#pragma once
#include "tt/content/character_resources.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace tt {
// Non-owning view of the local sprite row and the sheet's shared colour bank.
class SpriteColors {
public:
    static constexpr unsigned sheetBase = 256;
    static constexpr unsigned unbound = 65535;
    template <class Colors> static SpriteColors sheet(const Colors& colors, size_t localCount) {
        if(localCount > colors.size() || localCount > sheetBase) throw std::out_of_range("Invalid sprite colour bank");
        return { colors.data(), localCount, colors.size() };
    }
    template <class Colors> static SpriteColors local(const Colors& colors, size_t first, size_t count) {
        if(first > colors.size() || count > colors.size() - first || count > unbound)
            throw std::out_of_range("Invalid sprite colour range");
        return { colors.data() + first, count, 0 };
    }
    const uint32_t* find(unsigned role) const {
        if(role == unbound) return nullptr;
        if(role < localCount) return data + role;
        if(role >= sheetBase && role - sheetBase < sheetCount) return data + (role - sheetBase);
        return nullptr;
    }

private:
    SpriteColors(const uint32_t* data, size_t local, size_t shared)
        : data(data), localCount(local), sheetCount(shared) {}
    const uint32_t* data;
    size_t localCount, sheetCount;
};
// One published image region inside a frame. Its geometry is fixed when the bank loads.
struct SpritePart {
    int x = 0, y = 0;
    uint16_t width = 0, height = 0;
    uint32_t offset = 0;
    bool priority = false;
    uint16_t displayHeight = 0;
};
// A frame is a publication list of parts; a full-screen image also declares its size.
struct SpriteFrame {
    std::vector<SpritePart> parts;
    uint16_t width = 0, height = 0;
};
// The only runtime character image format. Source tiles/palettes never enter this decoder.
class SpriteBank {
public:
    SpriteBank(const CharacterResources& resources,const std::string& descriptor);
    bool hasFrame(const std::string& key) const { return parsedFrames.find(key) != parsedFrames.end(); }
    const SpriteFrame& frame(const std::string& key)const{return parsedFrames.at(key);}
    uint32_t rgba(const SpritePart& part,unsigned x,unsigned y)const;
    uint16_t binding(const SpritePart& part,unsigned x,unsigned y)const;
    uint32_t color(const SpritePart& part, unsigned x, unsigned y, const SpriteColors& dynamic,
                   int brightness = 0) const;
    // A pure colour bank carries no palette bindings; every pixel is unbound.
    bool isPureRgba()const{return !bindings;}
private:
    std::shared_ptr<const std::string> pixels,bindings;
    std::unordered_map<std::string,SpriteFrame> parsedFrames;
};
}
