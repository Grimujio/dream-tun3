#pragma once
#include "tt/audio/music_id.hpp"
#include <variant>

namespace tt {
enum class SoundId : uint16_t {
    EnemyAttack=0x5e,
    FieldRecovery=0x61,
    Confirm=0x6b,
    Cursor=0x6c,
    Progress=0x77,
    TreasureOpen=0x7b,
    EnemyDefeated=0x7c,
    Rejected=0x7e,
    BattleCursor=0x9a,
    Falling=0x9f
};

using PlaybackRequest = std::variant<MusicId,SoundId>;
}
