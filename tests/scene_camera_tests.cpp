#include "tt/scene/camera.hpp"
#include "tt/scene/flash.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid camera state accepted");}
}
int main(){try{
    const std::array<tt::CameraDirection,4> directions{tt::CameraDirection::North,tt::CameraDirection::South,tt::CameraDirection::West,tt::CameraDirection::East};
    const std::array<int,4> dx{0,0,-1,1},dy{-1,1,0,0};
    for(unsigned speed : { 0u, 1u, 2u, 3u, 4u, 32u })
        for(size_t dir = 0; dir < directions.size(); ++dir) {
            tt::SceneCamera camera;
            camera.reset(-32, 64);
            camera.setSpeed(speed);
            camera.beginScroll(directions[dir]);
            check(camera.targetCellX() == -1 + dx[dir] && camera.targetCellY() == 2 + dy[dir],
                  "Scroll endpoint was not available before the first pixel");
            unsigned distance = 0, frame = 0;
            while(camera.moving() && frame < 100) {
                camera.step(frame);
                if(speed)
                    distance = std::min(32u, distance + speed);
                else if(frame & 1)
                    ++distance;
                check(camera.x() == -32 + dx[dir] * int(distance) && camera.y() == 64 + dy[dir] * int(distance),
                      "Per-frame camera displacement changed");
                check(camera.targetCellX() == -1 + dx[dir] && camera.targetCellY() == 2 + dy[dir],
                      "Derived cell target drifted while scrolling");
                check(camera.verticalScroll() == dy[dir] * int(distance),
                      "Wave scrolling did not follow vertical displacement");
                const auto before = camera.snapshot();
                tt::SceneCamera restored;
                restored.restore(before);
                check(restored.snapshot() == before && restored.x() == camera.x() &&
                          restored.targetCellX() == camera.targetCellX(),
                      "Camera restore changed progress");
                restored.step(frame + 1);
                auto advanced = camera;
                advanced.step(frame + 1);
                check(restored.snapshot() == advanced.snapshot(), "Restored camera changed the next update");
                ++frame;
            }
            check(!camera.busy() && distance == 32, "Camera scroll did not complete");
            check(frame == (speed ? (32 + speed - 1) / speed : 64), "Camera speed or zero-speed parity changed");
            camera.resetVerticalOrigin();
            check(camera.verticalScroll() == 0, "Wave origin reset changed camera position");
        }
    for(bool asynchronous:{false,true}){
        tt::SceneCamera camera;camera.panTo(2,1,4,asynchronous);check(camera.busy()&&!camera.moving(),"Queued pan allowed an idle gate");
        unsigned releases=0;bool horizontal=false;
        for(unsigned frame=0;frame<100&&camera.busy();++frame){
            camera.step(frame);releases+=camera.advancePan();
            if(camera.x()!=0){horizontal=true;check(camera.y()==32,"Pan did not complete vertical movement before horizontal movement");}
        }
        check(horizontal&&!camera.busy()&&camera.x()==64&&camera.y()==32&&releases==unsigned(!asynchronous),"Pan completion or synchronous event release changed");
    }
    tt::SceneCamera camera;camera.panTo(0,1,4,true);check(camera.awaitPan(),"Await did not attach to an asynchronous pan");
    unsigned releases=0;for(unsigned frame=0;frame<20&&camera.busy();++frame){camera.step(frame);releases+=camera.advancePan();}
    check(releases==1&&!camera.awaitPan(),"Await completion released its event incorrectly");
    camera.reset(0,0);camera.panTo(1,1,4,true);camera.advancePan();camera.step(1);camera.panTo(0,0,2,true);
    check(camera.y()==4&&camera.targetCellY()==1,"Retarget interrupted the current grid step");
    for(unsigned frame=2;frame<100&&camera.busy();++frame){camera.step(frame);camera.advancePan();}
    check(!camera.busy()&&camera.x()==0&&camera.y()==0,"Retarget did not finish the old step before reaching the new target");
    camera.panTo(2,2,2,true);camera.advancePan();camera.step(1);camera.reset(-64,96);
    check(!camera.busy()&&camera.x()==-64&&camera.y()==96&&camera.verticalScroll()==0,"Scene placement retained an old scroll or pan");
    const auto before=camera.snapshot();
    for(unsigned fault=0;fault<7;++fault){auto bad=before;
        if(fault==0)bad["cells"]={0,0};
        if(fault==1)bad["x"]=-63;
        if(fault == 2) bad["speed"] = 33;
        if(fault==3)bad["scroll"]={{"direction","east"},{"remaining",0}};
        if(fault==4)bad["scroll"]=3;
        if(fault==5)bad["pan"]={{"x",0},{"y",0},{"asynchronous",1}};
        if(fault==6)bad["scroll"]="diagonal";
        rejects([&]{camera.restore(bad);});check(camera.snapshot()==before,"Bad camera restore changed valid state");
    }
    rejects([&] { camera.panTo(0, 0, 33, false); });
    check(camera.snapshot() == before, "Rejected pan changed speed or target");
    camera.beginScroll(tt::CameraDirection::East);const auto active=camera.snapshot();
    rejects([&]{camera.beginScroll(tt::CameraDirection::West);});check(camera.snapshot()==active,"Rejected replacement scroll changed the active path");
    tt::SceneFlash flash;check(!flash.visible(),"Idle flash displays white");flash.begin();check(!flash.visible(),"Queued flash appears a frame early");
    flash.step();check(flash.visible(),"Flash lost its sampled white frame");flash.begin();check(flash.visible(),"Retrigger erased the current white frame");
    const auto retriggered=flash.snapshot();tt::SceneFlash restored;restored.restore(retriggered);restored.step();flash.step();
    check(restored.snapshot()==flash.snapshot()&&flash.visible(),"Flash restore changed retrigger timing");flash.step();check(!flash.visible(),"Flash retained a stale visible flag");
    const auto idle=flash.snapshot();rejects([&]{flash.restore(2);});check(flash.snapshot()==idle,"Numeric flash state was imported");
    std::cout
        << "PASS camera owner: pixel/grid derivation, pan/await, reset, atomic restore and sampled flash phases\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
