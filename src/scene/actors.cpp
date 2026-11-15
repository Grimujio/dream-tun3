#include "tt/scene/actors.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
void label(const std::string& text,bool optional=false){
    if((!optional&&text.empty())||text.size()>512||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<32;}))
        throw std::runtime_error("Invalid scene instance label");
}
}
SceneActors::SceneActors(const OriginalCharacterCatalog& source)
    :catalog(std::make_shared<const OriginalCharacterCatalog>(source)){}
bool SceneActors::contains(const std::string& name) const {
    return std::any_of(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.name==name;});
}
const SceneActor& SceneActors::actor(const std::string& name) const {
    const auto found=std::find_if(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.name==name;});
    if(found==state.actors.end())throw std::runtime_error("Unknown scene actor: "+name);
    return *found;
}
std::optional<std::string> SceneActors::forRole(const std::string& role) const {
    if(role.empty())throw std::runtime_error("Empty scene role query");
    const auto found=std::find_if(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.role==role;});
    if(found==state.actors.end())return {};
    return found->name;
}
unsigned SceneActors::renderActorId(const std::string& name) const {
    const auto& reference=actor(name).reference;
    return reference.kind==SceneActorKind::Character?catalog->at(reference.id).worldActorId:reference.id;
}
void SceneActors::validateActor(const SceneActor& value) const {
    label(value.name);label(value.role,true);label(value.layout,true);label(value.position.conversation,true);
    if(value.position.x < -1048576||value.position.x>1048576||value.position.y < -1048576||value.position.y>1048576||value.position.pose>16)
        throw std::runtime_error("Scene actor geometry outside supported range: "+value.name);
    if(value.reference.kind==SceneActorKind::Character)catalog->at(value.reference.id);
    else if(value.reference.kind==SceneActorKind::Npc){
        if(!value.reference.id)throw std::runtime_error("Empty NPC resource identity: "+value.name);
    }else throw std::runtime_error("Unknown scene actor reference kind");
    if(value.lifetime!=SceneActorLifetime::Layout&&value.lifetime!=SceneActorLifetime::Transient)
        throw std::runtime_error("Unknown scene actor lifetime");
    if(value.visibility!=SceneActorVisibility::Visible&&value.visibility!=SceneActorVisibility::Hidden&&value.visibility!=SceneActorVisibility::Blink)
        throw std::runtime_error("Unknown scene actor visibility");
}
void SceneActors::validate(const SceneActorSnapshot& candidate) const {
    if(candidate.actors.size()>65536)throw std::runtime_error("Scene instance count outside supported range");
    std::set<std::string> names,roles;
    for(const auto& value:candidate.actors){
        validateActor(value);
        if(!names.insert(value.name).second)throw std::runtime_error("Duplicate scene actor: "+value.name);
        if(!value.role.empty()&&!roles.insert(value.role).second)throw std::runtime_error("Duplicate scene role: "+value.role);
    }
}
void SceneActors::restore(SceneActorSnapshot candidate){
    validate(candidate);
    using std::swap;swap(state,candidate);++revision;
}
void SceneActors::place(SceneActor value){
    auto candidate=state;
    const auto found=std::find_if(candidate.actors.begin(),candidate.actors.end(),[&](const auto& current){return current.name==value.name;});
    if(found==candidate.actors.end())candidate.actors.push_back(std::move(value));else *found=std::move(value);
    restore(std::move(candidate));
}
void SceneActors::spawn(std::string name,SceneActorReference reference,ScenePosition position){
    if(contains(name))throw std::runtime_error("Duplicate scene actor: "+name);
    place(SceneActor{std::move(name),reference,std::move(position),SceneActorLifetime::Transient});
}
void SceneActors::erase(const std::string& name){
    auto candidate=state;
    const auto found=std::find_if(candidate.actors.begin(),candidate.actors.end(),[&](const auto& value){return value.name==name;});
    if(found==candidate.actors.end())throw std::runtime_error("Unknown scene actor: "+name);
    candidate.actors.erase(found);restore(std::move(candidate));
}
void SceneActors::setPosition(const std::string& name,ScenePosition position){applyPositions({{name,std::move(position)}});}
void SceneActors::applyPositions(const std::vector<std::pair<std::string,ScenePosition>>& updates){
    auto candidate=state;std::set<std::string> changed;
    for(const auto& update:updates){
        const auto found=std::find_if(candidate.actors.begin(),candidate.actors.end(),[&](const auto& value){return value.name==update.first;});
        if(found==candidate.actors.end()||!changed.insert(update.first).second)throw std::runtime_error("Unknown or duplicate position target: "+update.first);
        found->position=update.second;validateActor(*found);
    }
    using std::swap;swap(state,candidate);
}
void SceneActors::removeTransient(const std::string& name){
    if(actor(name).lifetime!=SceneActorLifetime::Transient)throw std::runtime_error("Expected a transient scene actor: "+name);
    erase(name);
}
void SceneActors::clearTransients(){
    auto candidate=state;
    candidate.actors.erase(std::remove_if(candidate.actors.begin(),candidate.actors.end(),[](const auto& value){return value.lifetime==SceneActorLifetime::Transient;}),candidate.actors.end());
    if(candidate.actors.size()!=state.actors.size())restore(std::move(candidate));
}
void SceneActors::clear(){restore({});}
}
