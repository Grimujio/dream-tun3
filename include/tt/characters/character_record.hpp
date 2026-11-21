#pragma once
#include "tt/characters/combat_data.hpp"
#include "tt/core/content.hpp"

namespace tt {
void to_json(Json& json,const OriginalCharacter& character);
void from_json(const Json& json,OriginalCharacter& character);
// Decode the current record shape and storage widths. The roster validates
// catalog references and live-state invariants before publishing a candidate.
OriginalCharacter decodeCharacterRecord(const Json& json);
}
