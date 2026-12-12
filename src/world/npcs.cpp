#include "tt/world/session.hpp"
#include "tt/content/world_map_catalog.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace tt {
void WorldSession::loadNpcs(unsigned map) { instances = planNpcLayout(map, instances, campaign); }

SceneActors WorldSession::planNpcLayout(unsigned map, const SceneActors& actors, const Campaign& progress) const {
    const auto& scene = story.npcActors(uint16_t(map));
    auto snapshot = actors.snapshot();
    snapshot.actors.erase(std::remove_if(snapshot.actors.begin(), snapshot.actors.end(),
                                         [](const SceneActor& actor) { return actor.source == SceneActorSource::Map; }),
                          snapshot.actors.end());
    for(const auto& row : scene) {
        ScenePosition position;
        position.x = row.x;
        position.y = row.y;
        position.facing = ActorFacing(row.facing);
        position.frame = row.frame;
        position.jump = row.specialPose;
        if(row.heading) position.heading = ActorFacing(*row.heading);
        position.conversation = row.conversation;
        SceneActor actor{ row.name, SceneActorReference::npc(row.graphic), std::move(position),
                          SceneActorLifetime::Layout, SceneActorSource::Map };
        actor.role = row.role;
        actor.layout = row.layout;
        const bool visible = progress.mapNpcVisible(map, row.name, row.visible);
        actor.visibility = visible ? SceneActorVisibility::Visible : SceneActorVisibility::Hidden;
        snapshot.actors.push_back(std::move(actor));
    }
    auto candidate = actors;
    candidate.restore(std::move(snapshot));
    return candidate;
}

Json WorldSession::npcLayoutSnapshot(unsigned map, const Campaign& progress) const {
    const auto planned = planNpcLayout(map, instances, progress);
    Json rows = Json::array();
    for(const auto& actor : planned.snapshot().actors) {
        if(actor.source != SceneActorSource::Map) continue;
        rows.push_back(
            { { "name", actor.name },
              { "x", actor.position.x },
              { "y", actor.position.y },
              { "pose", actor.position.pose() },
              { "heading", actor.position.heading ? Json(facingIndex(*actor.position.heading)) : Json(nullptr) },
              { "visible", actor.visibility == SceneActorVisibility::Visible } });
    }
    return rows;
}

void WorldSession::updateNpcRoaming() {
    if(storyRuntime.running || talking() || storyStage.scriptedWalk) return;
    const auto& rows = story.npcActors(mapId);
    const auto& actors = instances.snapshot().actors;
    std::vector<std::pair<std::string, ScenePosition>> updates;
    for(const auto& row : rows) {
        if(!row.roaming) continue;
        const auto& name = row.name;
        const auto found =
            std::find_if(actors.begin(), actors.end(), [&](const SceneActor& actor) { return actor.name == name; });
        if(found == actors.end() || found->visibility == SceneActorVisibility::Hidden) continue;
        const auto& area = *row.roaming;
        const int left = area[0], top = area[1];
        const int right = area[2], bottom = area[3];
        auto position = found->position;
        if(!position.heading) continue;
        const auto choose = [&] {
            uint32_t value = 2166136261u;
            for(unsigned char byte : name) value = (value ^ byte) * 16777619u;
            value ^= uint32_t(mapId) * 0x9e3779b9u;
            value ^= (frame / 32) * 0x85ebca6bu;
            value ^= value >> 16;
            return ActorFacing(unsigned(value) & 3);
        };
        int x = position.x, y = position.y;
        if(*position.heading == ActorFacing::North)
            --y;
        else if(*position.heading == ActorFacing::South)
            ++y;
        else if(*position.heading == ActorFacing::West)
            --x;
        else
            ++x;
        const bool outside = x < left || x > right || y < top || y > bottom;
        const bool returning = (position.x < left && x > position.x) || (position.x > right && x < position.x) ||
                               (position.y < top && y > position.y) || (position.y > bottom && y < position.y);
        bool blocked = outside && !returning;
        if(!blocked) {
            if(x < 0 || y < 0)
                blocked = true;
            else {
                const int leftCell = x / 32, rightCell = (x + 31) / 32, topCell = y / 32, bottomCell = (y + 31) / 32;
                for(int cy = topCell; cy <= bottomCell && !blocked; ++cy)
                    for(int cx = leftCell; cx <= rightCell && !blocked; ++cx) {
                        const auto tile = terrainCell(cx, cy);
                        if(!tile || !tile->walkable()) blocked = true;
                    }
            }
        }
        if(!blocked)
            for(const auto& other : actors) {
                if(other.name == name || other.visibility == SceneActorVisibility::Hidden) continue;
                if(std::abs(x - other.position.x) < 32 && std::abs(y - other.position.y) < 32) {
                    blocked = true;
                    break;
                }
            }
        if(!blocked) {
            position.x = x;
            position.y = y;
        } else if((frame & 31) == 0) {
            if(position.x < left)
                position.heading = ActorFacing::East;
            else if(position.x > right)
                position.heading = ActorFacing::West;
            else if(position.y < top)
                position.heading = ActorFacing::South;
            else if(position.y > bottom)
                position.heading = ActorFacing::North;
            else if((position.x & 31) || (position.y & 31))
                position.heading = oppositeFacing(*position.heading);
            else
                position.heading = choose();
        }
        position.facing = *position.heading;
        position.animateGait(frame / 16);
        if(position.x != found->position.x || position.y != found->position.y ||
           position.pose() != found->position.pose() || position.heading != found->position.heading ||
           position.gaitPhase != found->position.gaitPhase)
            updates.emplace_back(name, std::move(position));
    }
    if(!updates.empty()) instances.applyPositions(updates);
}
}
