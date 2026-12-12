#include "tt/scene/camera.hpp"
#include "tt/scene/motion.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace tt {
namespace {
std::array<int,2> delta(CameraDirection direction){
    switch(direction){case CameraDirection::North:return {0,-1};case CameraDirection::South:return {0,1};case CameraDirection::West:return {-1,0};case CameraDirection::East:return {1,0};}
    throw std::runtime_error("Unknown camera direction");
}
const char* name(CameraDirection direction){
    switch(direction){case CameraDirection::North:return "north";case CameraDirection::South:return "south";case CameraDirection::West:return "west";case CameraDirection::East:return "east";}
    throw std::runtime_error("Unknown camera direction");
}
CameraDirection direction(const Json& value){
    if(value=="north")return CameraDirection::North;
    if(value=="south")return CameraDirection::South;
    if(value=="west")return CameraDirection::West;
    if(value=="east")return CameraDirection::East;
    throw std::runtime_error("Unknown camera direction");
}
int coordinate(const Json& value,int limit){
    if(!value.is_number_integer()||value < -limit||value>limit)throw std::runtime_error("Camera coordinate outside range");
    return value.get<int>();
}
void validatePixels(int x,int y){
    if(x < -1048576||x>1048576||y < -1048576||y>1048576)throw std::runtime_error("Camera position outside range");
    if(x%32||y%32)throw std::runtime_error("Camera endpoint must align with the scene grid");
}
}
unsigned SceneCamera::remainingPixels() const {
    if(!scroll)return 0;
    const auto [dx,dy]=delta(*scroll);const int at=dx?pixelX:pixelY;
    const unsigned phase=unsigned((at%32+32)%32);
    return dx+dy<0?(phase?phase:32):32-phase;
}
int SceneCamera::targetCellX() const {return (pixelX+(scroll?delta(*scroll)[0]*int(remainingPixels()):0))/32;}
int SceneCamera::targetCellY() const {return (pixelY+(scroll?delta(*scroll)[1]*int(remainingPixels()):0))/32;}
void SceneCamera::reset(int x,int y){
    validatePixels(x,y);pixelX=x;pixelY=y;verticalOrigin=y;scroll.reset();pan.reset();
}
void SceneCamera::setSpeed(unsigned value){
    if(value > maximumSceneMotionSpeed) throw std::runtime_error("Invalid camera speed");
    pace=value;
}
void SceneCamera::beginScroll(CameraDirection directionValue){
    if(moving())throw std::runtime_error("Camera scroll is already active");
    const auto [dx,dy]=delta(directionValue);validatePixels(pixelX+dx*32,pixelY+dy*32);
    scroll=directionValue;
}
void SceneCamera::step(uint32_t frame){
    if(!scroll)return;
    unsigned distance=pace;
    if(!distance){if(!(frame&1))return;distance=1;}
    const unsigned remaining=remainingPixels();distance=std::min(distance,remaining);
    const auto [dx,dy]=delta(*scroll);pixelX+=dx*int(distance);pixelY+=dy*int(distance);
    if(distance==remaining)scroll.reset();
}
void SceneCamera::panTo(int x,int y,unsigned speedValue,bool asynchronous){
    if(x < -32768||x>32768||y < -32768||y>32768)throw std::runtime_error("Camera pan target outside range");
    setSpeed(speedValue);pan=Pan{x,y,asynchronous};
}
bool SceneCamera::awaitPan(){if(!pan)return false;pan->asynchronous=false;return true;}
bool SceneCamera::advancePan(){
    if(!pan)return false;
    if(targetCellX()==pan->x&&targetCellY()==pan->y){
        if(moving())return false;
        const bool release=!pan->asynchronous;pan.reset();return release;
    }
    if(!moving())beginScroll(targetCellY()!=pan->y?(targetCellY()>pan->y?CameraDirection::North:CameraDirection::South):
        (targetCellX()>pan->x?CameraDirection::West:CameraDirection::East));
    return false;
}
Json SceneCamera::snapshot() const {
    Json motion=nullptr,target=nullptr;
    if(scroll)motion=name(*scroll);
    if(pan)target={{"x",pan->x},{"y",pan->y},{"asynchronous",pan->asynchronous}};
    return {{"x",pixelX},{"y",pixelY},{"vertical_origin",verticalOrigin},{"speed",pace},{"scroll",motion},{"pan",target}};
}
void SceneCamera::restore(const Json& state){
    json_checks::fields(state,{"x","y","vertical_origin","speed","scroll","pan"});SceneCamera candidate;
    candidate.pixelX=coordinate(state.at("x"),1048576);candidate.pixelY=coordinate(state.at("y"),1048576);
    candidate.verticalOrigin=coordinate(state.at("vertical_origin"),1048576);
    candidate.setSpeed(unsigned(json_checks::bounded(state.at("speed"), maximumSceneMotionSpeed)));
    const auto& motion=state.at("scroll");
    if(!motion.is_null())candidate.scroll=direction(motion);
    if(candidate.scroll){const auto [dx,dy]=delta(*candidate.scroll);const int remaining=int(candidate.remainingPixels());validatePixels(candidate.pixelX+dx*remaining,candidate.pixelY+dy*remaining);}
    else validatePixels(candidate.pixelX,candidate.pixelY);
    const auto& target=state.at("pan");
    if(!target.is_null()){
        json_checks::fields(target,{"x","y","asynchronous"});if(!target.at("asynchronous").is_boolean())throw std::runtime_error("Invalid camera pan scheduling");
        candidate.pan=Pan{coordinate(target.at("x"),32768),coordinate(target.at("y"),32768),target.at("asynchronous").get<bool>()};
    }
    *this=std::move(candidate);
}
}
