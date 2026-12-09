#pragma once

#include "tt/characters/party_roster.hpp"
#include "tt/scene/actors.hpp"
#include "tt/scene/ensemble.hpp"
#include "tt/scene/motion.hpp"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace tt {
// Temporary presentation state that belongs to the currently staged story
// event. It is reset when the event ends or the session returns to a new game.
struct StoryStageState {
    struct MovementRequest {
        SceneMotionKind kind = SceneMotionKind::Grid;
        std::vector<SceneMotionTarget> targets;
        SceneMotionOptions options;
        std::vector<std::string> participants;
    };
    struct LeaderWalk {
        int targetX = 0, targetY = 0;
        bool partyFollowers = false;
        std::vector<CharacterId> selectedFollowers;
        bool awaitArrival = false;
    };

    std::optional<MovementRequest> pendingMotion;
    std::optional<SceneCastBackup> nativeCastBase;
    std::set<std::string> nativeCastNames;
    std::set<std::string> storyActorNames;
    // A cast that staged the leader role stands for the party until it is released
    // by restore_party, a scene change or the end of the event.
    bool castStandsForParty = false;
    std::map<std::string, SceneActorVisibility> roleVisibility;
    std::set<std::string> disabledAnimationRoles;
    std::optional<LeaderWalk> scriptedWalk;

    void reset() {
        pendingMotion.reset();
        nativeCastBase.reset();
        nativeCastNames.clear();
        storyActorNames.clear();
        castStandsForParty = false;
        roleVisibility.clear();
        disabledAnimationRoles.clear();
        scriptedWalk.reset();
    }

    void clearCast() {
        nativeCastBase.reset();
        nativeCastNames.clear();
        storyActorNames.clear();
        castStandsForParty = false;
    }
};
} // namespace tt
