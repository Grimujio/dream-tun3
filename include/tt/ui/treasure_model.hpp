#pragma once
#include "tt/ui/field_state.hpp"
#include <array>
#include <cstdint>

namespace tt {
struct TreasurePresentation {
    TreasureState state;
    std::array<uint16_t,64> palette{};
    std::array<unsigned,4> recipientSprites{};
    uint32_t frame=0;
};
}
