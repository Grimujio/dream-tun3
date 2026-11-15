#include "tt/scene/reaction.hpp"
#include "tt/core/validated_json.hpp"
#include <stdexcept>

namespace tt {
namespace {
unsigned duration(ReactionKind kind){
    switch(kind){case ReactionKind::Pulse:return 24;case ReactionKind::Cycle:return 64;case ReactionKind::Drift:return 32;}
    throw std::runtime_error("Unknown scene reaction");
}
const char* name(ReactionKind kind){
    switch(kind){case ReactionKind::Pulse:return "pulse";case ReactionKind::Cycle:return "cycle";case ReactionKind::Drift:return "drift";}
    throw std::runtime_error("Unknown scene reaction");
}
int coordinate(const Json& value){
    if(!value.is_number_integer()||value < -2097152||value>2097152)throw std::runtime_error("Invalid reaction origin");
    return value.get<int>();
}
// Drift wraps only after its first displacement, retaining the authored screen
// coordinate on its first two frames. It stores no progressively moved copy.
int driftY(int origin,unsigned phase){
    const unsigned offset=(phase-1)/2;
    if(!offset)return origin;
    const auto value=uint16_t(int64_t(origin)+offset);
    return value<32768?int(value):int(value)-65536;
}
}
ReactionKind reactionKind(const Json& value){
    if(value=="pulse")return ReactionKind::Pulse;
    if(value=="cycle")return ReactionKind::Cycle;
    if(value=="drift")return ReactionKind::Drift;
    throw std::runtime_error("Unknown scene reaction kind");
}
void SceneReaction::begin(ReactionKind effect,std::vector<std::array<int,2>> positions){
    duration(effect);
    if(active())throw std::runtime_error("Scene reaction is already playing");
    if(positions.empty()||positions.size()>65536)throw std::runtime_error("Invalid reaction origin count");
    for(const auto& point:positions)for(int value:point)if(value < -2097152||value>2097152)throw std::runtime_error("Invalid reaction origin");
    kind=effect;phase=0;origins=std::move(positions);
}
void SceneReaction::reset(){kind.reset();phase=0;origins.clear();}
bool SceneReaction::step(){
    if(!kind)return false;
    if(phase==duration(*kind)){reset();return true;}
    ++phase;return false;
}
std::vector<std::array<int,3>> SceneReaction::commands() const {
    std::vector<std::array<int,3>> result;
    if(!kind||!phase)return result;
    const int shape=*kind==ReactionKind::Drift?(phase<=8?7:phase<=16?8:9):
        *kind==ReactionKind::Cycle?3+int((phase-1)/8)%4:phase<=6?0:phase<=12?2:phase<=18?1:0;
    for(const auto& origin:origins)result.push_back({origin[0]+(*kind==ReactionKind::Drift?16:0),*kind==ReactionKind::Drift?driftY(origin[1],phase):origin[1],shape});
    return result;
}
Json SceneReaction::snapshot() const {return {{"kind",kind?name(*kind):"none"},{"phase",phase},{"origins",origins}};}
void SceneReaction::restore(const Json& state){
    json_checks::fields(state,{"kind","phase","origins"});SceneReaction candidate;
    const auto& rows=state.at("origins");
    if(!rows.is_array()||rows.size()>65536)throw std::runtime_error("Invalid reaction origins");
    std::vector<std::array<int,2>> points;
    for(const auto& row:rows){
        if(!row.is_array()||row.size()!=2)throw std::runtime_error("Invalid reaction origin");
        points.push_back({coordinate(row[0]),coordinate(row[1])});
    }
    const auto phaseValue=unsigned(json_checks::bounded(state.at("phase"),64));
    if(state.at("kind")=="none"){
        if(phaseValue||!points.empty())throw std::runtime_error("Idle reaction retains active state");
    }else{
        candidate.begin(reactionKind(state.at("kind")),std::move(points));
        if(phaseValue>duration(*candidate.kind))throw std::runtime_error("Reaction phase outside duration");
        candidate.phase=phaseValue;
    }
    *this=std::move(candidate);
}
}
