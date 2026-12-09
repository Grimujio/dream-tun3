#pragma once
#include "tt/ui/field_state.hpp"
#include "tt/core/palette.hpp"
#include <array>
#include <cstdint>

namespace tt {
struct TreasurePresentation {
    TreasureState state;
    Palette palette{};
    std::array<unsigned,4> recipientSprites{};
    uint32_t frame=0;
};
}
