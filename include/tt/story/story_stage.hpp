#pragma once

#include "tt/characters/party_roster.hpp"
#include "tt/scene/actors.hpp"
#include "tt/scene/motion.hpp"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace tt {
// Temporary presentation state that belongs to the currently staged story
// event. Story actors never occupy party slots; they live strictly in
// SceneActorSource::Story and are cleared on scene change or event end.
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
    std::set<std::string> storyActorNames;
    // Explicitly hides the formal party while a cutscene stages its own cast.
    bool partyHidden = false;
    std::set<std::string> hiddenStoryActors;
    std::set<std::string> disabledAnimationActors;
    std::optional<LeaderWalk> scriptedWalk;

    void reset() {
        pendingMotion.reset();
        storyActorNames.clear();
        partyHidden = false;
        hiddenStoryActors.clear();
        disabledAnimationActors.clear();
        scriptedWalk.reset();
    }

    void clearCast() {
        storyActorNames.clear();
        partyHidden = false;
        hiddenStoryActors.clear();
        disabledAnimationActors.clear();
    }
};
} // namespace tt
