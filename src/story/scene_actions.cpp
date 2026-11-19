#include "tt/world/session.hpp"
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
            position.pose=uint8_t(json_checks::bounded(at[2],16));
            position.direction=uint8_t(json_checks::bounded(row.at("facing"),255));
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
            count+=unsigned(progressFlags.count(flag));
        }
        const auto sound=unsigned(json_checks::bounded(instruction.at("sound"),65535));
        if(!(sound&0x8000))throw std::runtime_error("Progress count sound is not a sound command");
        selector=uint8_t(count);requestAudio(sound);
    }
    else if(op=="set_pose"||op=="position_actor"){
        const auto role=instruction.at("actor").get<std::string>();
        if(const auto name=actorForScriptRole(role)){
            auto position=instances.actor(*name).position;
            if(op=="set_pose"){
                position.pose=uint8_t(json_checks::bounded(instruction.at("pose"),16));
                position.direction=255;
            }else{
                position.x=instruction.at("x").get<int>();
                position.y=instruction.at("y").get<int>();
            }
            instances.setPosition(*name,std::move(position));
        }
    }
    else if(op=="remove_actor"){
        if(const auto name=actorForScriptRole(instruction.at("actor").get<std::string>())){
            const auto source=instances.actor(*name).source;
            instances.remove(source,*name);
            if(source==SceneActorSource::Story)storyActorNames.erase(*name);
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
    }
    else if(op=="read_facing")selector=uint8_t(leader().position.pose>>2);
    else if(op=="formation_from_backup"||op=="formation_from_party"){
        const auto& formation=op=="formation_from_backup"?rememberedFormation:roster.snapshot().formation;
        std::array<CharacterId,4> participants{};
        std::copy_n(formation.begin(),participants.size(),participants.begin());
        pendingBattleFormation=participants;
    }
    else if(op=="restore_party"){
        clearStoryActors();
        auto candidate=instances;
        synchronizeFormation(roster.snapshot(),candidate);
        instances=std::move(candidate);
        presentedPartyRoles={formationRole(0)};
    }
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
    }
    else if(op=="set_progress"||op=="clear_progress"||op=="toggle_progress"){
        const auto flag=instruction.at("flag").get<std::string>();
        const auto& declared=mapProgress.at("flags");
        if(std::find(declared.begin(),declared.end(),Json(flag))==declared.end())
            throw std::runtime_error("Unknown world progress flag: "+flag);
        auto candidate=progressFlags;
        if(op=="set_progress")candidate.insert(flag);
        else if(op=="clear_progress")candidate.erase(flag);
        else if(!candidate.erase(flag))candidate.insert(flag);
        if(candidate!=progressFlags){
            auto terrain=attributes;
            std::copy(scene.attributes.begin(),scene.attributes.end(),terrain.begin());
            applyProgressTo(terrain,mapId,candidate);
            attributes=std::move(terrain);
            progressFlags=std::move(candidate);
        }
    }
    else if(op=="increment_conversation"||op=="set_conversation"){
        const auto group=instruction.at("group").get<std::string>();
        const auto& declaration=npcDialogues.at("groups").at(group);
        const auto& order=declaration.at("order");
        if(op=="set_conversation"){
            const auto stage=instruction.at("stage").get<std::string>();
            if(!declaration.at("profiles").contains(stage))throw std::runtime_error("Unknown NPC dialogue stage");
            conversationStages[group]=stage;
        }else{
            const auto current=conversationStages.count(group)?conversationStages.at(group):order.at(0).get<std::string>();
            const auto found=std::find(order.begin(),order.end(),Json(current));
            if(found==order.end()||std::next(found)==order.end())throw std::runtime_error("NPC dialogue has no next stage: "+group);
            conversationStages[group]=std::next(found)->get<std::string>();
        }
    }
    else if(op=="set_npc_visibility"){
        const unsigned map=unsigned(json_checks::bounded(instruction.at("map"),65535));
        const auto& rows=npcScenes.at("maps").at(std::to_string(map)).at("actors");
        std::set<std::string> declared,visible;
        for(const auto& row:rows)declared.insert(row.at("name").get<std::string>());
        for(const auto& value:instruction.at("visible")){
            const auto name=value.get<std::string>();
            if(!declared.count(name)||!visible.insert(name).second)throw std::runtime_error("Invalid NPC visibility target: "+name);
        }
        if(map==mapId){
            auto candidate=instances.snapshot();
            for(auto& actor:candidate.actors)if(declared.count(actor.name))
                actor.visibility=visible.count(actor.name)?SceneActorVisibility::Visible:SceneActorVisibility::Hidden;
            instances.restore(std::move(candidate));
        }
        npcVisibility[map]=std::move(visible);
    }
    else return false;
    return true;
}
}
