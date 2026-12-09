#include "tt/scene/ensemble.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <map>

namespace tt {
namespace {
int coordinate(const Json& value){
    if(!value.is_number_integer()||value < -1048576||value>1048576)throw std::runtime_error("Scene coordinate outside supported range");
    return value.get<int>();
}
}
ScenePosition namedActorPosition(const Json& target,ScenePosition current){
    const std::set<std::string> allowed={"actor","position","pose","lifetime","reference"};
    if(!target.is_object())throw std::runtime_error("Invalid actor state target");
    for(const auto& field:target.items())if(!allowed.count(field.key()))throw std::runtime_error("Unknown actor state field: "+field.key());
    if(!target.contains("position")&&!target.contains("pose"))throw std::runtime_error("Actor state needs a position or pose");
    if(target.contains("position")){
        const auto& at=target.at("position");
        if(!at.is_array()||at.size()!=2)throw std::runtime_error("Actor state position needs two pixel coordinates");
        current.x=coordinate(at[0]);current.y=coordinate(at[1]);
    }
    if(target.contains("pose")) {
        current.setPose(uint8_t(json_checks::bounded(target.at("pose"), 16)));
        current.heading = ActorFacing::Keep;
    }
    return current;
}

const SceneActor& namedSceneActor(const SceneActors& actors,const Json& target){
    const auto& actor=actors.actor(target.at("actor").get<std::string>());
    if(target.contains("lifetime")){
        if(target.at("lifetime")!="layout")throw std::runtime_error("Unsupported existing scene actor lifetime");
        const auto& reference=target.at("reference");
        if(reference.at("kind")!="npc"||actor.source!=SceneActorSource::Story||actor.lifetime!=SceneActorLifetime::Layout||actor.reference.kind!=SceneActorKind::Npc||actor.reference.id!=reference.at("id"))throw std::runtime_error("Existing NPC target identity mismatch");
    }else if(actor.source!=SceneActorSource::Story||actor.lifetime!=SceneActorLifetime::Transient)throw std::runtime_error("Expected a transient scene actor");
    return actor;
}

SceneMotionOptions namedSceneMotionOptions(const Json& instruction){
    const auto space=instruction.at("space").get<std::string>();
    const auto speed=json_checks::bounded(instruction.at("speed"),4);
    if((space!="grid"&&space!="pixel")||(speed!=1&&speed!=2&&speed!=4))throw std::runtime_error("Invalid named movement mode/speed");
    SceneMotionOptions options;options.speed=uint8_t(speed);options.onlyTargetAnimation=true;
    if(!instruction.contains("animation"))return options;
    const auto& animation=instruction.at("animation");
    json_checks::fields(animation,{"freeze_grid","disabled","alternate"});
    if(!animation.at("freeze_grid").is_boolean())throw std::runtime_error("Invalid grid animation freeze");
    options.freezeGridAnimation=animation.at("freeze_grid").get<bool>();
    std::set<std::string> targets;
    for(const auto& target:instruction.at("targets"))targets.insert(target.at("actor").get<std::string>());
    const auto names=[&](const Json& values,std::set<std::string>& result){
        if(!values.is_array()||values.size()>65536)throw std::runtime_error("Invalid movement animation actors");
        for(const auto& value:values){
            const auto actor=value.get<std::string>();
            if(!targets.count(actor)||!result.insert(actor).second)throw std::runtime_error("Unknown or duplicate movement animation actor: "+actor);
        }
    };
    names(animation.at("disabled"),options.disabledAnimation);
    names(animation.at("alternate"),options.alternateAnimation);
    if((space=="pixel"&&options.freezeGridAnimation)||(space=="grid"&&(!options.disabledAnimation.empty()||!options.alternateAnimation.empty())))throw std::runtime_error("Animation option does not apply to movement space");
    return options;
}

SceneCastBackup placeSceneActors(SceneActors& actors,const Json& operations){
    if(!operations.is_array()||operations.empty()||operations.size()>65536)throw std::runtime_error("Invalid scene placement batch");
    auto candidate=actors;SceneCastBackup displaced;
    for(const auto& actor:actors.snapshot().actors)displaced.drawOrder.push_back(actor.name);
    std::set<std::string> names;std::set<unsigned> characters;
    for(const auto& action:operations){
        const std::set<std::string> required={"op","actor","reference","position"};
        auto expected=required;
        for(const char* field:{"role","layout","follows_party"})if(action.contains(field))expected.insert(field);
        json_checks::fields(action,expected);
        const auto name=action.at("actor").get<std::string>();
        if(action.at("op")!="place_actor"||!names.insert(name).second||candidate.contains(name))throw std::runtime_error("Invalid or duplicate scene placement: "+name);
        const auto& source=action.at("reference");json_checks::fields(source,{"kind","id"});
        const auto id=unsigned(json_checks::bounded(source.at("id"),0xffffffff));const auto kind=source.at("kind").get<std::string>();
        if(kind!="character"&&kind!="npc")throw std::runtime_error("Unknown scene actor reference kind");
        const auto reference=kind=="character"?SceneActorReference::character(id):SceneActorReference::npc(id);
        std::string inheritedRole;
        if(kind=="character"){
            if(!characters.insert(id).second)throw std::runtime_error("Duplicate character in scene placement batch");
            auto snapshot=candidate.snapshot();
            for(const auto& actor:snapshot.actors)if(actor.source==SceneActorSource::Story&&actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id){
                displaced.actors.push_back(actor);
                if(!actor.role.empty()){
                    if(!inheritedRole.empty())throw std::runtime_error("Character occupies multiple scene roles: "+name);
                    inheritedRole=actor.role;
                }
            }
            snapshot.actors.erase(std::remove_if(snapshot.actors.begin(),snapshot.actors.end(),[&](const auto& actor){return actor.source==SceneActorSource::Story&&actor.reference.kind==SceneActorKind::Character&&actor.reference.id==id;}),snapshot.actors.end());
            candidate.restore(std::move(snapshot));
        }
        const auto& at=action.at("position");
        if(!at.is_array()||at.size()!=3)throw std::runtime_error("Scene actor needs x, y and pose");
        ScenePosition placement;
        placement.x = coordinate(at[0]);
        placement.y = coordinate(at[1]);
        placement.setPose(uint8_t(json_checks::bounded(at[2], 16)));
        placement.heading = ActorFacing::Keep;
        SceneActor instance{ name, reference, std::move(placement), SceneActorLifetime::Transient,
                             SceneActorSource::Story };
        instance.role=action.contains("role")?action.at("role").get<std::string>():inheritedRole;
        if(action.contains("layout"))instance.layout=action.at("layout").get<std::string>();
        if(action.contains("follows_party")){
            if(!action.at("follows_party").is_boolean())throw std::runtime_error("Invalid scene following policy");
            instance.followsParty=action.at("follows_party").get<bool>();
        }
        candidate.place(std::move(instance));
    }
    actors.restore(candidate.snapshot());return displaced;
}
void restoreSceneCast(SceneActors& actors,const SceneCastBackup& backup,const std::set<std::string>& cast){
    auto candidate=actors;
    for(const auto& name:cast)if(candidate.contains(name))candidate.erase(name);
    for(const auto& actor:backup.actors){
        if(candidate.contains(actor.name))throw std::runtime_error("Displaced actor name was reused: "+actor.name);
        candidate.place(actor);
    }
    std::map<std::string,size_t> ranks;
    for(const auto& name:backup.drawOrder)if(!ranks.emplace(name,ranks.size()).second)throw std::runtime_error("Duplicate cast drawing order");
    auto restored=candidate.snapshot();
    const auto rank=[&](const SceneActor& actor){const auto found=ranks.find(actor.name);return found==ranks.end()?ranks.size():found->second;};
    std::stable_sort(restored.actors.begin(),restored.actors.end(),[&](const SceneActor& a,const SceneActor& b){return rank(a)<rank(b);});
    candidate.restore(std::move(restored));actors=std::move(candidate);
}
}
