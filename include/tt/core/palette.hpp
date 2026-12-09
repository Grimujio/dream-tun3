#pragma once
#include <array>
#include <cstdint>

namespace tt {
// A display palette: 64 colours in 0x00RRGGBB form, four 16-colour banks.
using Palette = std::array<uint32_t, 64>;
inline constexpr uint32_t opaqueWhite = 0xffffff;
} // namespace tt
