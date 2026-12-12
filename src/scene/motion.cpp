#include "tt/scene/motion.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace tt {
namespace {
constexpr int dx[4] = { 0, 0, -1, 1 }, dy[4] = { -1, 1, 0, 0 };
int cell(int pixel) { return pixel / 32 - (pixel % 32 < 0 ? 1 : 0); }
}
void SceneMotion::velocity(ScenePosition& actor, SceneMotionPath& path) {
    const int x = actor.x - path.target.x, y = actor.y - path.target.y;
    if(!x && !y) return;
    if(!x) {
        path.major = 1;
        path.vy = y < 0 ? 1 : -1;
        actor.heading = y < 0 ? ActorFacing::South : ActorFacing::North;
    } else if(!y) {
        path.major = 0;
        path.vx = x < 0 ? 1 : -1;
        actor.heading = x < 0 ? ActorFacing::East : ActorFacing::West;
    } else if(std::abs(y) < std::abs(x)) {
        path.major = 0;
        path.vx = x < 0 ? 1 : -1;
        path.minorRate = std::abs(y) * 100 / std::abs(x);
        path.minorSign = y < 0 ? 1 : -1;
        actor.heading = x < 0 ? ActorFacing::East : ActorFacing::West;
    } else {
        path.major = 1;
        path.vy = y < 0 ? 1 : -1;
        path.minorRate = std::abs(x) * 100 / std::abs(y);
        path.minorSign = x < 0 ? 1 : -1;
        actor.heading = y < 0 ? ActorFacing::South : ActorFacing::North;
    }
}
void SceneMotion::begin(SceneActors& actors, SceneMotionKind kind, const std::vector<SceneMotionTarget>& targets,
                        SceneMotionOptions options, std::vector<std::string> participants) {
    if(busy()) throw std::runtime_error("Cannot replace an active scene movement batch");
    if(kind != SceneMotionKind::Pixel && kind != SceneMotionKind::Grid)
        throw std::runtime_error("Unknown scene movement kind");
    if(options.speed > maximumSceneMotionSpeed) throw std::runtime_error("Unsupported scene movement speed");
    if(kind == SceneMotionKind::Grid && !options.speed)
        throw std::runtime_error("Grid movement needs a positive speed");
    if(targets.size() > actors.snapshot().actors.size())
        throw std::runtime_error("Movement has more targets than scene instances");
    for(const auto* names : { &options.disabledAnimation, &options.alternateAnimation })
        for(const auto& name : *names) actors.actor(name);
    SceneMotionSnapshot candidate;
    candidate.kind = kind;
    candidate.status = SceneMotionStatus::Running;
    candidate.options = std::move(options);
    candidate.generation = actors.generation();
    auto preview = actors;
    std::vector<std::pair<std::string, ScenePosition>> changes;
    for(const auto& target : targets) {
        auto position = actors.actor(target.actor).position;
        auto final = position;
        final.setPose(target.pose);
        final.x = target.x;
        final.y = target.y;
        if(kind == SceneMotionKind::Grid) {
            if(target.x < -32768 || target.x > 32768 || target.y < -32768 || target.y > 32768)
                throw std::runtime_error("Grid target outside supported coordinates");
            final.x *= 32;
            final.y *= 32;
        }
        preview.setPosition(target.actor, final);
        SceneMotionPath path;
        path.target = target;
        if(kind == SceneMotionKind::Pixel) {
            velocity(position, path);
            changes.emplace_back(target.actor, position);
        }
        if(!candidate.paths.emplace(target.actor, std::move(path)).second)
            throw std::runtime_error("Duplicate movement actor: " + target.actor);
    }
    if(kind == SceneMotionKind::Grid) {
        if(participants.empty())
            for(const auto& target : targets) participants.push_back(target.actor);
        for(const auto& name : participants) {
            actors.actor(name);
            if(!candidate.gridParticipants.insert(name).second)
                throw std::runtime_error("Duplicate grid participant: " + name);
        }
        for(const auto& path : candidate.paths)
            if(!candidate.gridParticipants.count(path.first))
                throw std::runtime_error("Grid target is outside movement participants");
    }
    actors.applyPositions(changes);
    using std::swap;
    swap(state, candidate);
}
void SceneMotion::cancel() {
    state = {};
    state.status = SceneMotionStatus::Cancelled;
}
void SceneMotion::step(SceneActors& actors, uint32_t frame) {
    if(!busy()) return;
    if(state.generation != actors.generation()) {
        cancel();
        return;
    }
    auto candidate = state;
    candidate.lastGridStep = 0;
    auto scene = actors.snapshot();
    const auto speed = candidate.options.speed;
    if(candidate.kind == SceneMotionKind::Pixel) {
        bool moving = false;
        for(auto& instance : scene.actors) {
            const auto found = candidate.paths.find(instance.name);
            if(found == candidate.paths.end()) continue;
            auto& actor = instance.position;
            auto& path = found->second;
            const auto& target = path.target;
            if(actor.x == target.x && actor.y == target.y) {
                actor.setPose(target.pose);
                actor.heading.reset();
            } else {
                unsigned steps = speed;
                if(!steps) steps = (candidate.pixelTicks & 1) ? 0 : 1;
                for(unsigned step = 0; step < steps; ++step) {
                    if(path.major == 0) {
                        if(actor.x != target.x) actor.x += path.vx;
                        if(actor.y != target.y) {
                            const int value = path.minorRate + path.remainder;
                            actor.y += path.minorSign * (value / 100);
                            path.remainder = value % 100;
                        }
                    } else {
                        if(actor.y != target.y) actor.y += path.vy;
                        if(actor.x != target.x) {
                            const int value = path.minorRate + path.remainder;
                            actor.x += path.minorSign * (value / 100);
                            path.remainder = value % 100;
                        }
                    }
                }
                moving = true;
            }
        }
        if(moving) {
            // One gait phase per half-cell travelled. A zero speed remains
            // the special half-pixel pace used by scenery, not a grid speed.
            const auto phase =
                uint32_t(uint64_t(candidate.pixelTicks) * std::max(1u, unsigned(speed) * 2) / sceneCellPixels);
            for(auto& actor : scene.actors) {
                if(candidate.options.onlyTargetAnimation && !candidate.paths.count(actor.name)) continue;
                if(!actor.position.heading || candidate.options.disabledAnimation.count(actor.name)) continue;
                actor.position.facing = candidate.options.alternateAnimation.count(actor.name)
                                            ? oppositeFacing(*actor.position.heading)
                                            : *actor.position.heading;
                actor.position.animateGait(phase);
            }
            ++candidate.pixelTicks;
        } else {
            candidate.kind = SceneMotionKind::None;
            candidate.status = SceneMotionStatus::Completed;
        }
    }
    if(candidate.kind == SceneMotionKind::Grid && !candidate.remaining) {
        bool moving = false;
        for(auto& instance : scene.actors) {
            if(!candidate.gridParticipants.count(instance.name)) continue;
            auto& actor = instance.position;
            const auto found = candidate.paths.find(instance.name);
            if(found != candidate.paths.end()) {
                const auto& target = found->second.target;
                const int x = cell(actor.x), y = cell(actor.y);
                if(x != target.x || y != target.y) {
                    actor.heading = x != target.x ? (x > target.x ? ActorFacing::West : ActorFacing::East)
                                                  : (y > target.y ? ActorFacing::North : ActorFacing::South);
                    moving = true;
                    continue;
                }
                actor.setPose(target.pose);
            }
            actor.heading.reset();
            actor.gaitPhase.reset();
        }
        if(moving)
            candidate.remaining = sceneCellPixels;
        else {
            candidate.kind = SceneMotionKind::None;
            candidate.status = SceneMotionStatus::Completed;
        }
    }
    constexpr unsigned halfCell = sceneCellPixels / 2;
    const bool crossedHalfCell =
        candidate.remaining && candidate.remaining <= halfCell && candidate.remaining + state.lastGridStep > halfCell;
    if(candidate.kind != SceneMotionKind::Pixel && !candidate.options.freezeGridAnimation &&
       (candidate.remaining == sceneCellPixels || crossedHalfCell)) {
        for(auto& instance : scene.actors) {
            if(!candidate.gridParticipants.count(instance.name) || !instance.position.heading) continue;
            auto& actor = instance.position;
            const unsigned gait =
                (candidate.remaining - 1) / halfCell + 2 * (frame / (speed == 1 ? sceneCellPixels : halfCell));
            actor.facing = *actor.heading;
            actor.animateGait(gait);
        }
    }
    if(candidate.remaining) {
        const unsigned gridStep = std::min<unsigned>(speed, candidate.remaining);
        candidate.lastGridStep = gridStep;
        candidate.remaining -= gridStep;
        for(auto& instance : scene.actors) {
            if(!candidate.gridParticipants.count(instance.name) || !instance.position.heading) continue;
            auto& actor = instance.position;
            const auto index = unsigned(*actor.heading);
            actor.x += dx[index] * int(gridStep);
            actor.y += dy[index] * int(gridStep);
        }
    }
    std::vector<std::pair<std::string, ScenePosition>> changes;
    for(const auto& actor : scene.actors) changes.emplace_back(actor.name, actor.position);
    actors.applyPositions(changes);
    using std::swap;
    swap(state, candidate);
}
}
