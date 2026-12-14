#pragma once
#include "tt/audio/music_id.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>

namespace tt {
enum class SoundSignal : uint16_t {
    EnemyAttack,
    FieldRecovery,
    Confirm,
    Cursor,
    Progress,
    TreasureOpen,
    EnemyDefeated,
    Rejected,
    BattleCursor,
    Falling,
    DoorOpen
};
inline constexpr std::size_t soundSignalCount = std::size_t(SoundSignal::DoorOpen) + 1;
inline constexpr std::array<const char*, soundSignalCount> soundSignalNames{
    "enemy_attack",   "field_recovery", "confirm",       "cursor",  "progress", "treasure_open",
    "enemy_defeated", "rejected",       "battle_cursor", "falling", "door_open"
};

// The only runtime sound payload: an index into the compiled sound-effect table.
struct SoundCommand {
    uint16_t id = 0;
    friend constexpr bool operator==(SoundCommand left, SoundCommand right) { return left.id == right.id; }
    friend constexpr bool operator!=(SoundCommand left, SoundCommand right) { return left.id != right.id; }
};

using PlaybackRequest = std::variant<MusicId, SoundCommand>;
}
