#include "tt/world/session.hpp"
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
    if(viewingWorldMap())return false;
    const auto kind=interaction().kind;
    const auto& sceneActors=instances.snapshot().actors;
    const bool temporary=std::any_of(sceneActors.begin(),sceneActors.end(),[](const SceneActor& actor){
        return actor.lifetime==SceneActorLifetime::Transient;
    });
    const bool stable=(kind==WorldInteractionKind::None||kind==WorldInteractionKind::Menu)
        &&!preparedScene&&!nativeCastBase&&!temporary&&!pendingMotion&&!motion.busy()
        &&!gameOver&&!inBattle&&!narration.active&&!credits.active&&!completed&&error.empty()
        &&!dialogue.active&&!reaction.active()&&!eventRunning&&!camera.busy()
        &&!fadeMode&&!scriptWalking&&!authoredScriptWalk;
    if(!stable)return false;
    try{
        const auto& actor=leader();
        if(actor.reference.kind!=SceneActorKind::Character
           ||actor.reference.id!=roster.snapshot().formation[0]
           ||actor.position.x<0||actor.position.y<0
           ||actor.position.x>=scene.width*32||actor.position.y>=scene.height*32)return false;
    }catch(const std::exception&){return false;}
    return true;
}

Json WorldSession::saveContentIdentity() const {
    return {{"bundle",resources.identity()}};
}

Json WorldSession::fieldState() const {
    Json visibility=Json::object();
    for(const auto& entry:npcVisibility)visibility[std::to_string(entry.first)]=entry.second;
    Json roles=Json::object();
    for(const auto& entry:roleVisibility)
        roles[entry.first]=entry.second==SceneActorVisibility::Visible?"visible":entry.second==SceneActorVisibility::Hidden?"hidden":"blink";
    return {{"frame",frame},{"map",mapId},{"visual",visualId},{"node",node},{"commands",commands},{"transitions",transitions},
        {"last_operation",lastOperation},{"last_event",lastEvent},{"last_message",lastMessage},{"last_audio",lastAudio},{"current_music",currentMusic},
        {"camera",camera.snapshot()},{"walk_speed",walkSpeed},
        {"freeze_walk_animation",freezeWalkAnimation},{"role_visibility",roles},
        {"disabled_animation_roles",disabledAnimationRoles},
        {"fade_parameters",{fadeMask,fadeRate}},{"fade_step",fadeStep},{"flash",flash.snapshot()},
        {"text_ink",textInk},{"selector",selector},{"gold",gold},{"battle_display",battleDisplay},
        {"visible_scene_objects",visibleSceneObjects},{"presented_party_roles",presentedPartyRoles},
        {"remembered_formation",rememberedFormation},
        {"progress_flags",progressFlags},{"conversation_stages",conversationStages},{"npc_visibility",visibility},
        {"palette",livePalette},{"target_palette",targetPalette},
        {"character_palette_shift",characterPaletteShift},{"screen_overlay",screenOverlay},
        {"field_state",field.snapshot()},{"field_wave",fieldWave.snapshot()},{"palette_pulse",palettePulse.snapshot()},
        {"falling_effect",falling.snapshot()},{"scene_sequence",sceneSequence.snapshot()},
        {"reaction",reaction.snapshot()},
        {"overlay",overlay?overlay->snapshot():Json(nullptr)},
        {"pending_event",pendingEvent},{"delay",delay},{"event_ready",eventReady},{"interaction_cell",interactionCell},
        {"pending_battle",pendingBattleFormation?Json(*pendingBattleFormation):Json(nullptr)}};
}

Json WorldSession::checkpoint() const {
    if(!canSave())throw std::runtime_error("只能在自由行走或世界菜单中保存");
    auto field=fieldState();
    if(interaction().kind==WorldInteractionKind::Menu){
        auto pulse=palettePulse;pulse.resume();field["palette_pulse"]=pulse.snapshot();
    }
    return {{"format","tunshi.world"},{"version",7},{"content",saveContentIdentity()},
        {"party",roster.encode()},{"scene",instances.encode()},{"inventory",inventory.snapshot()},
        {"field",std::move(field)},{"campaign",campaign.encode()},{"loot",lootProgress.encode()}};
}

void WorldSession::saveFile(const fs::path& file) const {
    writeCheckedJson(file,"tunshi-world-v7",resources.identity(),checkpoint());
}

std::unique_ptr<WorldSession> WorldSession::fromCheckpoint(const Content& content,const Json& checkpoint){
    json_checks::fields(checkpoint,{"format","version","content","party","scene","inventory","field","campaign","loot"});
    if(checkpoint.at("format")!="tunshi.world"||bounded(checkpoint.at("version"),7)!=7)
        throw std::runtime_error("Unsupported world checkpoint version");
    auto world=std::make_unique<WorldSession>(content);
    // The bundle label is provenance, not a save compatibility gate.
    json_checks::fields(checkpoint.at("content"),{"bundle"});
    if(!checkpoint.at("content").at("bundle").is_string())throw std::runtime_error("Invalid world content label");
    world->roster.decode(checkpoint.at("party"));
    world->instances.decode(checkpoint.at("scene"));
    world->inventory.restore(checkpoint.at("inventory"));
    world->lootProgress.restore(checkpoint.at("loot"),world->inventory);
    for(const auto& actor:world->instances.snapshot().actors)
        if(actor.reference.kind==SceneActorKind::Character)world->roster.character(actor.reference.id);
    world->restoreField(checkpoint.at("field"));
    world->campaign.restore(checkpoint.at("campaign"));
    if(!world->canSave())throw std::runtime_error("World checkpoint is not a stable field");
    world->render();
    return world;
}

std::unique_ptr<WorldSession> WorldSession::fromSave(const Content& content,const fs::path& file){
    const auto envelope=readSaveEnvelope(file);
    const auto format=envelope.at("format").get<std::string>();
    if(format=="tunshi-world-v7")
        return fromCheckpoint(content,checkedSaveState(envelope,format));
    throw std::runtime_error("Unsupported world save format");
}

void WorldSession::restoreField(const Json& value){
    sameFields(value,fieldState());
    const auto number=[&](const char* key,uint64_t high){return bounded(value.at(key),high);};
    mapId=uint16_t(number("map",65535));visualId=uint16_t(number("visual",65535));scene=loadScene(mapId,visualId);
    node=value.at("node").get<std::string>();
    if(!node.empty()&&!events.at("nodes").contains(node))throw std::runtime_error("Unknown checkpoint event node");
    frame=uint32_t(number("frame",0xffffffff));commands=uint32_t(number("commands",0xffffffff));
    transitions=unsigned(number("transitions",0xffffffff));
    lastOperation=value.at("last_operation").get<std::string>();
    if(lastOperation.size()>128)throw std::runtime_error("Invalid checkpoint operation");
    lastEvent=unsigned(number("last_event",65535));lastMessage=value.at("last_message").get<std::string>();
    lastAudio=unsigned(number("last_audio",65535));
    if(lastMessage.size()>512)throw std::runtime_error("Invalid checkpoint dialogue name");
    currentMusic=signedNumber(value.at("current_music"),-1,19);
    if(currentMusic>15&&currentMusic!=19)throw std::runtime_error("Invalid checkpoint music");
    if(currentMusic<0)currentMusic=events.at("map_music").at(std::to_string(mapId));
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
    progressFlags.clear();
    const auto& savedFlags=value.at("progress_flags");
    const auto& declaredFlags=mapProgress.at("flags");
    if(!savedFlags.is_array()||savedFlags.size()>declaredFlags.size())
        throw std::runtime_error("Invalid world progress flags");
    for(const auto& entry:savedFlags){
        const auto flag=entry.get<std::string>();
        if(std::find(declaredFlags.begin(),declaredFlags.end(),Json(flag))==declaredFlags.end()
           ||!progressFlags.insert(flag).second)
            throw std::runtime_error("Unknown or duplicate world progress flag");
    }
    conversationStages.clear();
    const auto& stages=value.at("conversation_stages");
    if(!stages.is_object()||stages.size()>npcDialogues.at("groups").size())
        throw std::runtime_error("Invalid NPC dialogue state");
    for(const auto& row:stages.items()){
        const auto stage=row.value().get<std::string>();
        if(!npcDialogues.at("groups").contains(row.key())
           ||!npcDialogues.at("groups").at(row.key()).at("profiles").contains(stage))
            throw std::runtime_error("Unknown NPC dialogue stage");
        conversationStages[row.key()]=stage;
    }
    npcVisibility.clear();
    const auto& visibility=value.at("npc_visibility");
    if(!visibility.is_object()||visibility.size()>npcScenes.at("maps").size())
        throw std::runtime_error("Invalid NPC visibility table");
    for(const auto& row:visibility.items()){
        size_t used=0;const auto id=std::stoul(row.key(),&used);
        if(used!=row.key().size()||id>65535||std::to_string(id)!=row.key()||!npcScenes.at("maps").contains(row.key()))
            throw std::runtime_error("Unknown NPC visibility map");
        std::set<std::string> declared,shown;
        for(const auto& actor:npcScenes.at("maps").at(row.key()).at("actors"))
            declared.insert(actor.at("name").get<std::string>());
        if(!row.value().is_array())throw std::runtime_error("Invalid NPC visibility list");
        for(const auto& name:row.value()){
            const auto actor=name.get<std::string>();
            if(!declared.count(actor)||!shown.insert(actor).second)throw std::runtime_error("Invalid visible NPC actor");
        }
        npcVisibility[unsigned(id)]=std::move(shown);
    }
    numbers(value.at("palette"),livePalette,65535);
    numbers(value.at("target_palette"),targetPalette,65535);
    std::fill(attributes.begin(),attributes.end(),0);
    std::copy(scene.attributes.begin(),scene.attributes.end(),attributes.begin());
    applyProgressTo(attributes,mapId,progressFlags);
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
    pendingEvent=uint16_t(number("pending_event",65535));delay=uint16_t(number("delay",65535));
    eventReady=boolean(value.at("event_ready"));
    interactionCell=uint16_t(number("interaction_cell",4095));
    if(pendingEvent){
        const auto& entries=events.at("entries");
        const auto region=std::to_string(mapId/256),trigger=std::to_string(pendingEvent);
        if(!entries.contains(region)||!entries.at(region).contains(trigger))
            throw std::runtime_error("Checkpoint pending event has no declared entrance");
        const auto& root=entries.at(region).at(trigger).get_ref<const std::string&>();
        const auto& operation=events.at("nodes").at(root).at("op");
        if(operation=="invalid"||operation=="unsupported")
            throw std::runtime_error("Checkpoint pending event has no executable root");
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
    if(currentMusic>=0)audioRequests.push_back(uint16_t(currentMusic));
}
}
