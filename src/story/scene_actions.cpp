#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
bool WorldSession::executeSceneAction(const Json& instruction,bool& immediate){
    const auto op=instruction.at("op").get<std::string>();
    if(op=="stage_roles"){
        auto candidate=instances;
        auto presented=presentedPartyRoles;
        std::set<std::string> declared;
        for(const auto& row:instruction.at("actors")){
            const auto role=row.at("actor").get<std::string>();
            const auto& partyRoles=events.at("party_roles");
            if(std::find(partyRoles.begin(),partyRoles.end(),Json(role))!=partyRoles.end())presented.insert(role);
            if(!declared.insert(role).second)throw std::runtime_error("Duplicate staged role: "+role);
            if(role==formationRole(0))castStandsForParty=true;
            const auto& typed=row.at("reference");
            const auto id=unsigned(json_checks::bounded(typed.at("id"),0xffffffff));
            const auto kind=typed.at("kind").get<std::string>();
            SceneActorReference reference;
            if(kind=="character")reference=SceneActorReference::character(id);
            else if(kind=="npc")reference=SceneActorReference::npc(id);
            else throw std::runtime_error("Unknown staged actor reference");
            const auto& at=row.at("position");
            if(!at.is_array()||at.size()!=3)throw std::runtime_error("Invalid staged actor position");
            ScenePosition position;
            position.x=at[0].get<int>();position.y=at[1].get<int>();
            position.setPose(uint8_t(json_checks::bounded(at[2], 16)));
            position.heading = ActorFacing::Keep;
            position.conversation=row.at("conversation").get<std::string>();
            SceneActor actor{"role/"+role,reference,std::move(position),SceneActorLifetime::Layout,SceneActorSource::Story};
            actor.role=role;
            actor.visibility=visibilityForRole(role);
            const auto& following=events.at("following_roles");
            actor.followsParty=std::find(following.begin(),following.end(),Json(role))!=following.end();
            const auto& layouts=events.at("role_layouts");
            if(layouts.contains(role))actor.layout=layouts.at(role).get<std::string>();
            if(const auto prior=candidate.forRole(SceneActorSource::Story,role))candidate.erase(*prior);
            candidate.place(std::move(actor));
        }
        instances=std::move(candidate);
        for(const auto& name:declared)storyActorNames.insert("role/"+name);
        presentedPartyRoles=std::move(presented);
    }
    else if(op=="move_roles")queueRoleMovement(instruction);
    else if(op=="step_actor")queueRoleStep(instruction);
    else if(op=="count_progress"){
        const auto& flags=instruction.at("flags");
        if(!flags.is_array()||flags.empty()||flags.size()>255)throw std::runtime_error("Invalid counted progress flags");
        std::set<std::string> unique;unsigned count=0;
        for(const auto& value:flags){
            const auto flag=value.get<std::string>();const auto& declared=mapProgress.at("flags");
            if(std::find(declared.begin(),declared.end(),Json(flag))==declared.end()||!unique.insert(flag).second)
                throw std::runtime_error("Unknown or duplicate counted progress flag");
            count+=unsigned(campaign.mapFlag(flag));
        }
        const auto sound=readSoundId(instruction.at("sound"));
        selector=uint8_t(count);requestAudio(sound);
    }
    else if(op=="set_pose"||op=="position_actor"){
        const auto role=instruction.at("actor").get<std::string>();
        if(const auto name=actorForScriptRole(role)){
            auto position=instances.actor(*name).position;
            if(op=="set_pose"){
                position.setPose(uint8_t(json_checks::bounded(instruction.at("pose"), 16)));
                position.heading = ActorFacing::Keep;
            }else{
                position.x=instruction.at("x").get<int>();
                position.y=instruction.at("y").get<int>();
            }
            instances.setPosition(*name,std::move(position));
        }
    }
    else if(op=="remove_actor"){
        const auto role=instruction.at("actor").get<std::string>();
        if(const auto name=actorForScriptRole(role)){
            const auto source=instances.actor(*name).source;
            instances.remove(source,*name);
            if(source==SceneActorSource::Story){
                storyActorNames.erase(*name);
                // The role leaves with its staged actor; its party instance must not take the place.
                if(isPartyRole(role))presentedPartyRoles.erase(role);
            }
        }
        immediate=true;
    }
    else if(op=="reaction"){
        std::vector<std::array<int,2>> positions;
        for(const auto& role:instruction.at("actors"))
            if(const auto name=actorForScriptRole(role.get<std::string>())){
                const auto& position=instances.actor(*name).position;
                positions.push_back({position.x,position.y});
            }
        if(!positions.empty())beginReaction(reactionKind(instruction.at("effect")),positions);
    } else if(op == "read_facing")
        selector = uint8_t(unsigned(leader().position.facing));
    else if(op=="restore_party")regroupSceneParty();
    else if(op=="grid_walk_animation"){
        if(!instruction.at("frozen").is_boolean())throw std::runtime_error("Invalid grid walk animation policy");
        freezeWalkAnimation=instruction.at("frozen").get<bool>();
    }
    else if(op=="pixel_walk_animation"){
        const auto& roles=instruction.at("disabled_roles");
        const auto& declared=events.at("roles");
        if(!roles.is_array())throw std::runtime_error("Invalid disabled animation role list");
        std::set<std::string> disabled;
        for(const auto& value:roles){
            const auto role=value.get<std::string>();
            if(std::find(declared.begin(),declared.end(),Json(role))==declared.end()||!disabled.insert(role).second)
                throw std::runtime_error("Unknown or duplicate disabled animation role: "+role);
        }
        disabledAnimationRoles=std::move(disabled);
    }
    else if(op=="set_hidden_party"){
        const auto& declared=events.at("party_roles");
        std::set<std::string> allowed,hidden;
        for(const auto& role:declared)allowed.insert(role.get<std::string>());
        for(const auto& role:instruction.at("hidden_roles")){
            const auto name=role.get<std::string>();
            if(!allowed.count(name)||!hidden.insert(name).second)
                throw std::runtime_error("Invalid hidden party role: "+name);
        }
        auto policy=roleVisibility;
        auto scene=instances.snapshot();
        for(const auto& role:allowed)
            policy[role]=hidden.count(role)?SceneActorVisibility::Hidden:SceneActorVisibility::Visible;
        for(auto& actor:scene.actors){
            if(actor.source!=SceneActorSource::Party)continue;
            const auto found=policy.find(actor.role);
            if(found!=policy.end())actor.visibility=found->second;
        }
        instances.restore(std::move(scene));
        roleVisibility=std::move(policy);
        immediate = true;
    }
    else if(op=="set_progress"||op=="clear_progress"||op=="toggle_progress"){
        const auto flag=instruction.at("flag").get<std::string>();
        const bool enabled=op=="set_progress"||(op=="toggle_progress"&&!campaign.mapFlag(flag));
        auto progress=campaign;
        if(progress.setMapFlag(flag,enabled,mapProgress.at("flags"))){
            auto candidate=planTerrain(scene,mapId,visualId,progress,true);
            terrain=std::move(candidate);
            campaign=std::move(progress);
        }
    }
    else if(op=="increment_conversation"||op=="set_conversation"){
        const auto group=instruction.at("group").get<std::string>();
        const auto& declaration=npcDialogues.at("groups").at(group);
        if(op=="set_conversation")campaign.setConversationStage(group,instruction.at("stage").get<std::string>(),declaration);
        else campaign.advanceConversation(group,declaration);
    } else if(op == "building_command") {
        const auto building = instruction.at("building").get<std::string>();
        const auto part = instruction.at("part").get<std::string>();
        const auto action = parseBuildingAction(instruction.at("action").get<std::string>());
        const bool awaitTransition = instruction.at("await").get<bool>();
        const auto emitted = buildings.applyCommand({ building, part, action });
        dispatchBuildingEvents(emitted);
        if(awaitTransition && buildings.inTransition()) {
            awaitingBuildingTransition = true;
            eventReady = false;
        }
    } else if(op == "set_npc_visibility") {
        const auto map=unsigned(json_checks::bounded(instruction.at("map"),65535));
        const auto& declaration=npcScenes.at("maps").at(std::to_string(map));
        auto progress=campaign;
        progress.setMapNpcVisibility(map,instruction.at("visible"),declaration);
        if(map==mapId){
            auto candidate=instances.snapshot();
            for(auto& actor:candidate.actors)if(actor.source==SceneActorSource::Map)
                actor.visibility=progress.mapNpcVisible(map,actor.name,false)?SceneActorVisibility::Visible:SceneActorVisibility::Hidden;
            instances.restore(std::move(candidate));
        }
        campaign=std::move(progress);
    } else
        return false;
    return true;
}
}
