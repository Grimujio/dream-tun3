#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/characters/character_record.hpp"

namespace tt {
Json WorldSession::observe() const {
    Json characters = Json::array();
    for(const auto& record : roster.snapshot().records) characters.push_back(record.second);
    Json motionPaths = Json::object();
    for(const auto& entry : motion.snapshot().paths) {
        const auto& target = entry.second.target;
        motionPaths[entry.first] = { { "x", target.x }, { "y", target.y }, { "pose", target.pose } };
    }
    Json participants = Json::array();
    for(const auto& name : motion.snapshot().gridParticipants) participants.push_back(name);
    Json pending = Json::array();
    if(storyStage.pendingMotion)
        for(const auto& target : storyStage.pendingMotion->targets)
            pending.push_back(
                { { "actor", target.actor }, { "x", target.x }, { "y", target.y }, { "pose", target.pose } });
    Json roleVisibilityState = Json::object();
    for(const auto& entry : storyStage.roleVisibility)
        roleVisibilityState[entry.first] = entry.second == SceneActorVisibility::Visible  ? "visible"
                                           : entry.second == SceneActorVisibility::Hidden ? "hidden"
                                                                                          : "blink";
    const auto passages = terrain.passages();
    std::string passageBytes;
    passageBytes.reserve(passages.size());
    for(const auto passage : passages) passageBytes.push_back(char(passage));
    const auto passageCrc = checksum32(passageBytes);
    Json dialogueSpeaker = nullptr;
    if(dialogue.profile && dialogue.segment >= 0 && size_t(dialogue.segment) < dialogue.profile->segments.size()) {
        const auto& speaker = dialogue.profile->segments.at(dialogue.segment).speaker;
        if(speaker) dialogueSpeaker = *speaker;
    }
    Json result = { { "playthrough", playthroughValue },
                    { "frame", frame },
                    { "map", mapId },
                    { "visual", visualId },
                    { "camera", camera.snapshot() },
                    { "node", storyRuntime.node },
                    { "commands", storyRuntime.commands },
                    { "transitions", transitions },
                    { "last_operation", storyRuntime.lastOperation },
                    { "last_message", lastMessage },
                    { "last_event", storyRuntime.lastEvent },
                    { "event", Json::array({ storyRuntime.running, storyRuntime.ready, storyRuntime.delay,
                                             storyRuntime.pendingEvent ? storyRuntime.pendingEvent->number : 0 }) },
                    { "motion",
                      { { "kind", unsigned(motion.snapshot().kind) },
                        { "status", unsigned(motion.snapshot().status) },
                        { "paths", motionPaths },
                        { "participants", participants },
                        { "pending", pending },
                        { "remaining", motion.snapshot().remaining },
                        { "pixel_ticks", motion.snapshot().pixelTicks },
                        { "script_walking", bool(storyStage.scriptedWalk) } } },
                    { "speed", Json::array({ walkSpeed, camera.speed(), savedCameraSpeed }) },
                    { "actors", instances.encode().at("actors") },
                    { "remembered_formation", rememberedFormation },
                    { "characters", characters },
                    { "animation",
                      { { "frozen", freezeWalkAnimation }, { "disabled", storyStage.disabledAnimationRoles } } },
                    { "role_visibility", roleVisibilityState },
                    { "choice", storyRuntime.choice == StoryChoice::Yes  ? "yes"
                                : storyRuntime.choice == StoryChoice::No ? "no"
                                                                         : "none" },
                    { "gold", gold },
                    { "loot", lootProgress.encode() },
                    { "passage_crc32", passageCrc },
                    { "overlay", overlay ? overlay->snapshot() : Json(nullptr) },
                    { "reaction", reaction.snapshot() },
                    { "visible_scene_objects", visibleSceneObjects },
                    { "screen_overlay", screenOverlay },
                    { "field", field.snapshot() },
                    { "wave", effects.wave().snapshot() },
                    { "pulse", effects.palette().snapshot() },
                    { "flash", effects.flashEffect().snapshot() },
                    { "live_palette", livePalette },
                    { "target_palette", targetPalette },
                    { "fade", Json::array({ effects.fadeMode(), effects.fadeStep(), effects.fadeMask(),
                                            effects.fadeRate(), effects.paletteShift() }) },
                    { "audio", audioRequests },
                    { "last_audio", lastPlayback ? Json(*lastPlayback) : Json(nullptr) },
                    { "music", currentMusic ? Json(unsigned(*currentMusic)) : Json(nullptr) },
                    { "inventory", inventory.snapshot() },
                    { "dialogue",
                      { { "active", talking() },
                        { "from_event", dialogue.fromEvent },
                        { "segment", dialogue.segment },
                        { "token", dialogue.token },
                        { "opening", dialogue.opening },
                        { "closing", dialogue.closing },
                        { "close_frame", dialogue.closeFrame },
                        { "waiting", dialogue.waiting },
                        { "choice", dialogue.choice },
                        { "count", dialogue.glyphs.size() },
                        { "speed", dialogue.speed },
                        { "speaker", dialogueSpeaker },
                        { "npc_actor", dialogue.npcActor },
                        { "placement", dialogue.placement },
                        { "glyphs", dialogue.glyphs },
                        { "ink", dialogue.ink },
                        { "text_ink", textInk } } } };
    const auto progress = campaign.worldProgress();
    Json visibility = Json::object();
    for(const auto& entry : progress.npcVisibility) {
        Json names = Json::array();
        for(const auto& name : entry.second) names.push_back(name);
        visibility[std::to_string(entry.first)] = std::move(names);
    }
    result.update({ { "progress_flags", progress.flags },
                    { "conversation_stages", progress.conversationStages },
                    { "npc_visibility", std::move(visibility) } });
    return result;
}
}
