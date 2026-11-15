#pragma once
#include "tt/original_combat.hpp"

namespace tt {
// Decode the current record shape and storage widths. The roster validates
// catalog references and live-state invariants before publishing a candidate.
OriginalCharacter decodeCharacterRecord(const Json& json);
}
