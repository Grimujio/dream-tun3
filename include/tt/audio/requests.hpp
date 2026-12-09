#pragma once
#include "tt/audio/music_id.hpp"
#include <cstddef>
#include <variant>

namespace tt {
enum class SoundId : uint16_t {
    EnemyAttack,
    FieldRecovery,
    Confirm,
    Cursor,
    Progress,
    TreasureOpen,
    EnemyDefeated,
    Rejected,
    BattleCursor,
    Falling
};
inline constexpr std::size_t soundIdCount = std::size_t(SoundId::Falling) + 1;

using PlaybackRequest = std::variant<MusicId,SoundId>;
}
