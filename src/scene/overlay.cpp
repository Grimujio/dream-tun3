#include "tt/scene/overlay.hpp"
#include "tt/core/validated_json.hpp"
#include <stdexcept>

namespace tt {
namespace {
unsigned rowsFor(OverlayKind kind){
    switch(kind){case OverlayKind::Door:return 5;case OverlayKind::Exit:return 4;}
    throw std::runtime_error("Unknown scene overlay kind");
}
const char* name(OverlayKind kind){
    switch(kind){case OverlayKind::Door:return "door";case OverlayKind::Exit:return "exit";}
    throw std::runtime_error("Unknown scene overlay kind");
}
int coordinate(const Json& value){
    if(!value.is_number_integer()||value < -2097152||value>2097152)throw std::runtime_error("Overlay origin outside range");
    return value.get<int>();
}
int align(int value){return (value/8-(value%8<0?1:0))*8;}
}
OverlayKind overlayKind(const Json& value){
    if(value=="door")return OverlayKind::Door;
    if(value=="exit")return OverlayKind::Exit;
    throw std::runtime_error("Unknown scene overlay kind");
}
SceneOverlay::SceneOverlay(OverlayKind type,int x,int y):effect(type),originX(x),originY(y){
    rowsFor(type);
    if(x < -2097152||x>2097152||y < -2097152||y>2097152||x%8||y%8)throw std::runtime_error("Invalid overlay origin");
}
SceneOverlay SceneOverlay::place(OverlayKind kind,int actorX,int actorY){
    if(actorX < -1048576||actorX>1048576||actorY < -1048576||actorY>1048576)throw std::runtime_error("Overlay actor position outside range");
    return SceneOverlay(kind,align(actorX),align(actorY)-24);
}
SceneOverlay SceneOverlay::fromSnapshot(const Json& state){
    json_checks::fields(state,{"kind","x","y"});
    return SceneOverlay(overlayKind(state.at("kind")),coordinate(state.at("x")),coordinate(state.at("y")));
}
unsigned SceneOverlay::rows() const {return rowsFor(effect);}
const char* SceneOverlay::image() const {return name(effect);}
Json SceneOverlay::snapshot() const {return {{"kind",name(effect)},{"x",originX},{"y",originY}};}
}
