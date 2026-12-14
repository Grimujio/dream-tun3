#pragma once

#include "tt/audio/requests.hpp"
#include "tt/content/battle_art_catalog.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt::battle_effect {

inline SoundCommand effectSound(unsigned id) { return SoundCommand{ uint16_t(id) }; }

inline std::vector<uint32_t> paletteWords(const std::array<uint32_t, 13>& words) {
    return { words.begin(), words.end() };
}

inline const BattleClip& requiredClip(const std::optional<BattleClip>& clip, const char* name) {
    if(!clip) throw std::runtime_error(std::string("Missing battle effect clip: ") + name);
    return *clip;
}

inline const BattleTrajectory& requiredTrajectory(const std::optional<BattleTrajectory>& path, const char* name) {
    if(!path) throw std::runtime_error(std::string("Missing battle effect trajectory: ") + name);
    return *path;
}

inline const BattlePartyArt& requiredParty(const BattleArtCatalog& catalog, unsigned characterId) {
    const auto* party = catalog.party(characterId);
    if(!party) throw std::runtime_error("Missing battle party art for character " + std::to_string(characterId));
    return *party;
}

} // namespace tt::battle_effect
