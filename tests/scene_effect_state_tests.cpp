#include "tt/original_decorations.hpp"
#include "tt/scene/overlay.hpp"
#include "tt/render/battle_overlays.hpp"
#include <iostream>
#include <optional>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid effect state accepted");}

void battleOverlays(){
    // A small authored presentation fixture isolates queue and icon timing.
    tt::BattleOverlays overlays({{"popup_y",{2,-1}},{"popup_colors",{0,2,4,6,8}},
        {"status_animations",tt::Json::array({{{"frames",{{71,2},{72,2}}},{"loop",true}}})}});
    std::array<uint16_t,64> palette{};
    const std::array<int,4> bounds{256,160,32,40};
    overlays.begin();
    overlays.showPopup(0,25,1,true,bounds,palette);
    overlays.showPopup(0,30,2,false,bounds,palette);
    overlays.showPopup(1,0,5,false,bounds,palette);
    check(overlays.hasPopup(0)&&!overlays.popup(0)&&overlays.popup(1)->kind==5,
          "One pending impact blocked another target's popup");
    overlays.stepIcon(0,71);
    check(overlays.iconFrame(0,71)==71,"Status animation skipped its initial frame");
    overlays.stepPopup(0,true,bounds,palette);
    overlays.stepIcon(0,71);
    check(!overlays.popup(0)&&overlays.iconFrame(0,71)==72,"Status timing depended on a pending popup");
    overlays.stepPopup(0,false,bounds,palette);
    check(overlays.popup(0)->amount==25&&overlays.popup(0)->y==192&&palette[50]==2,
          "Impact completion lost the queued number or its origin");
    overlays.stepPopup(0,false,bounds,palette);
    check(overlays.popup(0)->y==194&&overlays.popup(1)->y==192,"Independent popup positions changed together");
    for(unsigned i=0;i<8;++i)overlays.stepPopup(0,false,bounds,palette);
    check(!overlays.popup(0)&&overlays.hasPopup(0),"Queued successor advanced in the preceding popup's frame");
    overlays.stepPopup(0,true,bounds,palette);
    check(overlays.popup(0)->amount==30&&palette[50]==4,"Queued successor lost order or color");
    overlays.showPopup(0,35,3,false,bounds,palette);
    overlays.end();
    check(!overlays.hasPopups()&&!overlays.popup(0)&&!overlays.iconFrame(0,71),"Battle exit retained overlay instances");
    overlays.begin();
    check(!overlays.hasPopups()&&overlays.iconFrame(0,71)==71,"Next battle inherited prior overlay state");
}

}
int main(){try{
    battleOverlays();
    tt::OriginalSceneSequence sequence;sequence.configure(true,28);
    check(sequence.commands().at(1)==std::array<int,3>{336,248,0x52},"Sequence initial image changed");
    sequence.step();check(sequence.commands().at(1)[2]==0x52,"First sample skipped its initial image");
    sequence.step();check(sequence.commands().at(1)[2]==0x53,"Sequence did not reach its final image");
    const auto final=sequence.snapshot();sequence.step();check(sequence.snapshot()==final,"Final sequence image did not stop");
    sequence.configure(true,17);sequence.step();
    for(int phase=17;phase<=23;++phase){
        check(sequence.commands().at(1)==std::array<int,3>{256+(phase-17)*8,248,0x50},"Sequence moving image changed");sequence.step();
    }
    check(sequence.commands().at(1)==std::array<int,3>{320,248,0x52},"Sequence transition changed");
    for(bool enabled:{false,true})for(unsigned start=0;start<=30;++start){
        sequence.configure(enabled,start);
        for(unsigned tick=0;tick<34;++tick){
            const auto state=sequence.snapshot();const auto drawing=sequence.commands();
            check(sequence.snapshot()==state,"Drawing advanced sequence state");
            tt::OriginalSceneSequence restored;restored.restore(state);
            check(restored.commands()==drawing,"Restored sequence image changed");
            sequence.step();restored.step();check(sequence.snapshot()==restored.snapshot(),"Restore changed next sequence update");
            if(!enabled)check(drawing.empty(),"Disabled sequence drew an image");
        }
    }
    sequence.configure(true,30);check(sequence.commands().at(0)[2]==0x4f,"Special final image changed");
    const auto stable=sequence.snapshot();
    for(const auto& bad:std::vector<tt::Json>{
        {{"enabled",true},{"phase",31},{"pending_first_update",false}},
        {{"enabled",true},{"phase",true},{"pending_first_update",false}},
        {{"enabled",true},{"phase",0},{"pending_first_update",true}},
        {{"enabled",true},{"phase",29},{"pending_first_update",true}},
        {{"enabled",false},{"phase",17},{"pending_first_update",true}},
        {{"enabled",true},{"phase",1},{"pending_first_update",false},{"display_phase",1}}}){
        rejects([&]{sequence.restore(bad);});check(sequence.snapshot()==stable,"Rejected sequence restore changed state");
    }
    rejects([&]{sequence.configure(true,31);});check(sequence.snapshot()==stable,"Rejected configuration changed sequence");
    // Explicit zero-filled graphics fixtures check format and placement, not artwork.
    for(auto kind:{tt::OverlayKind::Door,tt::OverlayKind::Exit}){
        const size_t size=kind==tt::OverlayKind::Door?264:256;
        auto placed=tt::SceneOverlay::place(kind,31,63,std::vector<uint8_t>(size));
        check(placed.x()==24&&placed.y()==32,"Overlay did not align to actor position");
        check(placed.rows()==(kind==tt::OverlayKind::Door?5u:4u)&&placed.art().size()==size,"Overlay format changed");
        const auto state=placed.snapshot();check(state.size()==3,"Overlay saved derived graphics or active flag");
        check(tt::SceneOverlay::fromSnapshot(state,placed.art()).snapshot()==state,"Overlay restore changed origin");
        auto negative=tt::SceneOverlay::place(kind,-1,-9,std::vector<uint8_t>(size));
        check(negative.x()==-8&&negative.y()==-40,"Negative overlay alignment changed");
        std::optional<tt::SceneOverlay> current=placed;
        for(const auto& key:{"kind","x","y","active"}){
            auto bad=state;if(std::string(key)=="kind")bad[key]=20;else bad[key]=1;
            rejects([&]{current=tt::SceneOverlay::fromSnapshot(bad,std::vector<uint8_t>(size));});
            check(current->snapshot()==state,"Rejected overlay replacement changed live state");
        }
        auto bad=state;bad["x"]=2097160;
        rejects([&]{tt::SceneOverlay::fromSnapshot(bad,std::vector<uint8_t>(size));});
        bad=state;bad["kind"]="unknown";rejects([&]{tt::SceneOverlay::fromSnapshot(bad,std::vector<uint8_t>(size));});
        rejects([&]{tt::SceneOverlay::fromSnapshot(state,std::vector<uint8_t>(size-1));});
        rejects([&]{tt::SceneOverlay::place(kind,1048577,0,std::vector<uint8_t>(size));});
        current.reset();check(!current,"Overlay release retained geometry");
    }
    std::cout<<"Scene effect state checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
