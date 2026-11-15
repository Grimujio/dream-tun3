#include "tt/world/session.hpp"
#include "tt/scene/ensemble.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
// Executes one shared action. The scheduler owns branches, node advancement,
// story patches, command counts and the per-frame instruction budget.
bool WorldSession::executeEventAction(const Json& ins,unsigned value,std::string& next) {
    const auto op=ins.at("op").get<std::string>();
    if(op=="wait"){delay=uint16_t(value);eventReady=false;}
    else if(op=="battle"){if(ins.contains("participants"))prepareEventBattle(ins.at("participants"));battleOutcomes=ins.value("outcomes",Json::object());beginBattle(uint16_t(value));}
    else if(op=="message")beginMessage(ins.at("dialogue"),ins.value("choice",false));
    else if(op=="dialogue")startDialogue(ins.at("profile"),true);
    else if(op=="set_variable")campaign.set(ins.at("key"),value);
    else if(op=="increment_variable")campaign.increment(ins.at("key"),value);
    else if(op=="grant_item")next=ins.at(inventory.add(value)?"success":"failure");
    else if(op=="reward")interactions.openTreasure(value,ins.at("from_backup").get<bool>(),false);
    else if(op=="cast_actors")stageNativeCast(ins.at("operations"));
    else if(op=="move_actors")beginNamedMovement(ins);
    else if(op=="actor_reaction")beginNamedReaction(ins);
    else if(op=="actor_state")applyNamedActorState(ins);
    else if(op=="release_cast")restoreNativeCast();
    else if(op=="release_actors")releaseNamedActors(ins);
    else if(op=="recruit_character")recruitForEvent(value,ins.value("inherit_leader",false));
    else if(op=="set_formation")setEventFormation(ins.at("members"));
    else if(op=="assemble_formation")assembleEventFormation(ins.at("members"),ins.at("retain"));
    else if(op=="remember_formation")rememberEventFormation();
    else if(op=="restore_formation")restoreEventFormation();
    else if(op=="full_screen_message"){
        auto definitions=resources.json("original_narration.json");
        if(definitions.at("schema")!=1)throw std::runtime_error("Unsupported narration schema");
        narration.begin(definitions.at("messages").at(std::to_string(value)));lastMessage="narration/"+std::to_string(value);eventReady=false;
    }
    else if(op=="credits"){credits.begin();eventReady=false;}
    else if(op=="ending_card"){clearSceneTransients();restoreRetainedParty();credits.beginEnding();completed=true;eventReady=false;}
    else if(op=="treasure"||op=="select_party_tactic"){
        interactions.openTreasure(value,op=="select_party_tactic");
    }
    else if(op=="shop"){
        if(value>=inventory.definitions.at("catalogs").size())throw std::runtime_error("Unknown shop catalog");
        interactions.openShop(value);
    }
    else if(op=="restore_health"||op=="inn_restore"){
        // ROM 004D38 subtracts a word fee from the full long balance.
        if(op=="inn_restore")gold-=uint16_t(value);
        auto candidate=roster.snapshot();for(auto& entry:candidate.records){auto& character=entry.second;character.hp=character.maxHp;character.mp=character.maxMp;}roster.restore(std::move(candidate));
    }
    else if(op=="set_walk_speed")walkSpeed=uint8_t(value);
    else if(op=="walk_to"||op=="walk_leader")beginScriptedWalk(ins);
    else if(op=="pan_camera"){
        const auto policy=ins.at("policy").get<std::string>();
        if(policy!="start"&&policy!="retarget")throw std::runtime_error("Unknown camera pan policy");
        if(scriptWalking||(policy=="start"&&camera.busy()))throw std::runtime_error("Cannot replace an active camera operation");
        const bool asynchronous=ins.at("asynchronous").get<bool>();
        camera.panTo(ins.at("x"),ins.at("y"),ins.at("speed"),asynchronous);
        if(!asynchronous)eventReady=false;
    }
    else if(op=="await_camera"){if(camera.awaitPan())eventReady=false;}
    else if(op=="fade_out"||op=="fade_in"||op=="fade_white"||op=="fade_from_white"){if(op=="fade_out")palettePulse.suspend();fadeMode=op=="fade_out"?1:op=="fade_in"?2:op=="fade_white"?3:4;fadeStep=0;eventReady=false;}
    else if(op=="flash")flash.begin();
    else if(op=="field_wave")fieldWave.setMode(ins.at("mode").get<std::string>());
    else if(op=="palette_pulse")palettePulse.setEnabled(ins.at("enabled").get<bool>());
    else if(op=="toggle_palette_pulse")palettePulse.toggle();
    else if(op=="screen_overlay"||op=="toggle_screen_overlay"){
        const bool enabled=op=="toggle_screen_overlay"?!screenOverlay:ins.at("enabled").get<bool>();
        if(enabled)decorations.requireFrames(mapId,0x3f,0x42);
        screenOverlay=enabled;
    }
    else if(op=="scene_object"||op=="toggle_scene_object"){
        const auto name=ins.at("object").get<std::string>();
        decorations.object(name);
        const bool visible=op=="toggle_scene_object"?!visibleSceneObjects.count(name):ins.at("visible").get<bool>();
        if(visible)visibleSceneObjects.insert(name);else visibleSceneObjects.erase(name);
    }
    else if(op=="scene_overlay"){
        const auto kind=ins.at("kind").get<std::string>();
        if(kind=="none")overlay.reset();else beginSceneOverlay(overlayKind(kind));
    }
    else if(op=="scene_sequence"){
        auto candidate=sceneSequence;
        candidate.configure(ins.at("enabled").get<bool>(),ins.at("phase").get<unsigned>());
        if(candidate.enabled)decorations.requireFrames(mapId,0x4c,0x54);
        sceneSequence=std::move(candidate);
    }
    else if(op=="falling_effect"){
        decorations.requireFrames(mapId,0x5d,0x61);
        falling.begin(events.at("falling_effect_delays"));
    }
    else if(op=="fade_settings"){fadeMask=ins.at("mask");fadeRate=ins.at("rate");}
    else if(op=="music"||op=="sound")requestAudio(value);
    else if(op=="request_map_music")requestAudio(events.at("map_music").at(std::to_string(mapId)));
    else if(op=="prepare_scene"){
        if(preparedScene)throw std::runtime_error("Uncommitted original scene");
        const auto destination=ins.at("map").get<unsigned>();
        const auto visual=ins.at("visual").get<unsigned>();
        if(screenOverlay)decorations.requireFrames(destination,0x3f,0x42);
        if(sceneSequence.enabled)decorations.requireFrames(destination,0x4c,0x54);
        if(falling.active)decorations.requireFrames(destination,0x5d,0x61);
        auto candidate=loadScene(destination,visual);
        preparedScene=PreparedScene{destination,visual,std::move(candidate)};
    }
    else if(op=="commit_scene"){
        const auto destination=preparedScene?preparedScene->map:mapId;
        const auto visual=preparedScene?preparedScene->visual:visualId;
        auto candidate=preparedScene?preparedScene->scene:loadScene(destination,visual);
        auto actors=instances;auto nextCamera=camera;
        if(preparedScene){
            if(motion.busy()||pendingMotion||scriptWalking)throw std::runtime_error("Cannot commit a scene during movement");
            if(nativeCastBase)restoreSceneCast(actors,*nativeCastBase,nativeCastNames);
            actors.clearTransients();applyMetadata(candidate,actors,nextCamera);
        }
        auto npcs=planNpcLayout(destination,actors);
        // Keep the unused workspace tail, as the original transition did.
        auto terrain=attributes;std::copy(candidate.attributes.begin(),candidate.attributes.end(),terrain.begin());applyProgressTo(terrain,destination,progressFlags);
        auto nextField=field;nextField.load(destination);
        const auto palette=WorldView::palette(candidate);
        // All fallible resource/planning work precedes publication. A rejected
        // commit retains the prepared scene so a corrected resource can retry.
        if(preparedScene){nativeCastBase.reset();nativeCastNames.clear();}
        scene=std::move(candidate);preparedScene.reset();instances=std::move(npcs);camera=std::move(nextCamera);
        mapId=uint16_t(destination);visualId=uint16_t(visual);
        attributes=std::move(terrain);field=std::move(nextField);targetPalette=palette;
        std::fill(livePalette.begin(),livePalette.begin()+32,0);overlay.reset();++transitions;
    }
    else return false;
    return true;
}
}
