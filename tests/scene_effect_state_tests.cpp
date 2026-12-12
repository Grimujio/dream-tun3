#include "tt/world/decorations.hpp"
#include "tt/scene/overlay.hpp"
#include "tt/render/battle_overlays.hpp"
#include "tt/scene/camera.hpp"
#include "tt/world/wave.hpp"
#include <iostream>
#include <optional>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid effect state accepted");}

void waveCameraAndFrameBoundaries() {
    std::array<uint8_t, 91> quarter{};
    for(size_t angle = 0; angle < quarter.size(); ++angle) quarter[angle] = uint8_t(angle);
    const auto waveAt = [](int64_t scroll) {
        tt::WaveEffect effect;
        effect.setMode("grow");
        for(unsigned i = 0; i < 15; ++i) effect.step(scroll);
        return effect;
    };
    constexpr int period = 240;
    for(int64_t scroll : { -65537, -65536, -32769, -32768, -1, 0, 32767, 32768, 65535, 65536, 65537 }) {
        const auto state = waveAt(scroll);
        const auto wrapped = waveAt((scroll % period + period) % period);
        check(state.snapshot().at("vertical_scroll") == scroll &&
                  state.displacements(quarter) == wrapped.displacements(quarter),
              "Wave alignment discarded the signed camera offset");
        tt::WaveEffect restored;
        restored.restore(state.snapshot());
        check(restored.snapshot() == state.snapshot() &&
                  restored.displacements(quarter) == state.displacements(quarter),
              "Restoring a wave changed a wide camera offset");
    }
    auto wave = waveAt(65536);
    const auto original = wave.displacements(quarter);
    check(original != waveAt(0).displacements(quarter), "Wave offset still wrapped at one 16-bit period");
    for(unsigned i = 0; i < 240; ++i) wave.step(65536);
    check(wave.displacements(quarter) == original, "Wave phase no longer loops after 240 frames");
    wave.setMode("off");
    const auto paused = wave.snapshot();
    wave.step(-65536);
    check(wave.snapshot() == paused, "Paused wave changed phase or sampled the camera");
    wave.setMode("grow");
    wave.step(-65536);
    check(wave.snapshot().at("vertical_scroll") == -65536, "Resumed wave did not sample the signed camera offset");

    tt::SceneCamera camera;
    auto cameraState = camera.snapshot();
    cameraState["y"] = 65536;
    cameraState["vertical_origin"] = -65536;
    camera.restore(cameraState);
    check(camera.verticalScroll() == 131072, "Camera truncated its offset before wave sampling");
    cameraState["y"] = -65536;
    cameraState["vertical_origin"] = 65536;
    camera.restore(cameraState);
    check(camera.verticalScroll() == -131072, "Camera lost the negative direction before wave sampling");

    tt::Palette target{}, low{}, high{};
    tt::PalettePulse lowClock, highClock;
    lowClock.setEnabled(true);
    highClock.setEnabled(true);
    highClock.step(65535, target, high);
    check(highClock.snapshot() == lowClock.snapshot() && high == low,
          "Palette tick fired before the eight-frame boundary");
    lowClock.step(0, target, low);
    highClock.step(65536, target, high);
    check(highClock.snapshot() == lowClock.snapshot() && high == low, "Palette tick changed its eight-frame rhythm");
}

void battleOverlays(){
    // A small authored presentation fixture isolates queue and icon timing.
    tt::BattleOverlaySpec spec;
    spec.popupPath = { 2, -1 };
    spec.popupColors = { 0, 2, 4, 6, 8 };
    tt::BattleClip clip;
    clip.frames = { { 71, 2 }, { 72, 2 } };
    clip.loop = true;
    spec.statusClips.emplace(71, clip);
    tt::BattleOverlays overlays(spec);
    tt::Palette palette{};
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
        waveCameraAndFrameBoundaries();
        battleOverlays();
        tt::SceneSequence sequence;
        sequence.configure(true, 28);
        check(sequence.commands(0x4c).at(1) == std::array<int, 3>{ 336, 248, 0x52 }, "Sequence initial image changed");
        sequence.step();
        check(sequence.commands(0x4c).at(1)[2] == 0x52, "First sample skipped its initial image");
        sequence.step();
        check(sequence.commands(0x4c).at(1)[2] == 0x53, "Sequence did not reach its final image");
        const auto final = sequence.snapshot();
        sequence.step();
        check(sequence.snapshot() == final, "Final sequence image did not stop");
        sequence.configure(true, 17);
        sequence.step();
        for(int phase = 17; phase <= 23; ++phase) {
            check(sequence.commands(0x4c).at(1) == std::array<int, 3>{ 256 + (phase - 17) * 8, 248, 0x50 },
                  "Sequence moving image changed");
            sequence.step();
        }
    check(sequence.commands(0x4c).at(1) == std::array<int, 3>{ 320, 248, 0x52 }, "Sequence transition changed");
    for(bool enabled:{false,true})for(unsigned start=0;start<=30;++start){
        sequence.configure(enabled,start);
        for(unsigned tick=0;tick<34;++tick){
            const auto state = sequence.snapshot();
            const auto drawing = sequence.commands(0x4c);
            check(sequence.snapshot()==state,"Drawing advanced sequence state");
            tt::SceneSequence restored;restored.restore(state);
            check(restored.commands(0x4c) == drawing, "Restored sequence image changed");
            sequence.step();restored.step();check(sequence.snapshot()==restored.snapshot(),"Restore changed next sequence update");
            if(!enabled)check(drawing.empty(),"Disabled sequence drew an image");
        }
    }
    sequence.configure(true, 30);
    check(sequence.commands(0x4c).at(0)[2] == 0x4f, "Special final image changed");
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
    // An overlay carries its kind and origin; its image is one frame of the overlay sprite bank.
    for(auto kind:{tt::OverlayKind::Door,tt::OverlayKind::Exit}){
        const bool door=kind==tt::OverlayKind::Door;
        auto placed=tt::SceneOverlay::place(kind,31,63);
        check(placed.x()==24&&placed.y()==32,"Overlay did not align to actor position");
        check(placed.rows()==(door?5u:4u)&&placed.kind()==kind&&std::string(placed.image())==(door?"door":"exit"),"Overlay kind or image changed");
        const auto state=placed.snapshot();check(state.size()==3,"Overlay saved derived data or active flag");
        check(tt::SceneOverlay::fromSnapshot(state).snapshot()==state,"Overlay restore changed origin");
        auto negative=tt::SceneOverlay::place(kind,-1,-9);
        check(negative.x()==-8&&negative.y()==-40,"Negative overlay alignment changed");
        std::optional<tt::SceneOverlay> current=placed;
        for(const auto& key:{"kind","x","y","active"}){
            auto bad=state;if(std::string(key)=="kind")bad[key]=20;else bad[key]=1;
            rejects([&]{current=tt::SceneOverlay::fromSnapshot(bad);});
            check(current->snapshot()==state,"Rejected overlay replacement changed live state");
        }
        auto bad=state;bad["x"]=2097160;
        rejects([&]{tt::SceneOverlay::fromSnapshot(bad);});
        bad=state;bad["kind"]="unknown";rejects([&]{tt::SceneOverlay::fromSnapshot(bad);});
        rejects([&]{tt::SceneOverlay::place(kind,1048577,0);});
        current.reset();check(!current,"Overlay release retained geometry");
    }
    std::cout<<"Scene effect state checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
