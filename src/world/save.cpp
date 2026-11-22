#include "tt/world/save_slots.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <limits>

namespace tt {
namespace {
using json_checks::bounded;
template<class Container> void numbers(const Json& values,Container& target,uint64_t high){
    if(!values.is_array()||values.size()!=target.size())throw std::runtime_error("World save array size mismatch");
    for(size_t i=0;i<target.size();++i)target[i]=static_cast<typename Container::value_type>(bounded(values.at(i),high));
}
int signedNumber(const Json& value,int low,int high){
    if(!value.is_number_integer()||value<low||value>high)throw std::runtime_error("World save signed value out of range");
    return value.get<int>();
}
bool boolean(const Json& value){
    if(!value.is_boolean())throw std::runtime_error("World save expected boolean");
    return value.get<bool>();
}
void sameFields(const Json& value,const Json& shape){
    std::set<std::string> names;
    for(const auto& row:shape.items())names.insert(row.key());
    json_checks::fields(value,names);
}
}

bool WorldSession::canSave() const {
    const auto kind=interaction().kind;
    const auto& sceneActors=instances.snapshot().actors;
    const bool temporary=std::any_of(sceneActors.begin(),sceneActors.end(),[](const SceneActor& actor){
        return actor.lifetime==SceneActorLifetime::Transient;
    });
    const bool menu=flow==Flow::Interaction&&kind==WorldInteractionKind::Menu;
    if((flow!=Flow::Field&&!menu)||!sceneIsStable()||nativeCastBase||temporary)return false;
    const auto name=instances.forRole(SceneActorSource::Party,formationRole(0));
    if(!name)return false;
    const auto& actor=instances.actor(*name);
    return actor.reference.kind==SceneActorKind::Character
        &&actor.reference.id==roster.snapshot().formation[0]
        &&actor.position.x>=0&&actor.position.y>=0
        &&actor.position.x<scene.width*32&&actor.position.y<scene.height*32;
}

Json WorldSession::saveContentIdentity() const {
    return {{"bundle",resources.identity()}};
}

Json WorldSession::fieldState() const {
    Json roles=Json::object();
    for(const auto& entry:roleVisibility)
        roles[entry.first]=entry.second==SceneActorVisibility::Visible?"visible":entry.second==SceneActorVisibility::Hidden?"hidden":"blink";
    Json result={{"frame",frame},{"map",mapId},{"visual",visualId},{"node",node},{"commands",commands},{"transitions",transitions},
        {"last_operation",lastOperation},{"last_event",lastEvent},{"last_message",lastMessage},{"current_music",currentMusic?Json(unsigned(*currentMusic)):Json(nullptr)},
        {"camera",camera.snapshot()},{"walk_speed",walkSpeed},
        {"freeze_walk_animation",freezeWalkAnimation},{"role_visibility",roles},
        {"disabled_animation_roles",disabledAnimationRoles},
        {"fade_parameters",{fadeMask,fadeRate}},{"fade_step",fadeStep},{"flash",flash.snapshot()},
        {"text_ink",textInk},{"selector",selector},{"gold",gold},{"battle_display",battleDisplay},
        {"visible_scene_objects",visibleSceneObjects},{"presented_party_roles",presentedPartyRoles},
        {"remembered_formation",rememberedFormation},
        {"palette",livePalette},{"target_palette",targetPalette},
        {"character_palette_shift",characterPaletteShift},{"screen_overlay",screenOverlay},
        {"field_state",field.snapshot()},{"field_wave",fieldWave.snapshot()},{"palette_pulse",palettePulse.snapshot()},
        {"falling_effect",falling.snapshot()},{"scene_sequence",sceneSequence.snapshot()},
        {"reaction",reaction.snapshot()},
        {"overlay",overlay?overlay->snapshot():Json(nullptr)},
        {"pending_event",pendingEvent?Json{{"node",pendingEvent->node},{"number",pendingEvent->number}}:Json(nullptr)},{"delay",delay},{"event_ready",eventReady},{"interaction_cell",interactionCell},
        {"pending_battle",pendingBattleFormation?Json(*pendingBattleFormation):Json(nullptr)}};
    result.update(campaign.encodeWorldProgress());
    return result;
}

Json WorldSession::checkpoint() const {
    if(!canSave())throw std::runtime_error("只能在自由行走或世界菜单中保存");
    auto field=fieldState();
    if(interaction().kind==WorldInteractionKind::Menu){
        auto pulse=palettePulse;pulse.resume();field["palette_pulse"]=pulse.snapshot();
    }
    return {{"format","tunshi.world"},{"version",worldSaveVersion},{"content",saveContentIdentity()},
        {"party",roster.encode()},{"scene",instances.encode()},{"inventory",inventory.snapshot()},
        {"field",std::move(field)},{"campaign",campaign.encode()},{"loot",lootProgress.encode()}};
}

void WorldSession::saveFile(const fs::path& file) const {
    if(!canSave())throw SaveError(SaveFailure::Unavailable,file,"只能在自由行走或世界菜单中保存");
    writeCheckedJson(file,worldSaveEnvelope,resources.identity(),checkpoint());
}

void WorldSession::restoreCheckpoint(const Json& checkpoint){
    json_checks::fields(checkpoint,{"format","version","content","party","scene","inventory","field","campaign","loot"});
    if(checkpoint.at("format")!="tunshi.world"||bounded(checkpoint.at("version"),worldSaveVersion)!=worldSaveVersion)
        throw std::runtime_error("Unsupported world checkpoint version");
    // The bundle label is provenance, not a save compatibility gate.
    json_checks::fields(checkpoint.at("content"),{"bundle"});
    if(!checkpoint.at("content").at("bundle").is_string())throw std::runtime_error("Invalid world content label");
    roster.decode(checkpoint.at("party"));
    instances.decode(checkpoint.at("scene"));
    inventory.restore(checkpoint.at("inventory"));
    lootProgress.restore(checkpoint.at("loot"),inventory);
    for(const auto& actor:instances.snapshot().actors)
        if(actor.reference.kind==SceneActorKind::Character)roster.character(actor.reference.id);
    restoreField(checkpoint.at("field"));
    campaign.restore(checkpoint.at("campaign"));
    if(!canSave())throw std::runtime_error("World checkpoint is not a stable field");
}

std::unique_ptr<WorldSession> WorldSession::fromCheckpoint(const Content& content,const Json& checkpoint){
    auto world=std::make_unique<WorldSession>(content);
    world->restoreCheckpoint(checkpoint);
    world->render();
    return world;
}

std::unique_ptr<WorldSession> WorldSession::fromSave(const Content& content,const fs::path& file){
    const auto state=readSaveState(file,worldSaveEnvelope);
    auto world=std::make_unique<WorldSession>(content);
    try{world->restoreCheckpoint(state);}
    catch(const ResourceError&){throw;}
    catch(const Json::exception& error){throw SaveError(SaveFailure::InvalidData,file,error.what());}
    catch(const std::runtime_error& error){throw SaveError(SaveFailure::InvalidData,file,error.what());}
    world->render();
    return world;
}

void WorldSession::restoreField(const Json& value){
    sameFields(value,fieldState());
    const auto number=[&](const char* key,uint64_t high){return bounded(value.at(key),high);};
    mapId=uint16_t(number("map",65535));visualId=uint16_t(number("visual",65535));
    scene=loadScene(mapId,visualId,SceneLookup::SavedReference);
    node=value.at("node").get<std::string>();
    if(!node.empty()&&!events.at("nodes").contains(node))throw std::runtime_error("Unknown checkpoint event node");
    frame=uint32_t(number("frame",0xffffffff));commands=uint32_t(number("commands",0xffffffff));
    transitions=unsigned(number("transitions",0xffffffff));
    lastOperation=value.at("last_operation").get<std::string>();
    if(lastOperation.size()>128)throw std::runtime_error("Invalid checkpoint operation");
    lastEvent=unsigned(number("last_event",65535));lastMessage=value.at("last_message").get<std::string>();
    if(lastMessage.size()>512)throw std::runtime_error("Invalid checkpoint dialogue name");
    const auto& music=value.at("current_music");
    currentMusic=readMusicId(music.is_null()?events.at("map_music").at(std::to_string(mapId)):music);
    const auto& tracks=resources.json("assets/audio/manifest.json").at("tracks");
    if(std::none_of(tracks.begin(),tracks.end(),[&](const auto& track){return track.at("command")==unsigned(*currentMusic);}))
        throw std::runtime_error("Unknown checkpoint music");
    camera.restore(value.at("camera"));savedCameraSpeed=uint8_t(camera.speed());
    walkSpeed=uint8_t(number("walk_speed",4));
    if(walkSpeed!=1&&walkSpeed!=2&&walkSpeed!=4)throw std::runtime_error("Invalid checkpoint walk speed");
    freezeWalkAnimation=boolean(value.at("freeze_walk_animation"));
    roleVisibility.clear();
    const auto& roles=value.at("role_visibility");
    if(!roles.is_object()||roles.size()>65536)throw std::runtime_error("Invalid role visibility table");
    for(const auto& row:roles.items()){
        const auto state=row.value().get<std::string>();
        if(state=="visible")roleVisibility[row.key()]=SceneActorVisibility::Visible;
        else if(state=="hidden")roleVisibility[row.key()]=SceneActorVisibility::Hidden;
        else if(state=="blink")roleVisibility[row.key()]=SceneActorVisibility::Blink;
        else throw std::runtime_error("Invalid scene role visibility");
    }
    const auto names=[&](const Json& rows,std::set<std::string>& target){
        if(!rows.is_array()||rows.size()>65536)throw std::runtime_error("Invalid animation role list");
        target.clear();
        for(const auto& row:rows){
            const auto role=row.get<std::string>();const auto& declared=events.at("roles");
            if(std::find(declared.begin(),declared.end(),Json(role))==declared.end()||!target.insert(role).second)
                throw std::runtime_error("Unknown or duplicate animation role");
        }
    };
    names(value.at("disabled_animation_roles"),disabledAnimationRoles);
    std::array<uint8_t,2> fade{};numbers(value.at("fade_parameters"),fade,255);
    fadeMask=fade[0];fadeRate=fade[1];fadeStep=uint8_t(number("fade_step",255));
    flash.restore(value.at("flash"));
    textInk=uint8_t(number("text_ink",15));selector=uint8_t(number("selector",255));
    gold=uint32_t(number("gold",0xffffffff));
    battleDisplay=unsigned(number("battle_display",1));
    const auto& visible=value.at("visible_scene_objects");
    if(!visible.is_array())throw std::runtime_error("Invalid saved scene objects");
    visibleSceneObjects.clear();
    for(const auto& row:visible){
        const auto name=row.get<std::string>();decorations.object(name);
        if(!visibleSceneObjects.insert(name).second)throw std::runtime_error("Duplicate saved scene object");
    }
    numbers(value.at("remembered_formation"),rememberedFormation,255);
    presentedPartyRoles.clear();
    const auto& presented=value.at("presented_party_roles");
    const auto& partyRoles=events.at("party_roles");
    if(!presented.is_array()||presented.size()>partyRoles.size())throw std::runtime_error("Invalid party presentation");
    for(const auto& entry:presented){
        const auto role=entry.get<std::string>();
        if(std::find(partyRoles.begin(),partyRoles.end(),entry)==partyRoles.end()||!presentedPartyRoles.insert(role).second)
            throw std::runtime_error("Unknown or duplicate presented party role");
    }
    for(const auto id:rememberedFormation)if(id)roster.character(id);
    campaign.restoreWorldProgress(value,mapProgress.at("flags"),npcDialogues.at("groups"),npcScenes.at("maps"));
    numbers(value.at("palette"),livePalette,65535);
    numbers(value.at("target_palette"),targetPalette,65535);
    terrain=planTerrain(scene,mapId,visualId,campaign);
    characterPaletteShift=signedNumber(value.at("character_palette_shift"),-7,7);
    screenOverlay=boolean(value.at("screen_overlay"));
    field.restore(value.at("field_state"),mapId);
    fieldWave.restore(value.at("field_wave"));
    palettePulse.restore(value.at("palette_pulse"));
    falling.restore(value.at("falling_effect"));
    sceneSequence.restore(value.at("scene_sequence"));
    reaction.restore(value.at("reaction"));
    const auto& savedOverlay=value.at("overlay");
    if(savedOverlay.is_null())overlay.reset();
    else overlay=SceneOverlay::fromSnapshot(savedOverlay,readAsset(overlayFile(overlayKind(savedOverlay.at("kind")))));
    delay=uint16_t(number("delay",65535));
    eventReady=boolean(value.at("event_ready"));
    interactionCell=uint16_t(number("interaction_cell",4095));
    const auto& pending=value.at("pending_event");
    pendingEvent.reset();
    if(!pending.is_null()){
        json_checks::fields(pending,{"node","number"});
        const auto target=pending.at("node").get<std::string>();
        const auto& nodes=events.at("nodes");
        if(!nodes.contains(target)||nodes.at(target).at("op")=="invalid"||nodes.at(target).at("op")=="unsupported")
            throw std::runtime_error("Checkpoint pending event has no executable root");
        pendingEvent=MapEventTarget{target,uint16_t(bounded(pending.at("number"),65535))};
    }
    const auto& battle=value.at("pending_battle");
    pendingBattleFormation.reset();
    if(!battle.is_null()){
        std::array<CharacterId,4> participants{};
        numbers(battle,participants,255);
        for(const auto id:participants)if(id)roster.character(id);
        pendingBattleFormation=participants;
    }
    const auto& player=leader();
    if(player.reference.kind!=SceneActorKind::Character||player.reference.id!=roster.snapshot().formation[0]
       ||player.position.x<0||player.position.y<0
       ||player.position.x>=scene.width*32||player.position.y>=scene.height*32)
        throw std::runtime_error("Checkpoint leader outside map");
    audioRequests.push_back(*currentMusic);
}
}
