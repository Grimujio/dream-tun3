#pragma once
#include "tt/scene/actors.hpp"
#include "tt/scene/motion.hpp"

namespace tt {
struct SceneCastBackup {
    std::vector<SceneActor> actors;
    // Names retain drawing precedence; only displaced actors retain geometry.
    std::vector<std::string> drawOrder;
};
// Commit a placement batch atomically, retaining displaced character instances.
SceneCastBackup placeSceneActors(SceneActors& actors,const Json& operations);
void restoreSceneCast(SceneActors& actors,const SceneCastBackup& backup,const std::set<std::string>& cast);
// Parse movement-local animation options without changing the scene.
SceneMotionOptions namedSceneMotionOptions(const Json& instruction);
// Resolve a live target with the declared layout/transient lifetime.
const SceneActor& namedSceneActor(const SceneActors& actors,const Json& target);
// Validate an instant position/pose edit while retaining untouched geometry.
ScenePosition namedActorPosition(const Json& target,ScenePosition current={});
}
