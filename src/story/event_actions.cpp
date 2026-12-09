#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/scene/ensemble.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
// Executes one shared action. The scheduler owns branches, node advancement,
// story patches, command counts and the per-frame instruction budget.
bool WorldSession::executeEventAction(const Json& ins, unsigned value, std::string& next) {
    const auto op = ins.at("op").get<std::string>();
    if(op == "wait") {
        delay = uint16_t(value);
        eventReady = false;
    } else if(op == "battle") {
        const auto source = ins.value("party_source", std::string("party"));
        if(source != "party" && source != "backup") throw std::runtime_error("Invalid battle party source");
        beginBattle(uint16_t(value), source == "backup" ? BattlePartySource::Backup : BattlePartySource::Party);
        battleOutcomes = ins.value("outcomes", Json::object());
    } else if(op == "message")
        beginMessage(ins.at("dialogue"), ins.value("choice", false));
    else if(op == "set_variable")
        campaign.setVariable(ins.at("key"), value);
    else if(op == "increment_variable")
        campaign.incrementVariable(ins.at("key"), value);
    else if(op == "grant_item")
        next = ins.at(inventory.add(value) ? "success" : "failure");
    else if(op == "reward")
        presentReward(decodeReward(ins.at("reward")), ins.at("from_backup").get<bool>(), false);
    else if(op == "cast_actors")
        stageNativeCast(ins.at("operations"));
    else if(op == "move_actors")
        beginNamedMovement(ins);
    else if(op == "actor_reaction")
        beginNamedReaction(ins);
    else if(op == "actor_state")
        applyNamedActorState(ins);
    else if(op == "release_cast")
        restoreNativeCast();
    else if(op == "release_actors")
        releaseNamedActors(ins);
    else if(op == "recruit_character")
        recruitForEvent(value, ins.value("inherit_leader", false));
    else if(op == "set_formation")
        setEventFormation(ins.at("members"));
    else if(op == "assemble_formation")
        assembleEventFormation(ins.at("members"), ins.at("retain"));
    else if(op == "remember_formation")
        rememberFormation();
    else if(op == "restore_formation")
        restoreFormation();
    else if(op == "full_screen_message") {
        auto definitions = resources.json("original_narration.json");
        if(definitions.at("schema") != 1) throw std::runtime_error("Unsupported narration schema");
        narration.begin(definitions.at("messages").at(std::to_string(value)));
        lastMessage = "narration/" + std::to_string(value);
        flow = Flow::Narration;
        eventReady = false;
    } else if(op == "credits") {
        credits.begin();
        flow = Flow::Credits;
        eventReady = false;
    } else if(op == "ending_card") {
        clearStoryActors();
        restoreRetainedParty();
        credits.beginEnding();
        flow = Flow::Ending;
        eventReady = false;
    } else if(op == "treasure" || op == "select_party_tactic") {
        presentReward(decodeReward(ins.at("reward")), op == "select_party_tactic");
    } else if(op == "shop")
        openMerchant(ins.at("shop").get_ref<const std::string&>());
    else if(op == "restore_health" || op == "inn_restore") {
        if(!restorePartyHealth(op == "inn_restore" ? value : 0)) requestAudio(SoundId::Rejected);
    } else if(op == "set_walk_speed")
        walkSpeed = uint8_t(value);
    else if(op == "walk_leader")
        beginScriptedWalk(ins);
    else if(op == "pan_camera") {
        const auto policy = ins.at("policy").get<std::string>();
        if(policy != "start" && policy != "retarget") throw std::runtime_error("Unknown camera pan policy");
        if(scriptedWalk || (policy == "start" && camera.busy()))
            throw std::runtime_error("Cannot replace an active camera operation");
        const bool asynchronous = ins.at("asynchronous").get<bool>();
        camera.panTo(ins.at("x"), ins.at("y"), ins.at("speed"), asynchronous);
        if(!asynchronous) eventReady = false;
    } else if(op == "await_camera") {
        if(camera.awaitPan()) eventReady = false;
    } else if(op == "fade_out" || op == "fade_in" || op == "fade_white" || op == "fade_from_white") {
        if(op == "fade_out") palettePulse.suspend();
        fadeMode = op == "fade_out" ? 1 : op == "fade_in" ? 2 : op == "fade_white" ? 3 : 4;
        fadeStep = 0;
        eventReady = false;
    } else if(op == "flash")
        flash.begin();
    else if(op == "field_wave")
        fieldWave.setMode(ins.at("mode").get<std::string>());
    else if(op == "palette_pulse")
        palettePulse.setEnabled(ins.at("enabled").get<bool>());
    else if(op == "toggle_palette_pulse")
        palettePulse.toggle();
    else if(op == "screen_overlay" || op == "toggle_screen_overlay") {
        const bool enabled = op == "toggle_screen_overlay" ? !screenOverlay : ins.at("enabled").get<bool>();
        if(enabled) decorations.requireFrames(mapId, 0x3f, 0x42);
        screenOverlay = enabled;
    } else if(op == "scene_object" || op == "toggle_scene_object") {
        const auto name = ins.at("object").get<std::string>();
        if(buildings.catalog().replacesSceneObject(name))
            throw std::runtime_error("Scene object is managed by a building: " + name);
        decorations.object(name);
        const bool visible =
            op == "toggle_scene_object" ? !visibleSceneObjects.count(name) : ins.at("visible").get<bool>();
        if(visible)
            visibleSceneObjects.insert(name);
        else
            visibleSceneObjects.erase(name);
    } else if(op == "scene_overlay") {
        const auto kind = ins.at("kind").get<std::string>();
        if(kind == "none")
            overlay.reset();
        else
            beginSceneOverlay(overlayKind(kind));
    } else if(op == "scene_sequence") {
        auto candidate = sceneSequence;
        candidate.configure(ins.at("enabled").get<bool>(), ins.at("phase").get<unsigned>());
        if(candidate.enabled) decorations.requireFrames(mapId, 0x4c, 0x54);
        sceneSequence = std::move(candidate);
    } else if(op == "falling_effect") {
        decorations.requireFrames(mapId, 0x5d, 0x61);
        falling.begin(events.at("falling_effect_delays"));
    } else if(op == "fade_settings") {
        fadeMask = ins.at("mask");
        fadeRate = ins.at("rate");
    } else if(op == "music")
        requestAudio(readMusicId(ins.at("value")));
    else if(op == "sound")
        requestAudio(readSoundId(ins.at("value")));
    else if(op == "request_map_music")
        requestAudio(readMusicId(events.at("map_music").at(std::to_string(mapId))));
    else if(op == "prepare_scene") {
        if(preparedScene) throw std::runtime_error("Uncommitted original scene");
        const auto destination = ins.at("map").get<unsigned>();
        const auto visual = ins.at("visual").get<unsigned>();
        if(screenOverlay) decorations.requireFrames(destination, 0x3f, 0x42);
        if(sceneSequence.enabled) decorations.requireFrames(destination, 0x4c, 0x54);
        if(falling.active) decorations.requireFrames(destination, 0x5d, 0x61);
        auto candidate = loadScene(destination, visual);
        preparedScene = PreparedScene{ destination, visual, std::move(candidate) };
    } else if(op == "commit_scene") {
        const auto destination = preparedScene ? preparedScene->map : mapId;
        const auto visual = preparedScene ? preparedScene->visual : visualId;
        auto candidate = preparedScene ? preparedScene->scene : loadScene(destination, visual);
        auto actors = instances;
        auto nextCamera = camera;
        if(preparedScene) {
            if(motion.busy() || pendingMotion || scriptedWalk)
                throw std::runtime_error("Cannot commit a scene during movement");
            removeStoryCast(actors);
            applyMetadata(candidate, actors, nextCamera);
        }
        auto npcs = planNpcLayout(destination, actors);
        // Keep the unused workspace tail, as the original transition did.
        auto nextTerrain = planTerrain(candidate, destination, visual, campaign, true);
        auto nextField = field;
        nextField.load(destination);
        const auto palette = WorldView::palette(candidate);
        // All fallible resource/planning work precedes publication. A rejected
        // commit retains the prepared scene so a corrected resource can retry.
        if(preparedScene) finishStoryCast();
        scene = std::move(candidate);
        preparedScene.reset();
        instances = std::move(npcs);
        camera = std::move(nextCamera);
        mapId = uint16_t(destination);
        visualId = uint16_t(visual);
        terrain = std::move(nextTerrain);
        field = std::move(nextField);
        targetPalette = palette;
        std::fill(livePalette.begin(), livePalette.begin() + 32, 0);
        overlay.reset();
        ++transitions;
    } else
        return false;
    return true;
}
}
