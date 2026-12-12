#include "tt/render/sprite_bank.hpp"
#include "tt/content/compressed_resource.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>

namespace tt {
SpriteBank::SpriteBank(const CharacterResources& resources, const std::string& descriptor) {
    constexpr size_t pixelBankByteBudget = 64 * 1024 * 1024;
    constexpr size_t partStorageByteBudget = 16 * 1024 * 1024;
    constexpr size_t framePixelBudget = pixelBankByteBudget / 4;
    size_t partSlots = partStorageByteBudget / sizeof(SpritePart);
    const auto definition = resources.json(descriptor);
    if(definition->at("schema") != 1 || definition->at("format") != "rgba8" || !definition->at("frames").is_object() ||
       definition->at("frames").empty())
        throw std::runtime_error("Invalid RGBA sprite descriptor");
    const auto read = [&](const std::string& file) {
        auto packed = resources.bytes(file);
        auto data = decompressResourceShared(*packed);
        if(data->size() > pixelBankByteBudget) throw std::runtime_error("Invalid RGBA sprite asset size");
        return data;
    };
    pixels = read(definition->at("pixels"));
    if(definition->contains("bindings")) {
        bindings = read(definition->at("bindings"));
        if(pixels->size() % 4 || bindings->size() != pixels->size() / 2)
            throw std::runtime_error("RGBA sprite binding size mismatch");
    } else if(pixels->size() % 4)
        throw std::runtime_error("RGBA sprite pixel size mismatch");
    for(const auto& entry : definition->at("frames").items()) {
        const auto& frame = entry.value();
        const auto& parts = frame.at("parts");
        if(!parts.is_array() || parts.empty()) throw std::runtime_error("Invalid RGBA sprite parts");
        if(parts.size() > partSlots) throw std::runtime_error("RGBA sprite part storage budget exceeded");
        partSlots -= parts.size();
        size_t remainingPixels = framePixelBudget;
        SpriteFrame parsed;
        parsed.parts.reserve(parts.size());
        for(const auto& part : parts) {
            const auto width = json_checks::bounded(part.at("width"), 512),
                       height = json_checks::bounded(part.at("height"), 512);
            const auto offset = json_checks::bounded(part.at("offset"), pixels->size() / 4);
            if(!width || !height || offset + width * height > pixels->size() / 4)
                throw std::runtime_error("RGBA sprite image outside bank");
            const auto area = size_t(width * height);
            if(area > remainingPixels) throw std::runtime_error("RGBA sprite frame pixel budget exceeded");
            remainingPixels -= area;
            part.at("x").get<int>();
            part.at("y").get<int>();
            if(!part.at("priority").is_boolean()) throw std::runtime_error("Invalid RGBA sprite geometry");
            parsed.parts.push_back({ part.at("x").get<int>(), part.at("y").get<int>(), uint16_t(width),
                                     uint16_t(height), uint32_t(offset), part.at("priority").get<bool>() });
            if(part.contains("display_height")) {
                const auto display = json_checks::bounded(part.at("display_height"), height);
                if(!display) throw std::runtime_error("Invalid sprite display height");
                parsed.parts.back().displayHeight = uint16_t(display);
            }
        }
        if(frame.contains("size")) {
            const auto& size = frame.at("size");
            if(!size.is_array() || size.size() != 2) throw std::runtime_error("Invalid RGBA sprite size");
            parsed.width = uint16_t(json_checks::bounded(size.at(0), 65535));
            parsed.height = uint16_t(json_checks::bounded(size.at(1), 65535));
            if(!parsed.width || !parsed.height) throw std::runtime_error("Invalid RGBA sprite size");
        }
        parsedFrames.emplace(entry.key(), std::move(parsed));
    }
}
uint32_t SpriteBank::rgba(const SpritePart& part, unsigned x, unsigned y) const {
    const size_t at = (size_t(part.offset) + y * part.width + x) * 4;
    const auto channel = [&](size_t offset) { return uint32_t(uint8_t(pixels->at(at + offset))); };
    return (channel(3) << 24) | (channel(0) << 16) | (channel(1) << 8) | channel(2);
}
uint16_t SpriteBank::binding(const SpritePart& part, unsigned x, unsigned y) const {
    if(isPureRgba()) return SpriteColors::unbound;
    const size_t at = (size_t(part.offset) + y * part.width + x) * 2;
    return uint16_t((unsigned(uint8_t(bindings->at(at))) << 8) | uint8_t(bindings->at(at + 1)));
}
uint32_t SpriteBank::color(const SpritePart& part, unsigned x, unsigned y, const SpriteColors& dynamic,
                           int brightness) const {
    if(!isPureRgba())
        if(const auto* bound = dynamic.find(binding(part, x, y))) return *bound;
    return gradeRgbBrightness(rgba(part, x, y) & 0xffffff, brightness);
}
}
