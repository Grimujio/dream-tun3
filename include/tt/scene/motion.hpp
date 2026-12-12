#pragma once
#include "tt/scene/actors.hpp"

namespace tt {
inline constexpr unsigned sceneCellPixels = 32;
inline constexpr unsigned maximumSceneMotionSpeed = sceneCellPixels;
enum class SceneMotionKind {None,Pixel,Grid};
enum class SceneMotionStatus {Idle,Running,Completed,Cancelled};
struct SceneMotionTarget {
    std::string actor;
    int x=0,y=0;
    uint8_t pose=0;
};
struct SceneMotionOptions {
    uint8_t speed=2;
    bool freezeGridAnimation=false;
    bool onlyTargetAnimation=false;
    std::set<std::string> disabledAnimation,alternateAnimation;
};
struct SceneMotionPath {
    SceneMotionTarget target;
    int vx=0,vy=0,major=0,minorRate=0,remainder=0,minorSign=1;
};
struct SceneMotionSnapshot {
    SceneMotionKind kind=SceneMotionKind::None;
    SceneMotionStatus status=SceneMotionStatus::Idle;
    SceneMotionOptions options;
    std::map<std::string,SceneMotionPath> paths;
    std::set<std::string> gridParticipants;
    uint32_t pixelTicks=0;
    unsigned remaining=0;
    unsigned lastGridStep=0;
    uint64_t generation=0;
};
class SceneMotion {
public:
    const SceneMotionSnapshot& snapshot() const {return state;}
    bool busy() const {return state.status==SceneMotionStatus::Running;}
    void begin(SceneActors& actors,SceneMotionKind kind,const std::vector<SceneMotionTarget>& targets,
               SceneMotionOptions options={},std::vector<std::string> gridParticipants={});
    void step(SceneActors& actors,uint32_t frame);
    void cancel();
private:
    SceneMotionSnapshot state;
    static void velocity(ScenePosition& actor,SceneMotionPath& path);
};
}
