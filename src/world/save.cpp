#include "tt/world/save_slots.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <limits>

namespace tt {
namespace {
using json_checks::bounded;
template <class Container> void numbers(const Json& values, Container& target, uint64_t high) {
    if(!values.is_array() || values.size() > target.size()) throw std::runtime_error("World save array size mismatch");
    // Optional ordered lists are prefixes; omitted trailing entries use the
    // destination's empty default.
    std::fill(target.begin(), target.end(), typename Container::value_type{});
    for(size_t i = 0; i < values.size(); ++i)
        target[i] = static_cast<typename Container::value_type>(bounded(values.at(i), high));
}
Json progressValue(const Campaign::WorldProgress& progress) {
    Json visibility = Json::object();
    for(const auto& entry : progress.npcVisibility) {
        Json names = Json::array();
        for(const auto& name : entry.second) names.push_back(name);
        visibility[std::to_string(entry.first)] = std::move(names);
    }
    return { { "progress_flags", progress.flags },
             { "conversation_stages", progress.conversationStages },
             { "npc_visibility", std::move(visibility) } };
}

Campaign::Checkpoint campaignCheckpoint(const Json& value) {
    json_checks::requiredFields(value, { "version", "state" });
    if(value.at("version") != 1) throw std::runtime_error("Unknown campaign checkpoint version");
    if(!value.at("state").is_object()) throw std::runtime_error("Campaign state table mismatch");
    Campaign::Checkpoint result;
    for(const auto& entry : value.at("state").items())
        result.variables.emplace(entry.key(), json_checks::bounded(entry.value(), UINT64_MAX));
    if(value.contains("consumed")) {
        if(!value.at("consumed").is_array()) throw std::runtime_error("Invalid campaign trigger checkpoint");
        for(const auto& row : value.at("consumed")) result.consumedTriggers.insert(row.get<std::string>());
    }
    return result;
}

Campaign::WorldProgress worldProgressValue(const Json& value) {
    Campaign::WorldProgress result;
    if(value.contains("progress_flags")) {
        if(!value.at("progress_flags").is_array()) throw std::runtime_error("Invalid world progress flags");
        for(const auto& row : value.at("progress_flags")) result.flags.insert(row.get<std::string>());
    }
    if(value.contains("conversation_stages")) {
        if(!value.at("conversation_stages").is_object()) throw std::runtime_error("Invalid NPC dialogue state");
        for(const auto& row : value.at("conversation_stages").items())
            result.conversationStages.emplace(row.key(), row.value().get<std::string>());
    }
    if(value.contains("npc_visibility")) {
        if(!value.at("npc_visibility").is_object()) throw std::runtime_error("Invalid NPC visibility table");
        for(const auto& row : value.at("npc_visibility").items()) {
            const auto map = std::stoul(row.key());
            if(std::to_string(map) != row.key() || map > 65535) throw std::runtime_error("Unknown NPC visibility map");
            std::set<std::string> names;
            if(!row.value().is_array()) throw std::runtime_error("Invalid NPC visibility list");
            for(const auto& name : row.value()) names.insert(name.get<std::string>());
            result.npcVisibility.emplace(unsigned(map), std::move(names));
        }
    }
    return result;
}
}

bool WorldSession::canSave() const {
    const auto kind = interaction().kind;
    const auto& sceneActors = instances.snapshot().actors;
    const bool temporary = std::any_of(sceneActors.begin(), sceneActors.end(), [](const SceneActor& actor) {
        return actor.lifetime == SceneActorLifetime::Transient;
    });
    const bool menu = flow == Flow::Interaction && kind == WorldInteractionKind::Menu;
    if((flow != Flow::Field && !menu) || !sceneIsStable() || storyStage.nativeCastBase || temporary) return false;
    const auto leader = roster.leaderId();
    if(!leader) return false;
    const auto name = instances.forRole(SceneActorSource::Party, formationRole(0));
    if(!name) return false;
    const auto& actor = instances.actor(*name);
    return actor.reference.kind == SceneActorKind::Character && actor.reference.id == leader && actor.position.x >= 0 &&
           actor.position.y >= 0 && actor.position.x < scene.width * 32 && actor.position.y < scene.height * 32;
}

Json WorldSession::saveContentIdentity() const { return { { "bundle", resources.identity() } }; }

Json WorldSession::fieldState() const {
    Json roles = Json::object();
    for(const auto& entry : storyStage.roleVisibility)
        roles[entry.first] = entry.second == SceneActorVisibility::Visible  ? "visible"
                             : entry.second == SceneActorVisibility::Hidden ? "hidden"
                                                                            : "blink";
    Json result = { { "frame", frame },
                    { "map", mapId },
                    { "visual", visualId },
                    { "role_visibility", roles },
                    { "gold", gold },
                    { "visible_scene_objects", visibleSceneObjects },
                    { "buildings", buildings.encode() },
                    { "presented_party_roles", presentedPartyRoles },
                    { "remembered_formation", rememberedFormation } };
    result.update(progressValue(campaign.worldProgress()));
    return result;
}

Json WorldSession::checkpoint() const {
    if(!canSave()) throw std::runtime_error("只能在自由行走或世界菜单中保存");
    return { { "format", "tunshi.world" },
             { "version", worldSaveVersion },
             { "playthrough", playthroughValue },
             { "content", saveContentIdentity() },
             { "party", roster.encode() },
             { "scene", instances.encode() },
             { "inventory", inventory.snapshot() },
             { "field", fieldState() },
             { "campaign", Json{ { "version", 1 },
                                 { "state", campaign.checkpoint().variables },
                                 { "consumed", campaign.checkpoint().consumedTriggers } } },
             { "loot", lootProgress.encode() } };
}

void WorldSession::saveFile(const fs::path& file) const {
    if(!canSave()) throw SaveError(SaveFailure::Unavailable, file, "只能在自由行走或世界菜单中保存");
    writeCheckedJson(file, worldSaveEnvelope, resources.identity(), checkpoint());
}

void WorldSession::restoreCheckpoint(const Json& checkpoint) {
    json_checks::requiredFields(checkpoint, { "format", "party", "scene", "inventory", "field", "campaign", "loot" });
    if(checkpoint.at("format") != "tunshi.world") throw std::runtime_error("Unsupported world checkpoint format");
    if(!checkpoint.contains("version") || !checkpoint.at("version").is_number_integer() ||
       checkpoint.at("version") != worldSaveVersion)
        throw std::runtime_error("Unsupported world checkpoint version");
    playthroughValue =
        unsigned(checkpoint.contains("playthrough") ? json_checks::positive(checkpoint.at("playthrough"), 5) : 1);
    // The bundle label is provenance, not a save compatibility gate.
    if(checkpoint.contains("content")) {
        const auto& label = checkpoint.at("content");
        json_checks::requiredFields(label, { "bundle" });
        if(!label.at("bundle").is_string()) throw std::runtime_error("Invalid world content label");
    }
    roster.decode(checkpoint.at("party"));
    instances.decode(checkpoint.at("scene"));
    inventory.restore(checkpoint.at("inventory"));
    lootProgress.restore(checkpoint.at("loot"), inventory);
    for(const auto& actor : instances.snapshot().actors)
        if(actor.reference.kind == SceneActorKind::Character) roster.character(actor.reference.id);
    restoreField(checkpoint.at("field"));
    campaign.restore(campaignCheckpoint(checkpoint.at("campaign")));
    if(!canSave()) throw std::runtime_error("World checkpoint is not a stable field");
}

std::unique_ptr<WorldSession> WorldSession::fromCheckpoint(const Content& content, const Json& checkpoint) {
    auto world = std::make_unique<WorldSession>(content);
    world->restoreCheckpoint(checkpoint);
    world->render();
    return world;
}

std::unique_ptr<WorldSession> WorldSession::fromSave(const Content& content, const fs::path& file) {
    const auto state = readSaveState(file, worldSaveEnvelope);
    auto world = std::make_unique<WorldSession>(content);
    try {
        world->restoreCheckpoint(state);
    } catch(const ResourceError&) { throw; } catch(const Json::exception& error) {
        throw SaveError(SaveFailure::InvalidData, file, error.what());
    } catch(const std::runtime_error& error) { throw SaveError(SaveFailure::InvalidData, file, error.what()); }
    world->render();
    return world;
}

void WorldSession::restoreField(const Json& value) {
    json_checks::requiredFields(value, { "map", "visual" });
    const auto number = [&](const char* key, uint64_t high) { return bounded(value.at(key), high); };
    const auto optionalNumber = [&](const char* key, uint64_t high, uint64_t fallback) {
        return value.contains(key) ? bounded(value.at(key), high) : fallback;
    };
    mapId = uint16_t(number("map", std::numeric_limits<uint16_t>::max()));
    visualId = uint16_t(number("visual", std::numeric_limits<uint16_t>::max()));
    scene = loadScene(mapId, visualId, SceneLookup::SavedReference);
    const auto& authoredNpcs = story.npcActors(mapId);
    auto savedActors = instances.snapshot();
    auto& actors = savedActors.actors;
    const auto removed = std::remove_if(actors.begin(), actors.end(), [&](const SceneActor& actor) {
        return actor.source == SceneActorSource::Map &&
               std::none_of(authoredNpcs.begin(), authoredNpcs.end(),
                            [&](const NpcSceneActor& npc) { return npc.name == actor.name; });
    });
    if(removed != actors.end()) {
        // A removed map NPC can still be present in an older checkpoint. Keep
        // all surviving positions, including the movement of roaming NPCs.
        actors.erase(removed, actors.end());
        instances.restore(std::move(savedActors));
    }
    frame = uint32_t(optionalNumber("frame", 0xffffffff, 0));
    storyStage.roleVisibility.clear();
    if(value.contains("role_visibility")) {
        const auto& roles = value.at("role_visibility");
        if(!roles.is_object() || roles.size() > 65536) throw std::runtime_error("Invalid role visibility table");
        for(const auto& row : roles.items()) {
            const auto state = row.value().get<std::string>();
            if(state == "visible")
                storyStage.roleVisibility[row.key()] = SceneActorVisibility::Visible;
            else if(state == "hidden")
                storyStage.roleVisibility[row.key()] = SceneActorVisibility::Hidden;
            else if(state == "blink")
                storyStage.roleVisibility[row.key()] = SceneActorVisibility::Blink;
            else
                throw std::runtime_error("Invalid scene role visibility");
        }
    }
    visibleSceneObjects.clear();
    gold = optionalNumber("gold", std::numeric_limits<GoldBalance>::max(), 0);
    if(value.contains("visible_scene_objects")) {
        const auto& visible = value.at("visible_scene_objects");
        if(!visible.is_array()) throw std::runtime_error("Invalid saved scene objects");
        for(const auto& row : visible) {
            const auto name = row.get<std::string>();
            decorations.requireObject(name);
            if(buildings.catalog().replacesSceneObject(name)) continue;
            if(!visibleSceneObjects.insert(name).second) throw std::runtime_error("Duplicate saved scene object");
        }
    }
    presentedPartyRoles.clear();
    if(value.contains("presented_party_roles")) {
        const auto& presented = value.at("presented_party_roles");
        const auto& partyRoles = story.partyRoles();
        if(!presented.is_array() || presented.size() > partyRoles.size())
            throw std::runtime_error("Invalid party presentation");
        for(const auto& entry : presented) {
            const auto role = entry.get<std::string>();
            if(std::find(partyRoles.begin(), partyRoles.end(), role) == partyRoles.end() ||
               !presentedPartyRoles.insert(role).second)
                throw std::runtime_error("Unknown or duplicate presented party role");
        }
    } else {
        // A save without presentation facts presents every active party member.
        for(size_t seat = 0; seat < roster.formationCapacity(); ++seat)
            if(roster.snapshot().formation[seat]) presentedPartyRoles.insert(formationRole(seat));
    }
    if(value.contains("remembered_formation"))
        numbers(value.at("remembered_formation"), rememberedFormation, UINT32_MAX);
    else
        rememberedFormation.assign(roster.formationCapacity(), 0);
    for(const auto id : rememberedFormation)
        if(id) roster.character(id);
    if(value.contains("buildings"))
        buildings.restore(value.at("buildings"));
    else
        buildings.reset();
    awaitingBuildingTransition = false;
    campaign.restoreWorldProgress(worldProgressValue(value));
    terrain = planTerrain(scene, mapId, visualId, campaign);
    // Presentation is rebuilt from the restored map and story state, never read from the save.
    storyRuntime.reset();
    effects.reset();
    if(story.mapPalettePulse(mapId)) effects.setPaletteEnabled(true);
    lastMessage.clear();
    transitions = 0;
    currentMusic = MusicId(uint16_t(story.mapMusic(mapId)));
    const auto& tracks = resources.json("assets/audio/manifest.json").at("tracks");
    if(std::none_of(tracks.begin(), tracks.end(),
                    [&](const auto& track) { return track.at("command") == unsigned(*currentMusic); }))
        throw std::runtime_error("Unknown checkpoint music");
    walkSpeed = savedCameraSpeed = 2;
    freezeWalkAnimation = false;
    storyStage.disabledAnimationRoles.clear();
    textInk = 15;
    battleDisplay = 0;
    targetPalette = WorldView::palette(scene);
    livePalette = targetPalette;
    paletteCycleClock = {};
    screenOverlay = false;
    overlay.reset();
    field.reset();
    field.load(mapId);
    reaction = SceneReaction{};
    interactionCell = 0;
    const auto& player = leader();
    const auto leaderChar = roster.leaderId();
    if(!leaderChar || player.reference.kind != SceneActorKind::Character || player.reference.id != leaderChar ||
       player.position.x < 0 || player.position.y < 0 || player.position.x >= scene.width * 32 ||
       player.position.y >= scene.height * 32)
        throw std::runtime_error("Checkpoint leader outside map");
    const int maxX = std::max(0, int(scene.width) * 32 - 320), maxY = std::max(0, int(scene.height) * 32 - 224);
    camera = SceneCamera{};
    camera.reset(std::clamp(int(player.position.x) / 32 * 32 - 128, 0, maxX),
                 std::clamp(int(player.position.y) / 32 * 32 - 96, 0, maxY));
    audioRequests.push_back(*currentMusic);
}
}
