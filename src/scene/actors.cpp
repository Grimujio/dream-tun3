#include "tt/scene/actors.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace tt {
namespace {
void label(const std::string& text,bool optional=false){
    if((!optional&&text.empty())||text.size()>512||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<32;}))
        throw std::runtime_error("Invalid scene instance label");
}
}
SceneActors::SceneActors(const CharacterCatalog& source)
    :catalog(std::make_shared<const CharacterCatalog>(source)){}
bool SceneActors::contains(const std::string& name) const {
    return std::any_of(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.name==name;});
}
const SceneActor& SceneActors::actor(const std::string& name) const {
    const auto found=std::find_if(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.name==name;});
    if(found==state.actors.end())throw std::runtime_error("Unknown scene actor: "+name);
    return *found;
}
std::optional<std::string> SceneActors::forRole(SceneActorSource source,const std::string& role) const {
    if(role.empty())throw std::runtime_error("Empty scene role query");
    const auto found=std::find_if(state.actors.begin(),state.actors.end(),[&](const auto& value){return value.source==source&&value.role==role;});
    if(found==state.actors.end())return {};
    return found->name;
}
unsigned SceneActors::renderActorId(const std::string& name) const {
    const auto& reference=actor(name).reference;
    return reference.kind==SceneActorKind::Character?catalog->at(reference.id).worldActorId:reference.id;
}
void SceneActors::validateActor(const SceneActor& value) const {
    label(value.name);label(value.role,true);label(value.layout,true);label(value.position.conversation,true);
    if(value.position.x < -1048576 || value.position.x > 1048576 || value.position.y < -1048576 ||
       value.position.y > 1048576 || value.position.frame >= sceneGaitPoseCount)
        throw std::runtime_error("Scene actor geometry outside supported range: "+value.name);
    if(value.reference.kind==SceneActorKind::Character)catalog->at(value.reference.id);
    else if(value.reference.kind==SceneActorKind::Npc){
        if(!value.reference.id)throw std::runtime_error("Empty NPC resource identity: "+value.name);
    }else throw std::runtime_error("Unknown scene actor reference kind");
    if(value.lifetime!=SceneActorLifetime::Layout&&value.lifetime!=SceneActorLifetime::Transient)
        throw std::runtime_error("Unknown scene actor lifetime");
    if(value.source==SceneActorSource::Party){
        if(value.reference.kind!=SceneActorKind::Character||value.lifetime!=SceneActorLifetime::Layout||value.role.empty())
            throw std::runtime_error("Invalid formal party scene actor: "+value.name);
    }else if(value.source==SceneActorSource::Map&&value.reference.kind!=SceneActorKind::Npc)
        throw std::runtime_error("Map scene actor is not an NPC: "+value.name);
    else if(value.source==SceneActorSource::Map&&value.lifetime!=SceneActorLifetime::Layout)
        throw std::runtime_error("Map scene actor is not layout-owned: "+value.name);
    if(value.visibility!=SceneActorVisibility::Visible&&value.visibility!=SceneActorVisibility::Hidden&&value.visibility!=SceneActorVisibility::Blink)
        throw std::runtime_error("Unknown scene actor visibility");
}
void SceneActors::validate(const SceneActorSnapshot& candidate) const {
    if(candidate.actors.size()>65536)throw std::runtime_error("Scene instance count outside supported range");
    std::set<std::string> names;
    std::set<std::pair<SceneActorSource,std::string>> roles;
    for(const auto& value:candidate.actors){
        validateActor(value);
        if(!names.insert(value.name).second)throw std::runtime_error("Duplicate scene actor: "+value.name);
        if(!value.role.empty()&&!roles.emplace(value.source,value.role).second)
            throw std::runtime_error("Duplicate scene role for actor source: "+value.role);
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
void SceneActors::remove(SceneActorSource source,const std::string& name){
    const auto& value=actor(name);
    if(value.source!=source)throw std::runtime_error("Scene actor belongs to another source: "+name);
    erase(name);
}
void SceneActors::clear(){restore({});}
void restoreSceneCast(SceneActors& actors, const SceneCastBackup& backup, const std::set<std::string>& cast) {
    auto candidate = actors;
    for(const auto& name : cast)
        if(candidate.contains(name)) candidate.erase(name);
    for(const auto& actor : backup.actors) {
        if(candidate.contains(actor.name)) throw std::runtime_error("Displaced actor name was reused: " + actor.name);
        candidate.place(actor);
    }
    std::map<std::string, size_t> ranks;
    for(const auto& name : backup.drawOrder)
        if(!ranks.emplace(name, ranks.size()).second) throw std::runtime_error("Duplicate cast drawing order");
    auto restored = candidate.snapshot();
    const auto rank = [&](const SceneActor& actor) {
        const auto found = ranks.find(actor.name);
        return found == ranks.end() ? ranks.size() : found->second;
    };
    std::stable_sort(restored.actors.begin(), restored.actors.end(),
                     [&](const SceneActor& a, const SceneActor& b) { return rank(a) < rank(b); });
    candidate.restore(std::move(restored));
    actors = std::move(candidate);
}
}
