// Offline 1.5.5.2 save repair; not part of the runtime save path.
#pragma once
#include "tt/core/content.hpp"
#include <string>
#include <vector>

namespace tt {

struct SaveRepairReport {
    std::vector<std::string> mappedFlags;
    std::vector<std::string> droppedFlags;
    size_t droppedTreasureBits = 0;
    size_t droppedBuildings = 0;
    size_t droppedBuildingParts = 0;
    size_t droppedSceneObjects = 0;
    size_t partyMembersAdded = 0;
    size_t partyMembersHealed = 0;
};

// Converts a 1.5.5.2 world-save state to the current content vocabulary.
// This is an offline, one-time repair used by tunshi_save_repair; the game's
// runtime save path stays single-track and never calls this function.
Json repairLegacySaveState(const Content& content, const Json& oldState, SaveRepairReport& report);

} // namespace tt
