#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <stdexcept>

namespace tt {
// The battle view and the battle renderer share these helpers.
inline int byteSigned(unsigned n){return int(int8_t(uint8_t(n)));}
inline const char* elementName(unsigned element){
    static const char* const names[]={"none","ice","earth","thunder","wind","fire"};
    if(element>=6)throw std::runtime_error("Elemental type out of range");
    return names[element];
}
inline unsigned elementIndex(std::string_view name){
    static const char* const names[]={"none","ice","earth","thunder","wind","fire"};
    for(unsigned i=0;i<6;++i)if(name==names[i])return i;
    return unsigned(-1);
}

inline constexpr std::array<unsigned, 2> inspectionNumberLeft{ 88, 160 };
inline constexpr unsigned inspectionNumberWidth = 32;
inline constexpr unsigned inspectionNumberTop = 8;
inline constexpr unsigned inspectionNumberHeight = 16;

inline std::string inspectionNumberText(uint64_t value, bool hidden) {
    if(hidden) return "???";
    auto text = std::to_string(value);
    if(text.size() < 3) text.insert(0, 3 - text.size(), '0');
    return text;
}

inline std::array<uint32_t, inspectionNumberHeight> compactInspectionNumber(std::string_view digits) {
    if(digits.empty() || digits.size() > 20) throw std::invalid_argument("Invalid inspection number");
    // Three columns and one column of spacing fit eight digits on each line.
    // A uint64_t with more than sixteen digits fits within three five-row lines.
    constexpr std::array<std::array<unsigned, 5>, 10> font{ {
        { 7, 5, 5, 5, 7 },
        { 2, 6, 2, 2, 7 },
        { 7, 1, 7, 4, 7 },
        { 7, 1, 7, 1, 7 },
        { 5, 5, 7, 1, 1 },
        { 7, 4, 7, 1, 7 },
        { 7, 4, 7, 5, 7 },
        { 7, 1, 1, 1, 1 },
        { 7, 5, 7, 5, 7 },
        { 7, 5, 7, 1, 7 },
    } };
    constexpr unsigned digitsPerLine = inspectionNumberWidth / 4;
    const auto lines = (digits.size() + digitsPerLine - 1) / digitsPerLine;
    const unsigned scale = lines == 1 ? 2 : 1;
    const unsigned gap = lines == 2 ? 2 : 0;
    const auto height = lines * 5 * scale + (lines - 1) * gap;
    std::array<uint32_t, inspectionNumberHeight> rows{};
    const auto top = (rows.size() - height) / 2;
    for(size_t i = 0; i < digits.size(); ++i) {
        const auto y = top + (i / digitsPerLine) * (5 * scale + gap);
        const auto shift = inspectionNumberWidth - 3 - (i % digitsPerLine) * 4;
        const auto& glyph = font.at(unsigned(digits[i] - '0'));
        for(size_t row = 0; row < glyph.size(); ++row)
            for(unsigned repeat = 0; repeat < scale; ++repeat)
                rows.at(y + row * scale + repeat) |= uint32_t(glyph[row]) << shift;
    }
    return rows;
}
}
