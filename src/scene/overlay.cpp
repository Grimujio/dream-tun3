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
const char* overlayFile(OverlayKind kind){
    switch(kind){case OverlayKind::Door:return "assets/effects/14.bin";case OverlayKind::Exit:return "assets/effects/17.bin";}
    throw std::runtime_error("Unknown scene overlay kind");
}
SceneOverlay::SceneOverlay(OverlayKind type,int x,int y,std::vector<uint8_t> art):kind(type),originX(x),originY(y),graphics(std::move(art)){
    const unsigned rows=rowsFor(kind);
    if(x < -2097152||x>2097152||y < -2097152||y>2097152||x%8||y%8)throw std::runtime_error("Invalid overlay origin");
    if(graphics.size()!=224+rows*8)throw std::runtime_error("Invalid overlay graphics length");
}
SceneOverlay SceneOverlay::place(OverlayKind kind,int actorX,int actorY,std::vector<uint8_t> art){
    if(actorX < -1048576||actorX>1048576||actorY < -1048576||actorY>1048576)throw std::runtime_error("Overlay actor position outside range");
    return SceneOverlay(kind,align(actorX),align(actorY)-24,std::move(art));
}
SceneOverlay SceneOverlay::fromSnapshot(const Json& state,std::vector<uint8_t> art){
    json_checks::fields(state,{"kind","x","y"});
    return SceneOverlay(overlayKind(state.at("kind")),coordinate(state.at("x")),coordinate(state.at("y")),std::move(art));
}
unsigned SceneOverlay::rows() const {return rowsFor(kind);}
Json SceneOverlay::snapshot() const {return {{"kind",name(kind)},{"x",originX},{"y",originY}};}
}
