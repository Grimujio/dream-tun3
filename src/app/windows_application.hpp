#pragma once

#include <windows.h>
#include "tt/app/keyboard.hpp"
#include "tt/app/frame_pacer.hpp"
#include "tt/core/save_file.hpp"
#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "../platform/win32_audio.hpp"
#include "../platform/win32_client_surface.hpp"
#include "title_screen.hpp"
#include <chrono>
#include <future>

class WindowsApplication {
    tt::Content content;
    tt::WorldSaveSlots slots;
    TitleScreen title;
    std::unique_ptr<tt::WorldSession> world;
    NativeAudioDevice audio;
    Win32ClientSurface surface;
    tt::FramePacer pacer;
    tt::KeyboardBindings keyboard;
    tt::BattleDifficulty difficulty=tt::BattleDifficulty::Easy;
    std::vector<tt::PlaybackRequest> pending{tt::MusicId::Title};
    bool recordsFromTitle=false,suppressConfirm=false,muted=false;
    unsigned slot=0;
    HWND currentWindow=nullptr;
    std::future<std::unique_ptr<tt::WorldSession>> preparedWorld;
    std::future<std::unique_ptr<tt::WorldSession>> pendingLoad;
    bool loadBlackPresented=false;
    std::future<std::array<tt::RecordPreview,3>> preparedPreviews;
    std::array<tt::RecordPreview,3> recordPreviews{};
    uint64_t previewRevision=0,previewReadRevision=0;
    bool haveRecordPreviews=false;
    std::optional<bool> requestedStart;
    void collect(){if(world){auto requests=world->drainAudio();pending.insert(pending.end(),requests.begin(),requests.end());}}
    void prepareRecordPreviews(){
        if(preparedPreviews.valid())return;
        previewReadRevision=previewRevision;
        preparedPreviews=std::async(std::launch::async,[this]{return slots.previews();});
    }
    void collectRecordPreviews(){
        using namespace std::chrono_literals;
        if(!preparedPreviews.valid()||preparedPreviews.wait_for(0ms)!=std::future_status::ready)return;
        auto loaded=preparedPreviews.get();
        if(previewReadRevision==previewRevision){recordPreviews=std::move(loaded);haveRecordPreviews=true;}
        else {prepareRecordPreviews();return;}
        if(world&&world->interaction().kind==tt::WorldInteractionKind::Menu&&tt::isRecordPage(world->fieldInteraction().menuState().page))
            world->setRecordPreviews(recordPreviews);
    }
    void prepareStart(){
        if(!haveRecordPreviews)prepareRecordPreviews();
        if(!preparedWorld.valid())preparedWorld=std::async(std::launch::async,[this]{
            auto candidate=std::make_unique<tt::WorldSession>(content);candidate->newGame();candidate->render();return candidate;
        });
    }
    void completeStart(){
        using namespace std::chrono_literals;
        collectRecordPreviews();
        if(!requestedStart||preparedWorld.wait_for(0ms)!=std::future_status::ready
           ||(*requestedStart&&!haveRecordPreviews))return;
        auto candidate=preparedWorld.get();const bool records=*requestedStart;
        candidate->setBattleDifficulty(difficulty);
        if(records){candidate->openLoadRecords();candidate->setRecordPreviews(recordPreviews);}
        audio.stop();pending.clear();world=std::move(candidate);recordsFromTitle=records;
        requestedStart.reset();suppressConfirm=true;pacer.reset();
    }
    void start(bool records=false){
        if(requestedStart)return;
        prepareStart();requestedStart=records;
        completeStart();
    }
    void returnToTitle(){
        world.reset();recordsFromTitle=false;title.showMenu(1);suppressConfirm=true;audio.stop();pending={tt::MusicId::Title};
        haveRecordPreviews=false;
        prepareStart();
    }
    void stepWorld(tt::InputActions held){
        world->step(held);
        if(recordsFromTitle&&world->fieldInteraction().menuState().page==tt::MenuPage::Root)returnToTitle();
        recordIO();
        collect();
    }
    bool saveSlot(){
        try{
            slots.save(slot,*world);++previewRevision;
            recordPreviews[slot]={true,world->observe().at("frame"),world->party().snapshot().formation};
            haveRecordPreviews=true;
            world->setRecordPreviews(recordPreviews);world->recordFeedback(true,"已保存");return true;
        }
        catch(const tt::SaveError& e){world->recordFeedback(false,e.detail());return false;}
    }
    bool loadSlot(bool emptyStartsNewGame=false){
        if(pendingLoad.valid())return false;
        loadBlackPresented=false;
        pendingLoad=std::async(std::launch::async,[this,selected=slot,emptyStartsNewGame]{return slots.load(selected,emptyStartsNewGame);});
        suppressConfirm=true;return true;
    }
    void completeLoad(){
        using namespace std::chrono_literals;
        if(!pendingLoad.valid()||!loadBlackPresented||pendingLoad.wait_for(0ms)!=std::future_status::ready)return;
        try{
            auto next=pendingLoad.get();
            next->setBattleDifficulty(difficulty);
            audio.stop();pending.clear();world=std::move(next);recordsFromTitle=false;suppressConfirm=true;pacer.reset();
            world->recordFeedback(true,"已读取");collect();
            if(currentWindow)SetWindowTextW(currentWindow,L"吞食天地 III · 已读取");
        }catch(const tt::SaveError& e){
            if(world)world->recordFeedback(false,e.detail());
            collect();
            pacer.reset();suppressConfirm=true;
            if(currentWindow)SetWindowTextW(currentWindow,L"吞食天地 III · 无法读取该存档");
        }
        if(currentWindow)InvalidateRect(currentWindow,nullptr,FALSE);
    }
    void recordIO(){
        collectRecordPreviews();
        if(!world)return;
        if(const auto request=world->takeRecordRequest()){
            slot=request->slot;
            const bool saved=request->action==tt::RecordAction::Save;
            const bool success=saved?saveSlot():loadSlot(recordsFromTitle);
            if(currentWindow)SetWindowTextW(currentWindow,success?(saved?L"吞食天地 III · 已保存":L"吞食天地 III · 正在载入"):(saved?L"吞食天地 III · 当前无法保存":L"吞食天地 III · 无法读取该存档"));
        }
        if(world->interaction().kind==tt::WorldInteractionKind::Menu&&tt::isRecordPage(world->fieldInteraction().menuState().page)&&!world->fieldInteraction().menuState().recordPreviewsLoaded)
            world->setRecordPreviews(recordPreviews);
    }
public:
    WindowsApplication(const tt::fs::path& contentRoot,const tt::fs::path& saveDirectory,
                       const tt::fs::path& checkpoint={})
        :content(contentRoot),slots(content,saveDirectory),title(tt::ResourceBundle(content)),audio(tt::ResourceBundle(content)){
        prepareRecordPreviews();
        if(checkpoint.empty())prepareStart();
        else {
            world=tt::WorldSession::fromSave(content,checkpoint);
            pending.clear();suppressConfirm=true;
        }
    }
    const TitleScreen& titleScreen() const {return title;}
    const tt::WorldSession* session() const {return world.get();}
    const NativeAudioDevice& audioDevice() const {return audio;}
    bool loading() const {return pendingLoad.valid();}
    std::vector<uint32_t> render(){return loading()?std::vector<uint32_t>(320*224,0):world?world->render():title.render();}
    const tt::KeyboardBindings& bindings() const {return keyboard;}
    void setBindings(const tt::KeyboardBindings& bindings){keyboard=bindings;}
    tt::BattleDifficulty battleDifficulty() const {return difficulty;}
    void setDifficulty(tt::BattleDifficulty mode){difficulty=mode;if(world)world->setBattleDifficulty(mode);}
    unsigned audioVolume() const {return audio.volume();}
    void setVolume(unsigned percent){audio.setVolume(percent);}
    void key(unsigned code){
        using tt::KeyAction;
        if(keyboard.matches(KeyAction::Mute,code)){muted=!muted;return;}
        if(requestedStart||pendingLoad.valid())return;
        if(!world){
            if(title.attracting()){if(keyboard.titleConfirm(code))title.activateMenu();return;}
            if(title.transitioning())return;
            if(keyboard.matches(KeyAction::North,code)){title.noteMenuInput();title.choice=0;}
            else if(keyboard.matches(KeyAction::South,code)){title.noteMenuInput();title.choice=1;}
            else if(keyboard.titleConfirm(code))start(title.choice==1);
            else if(keyboard.matches(KeyAction::Cancel,code))title.resetAttract();
        }else if(keyboard.matches(KeyAction::Restart,code)
                 ||(world->finished()&&keyboard.matches(KeyAction::Confirm,code)))start();
        else if(world->canSave()){
            if(keyboard.matches(KeyAction::Save,code)){world->openRecords(tt::RecordAction::Save);recordIO();}
            else if(keyboard.matches(KeyAction::Load,code)){world->openRecords(tt::RecordAction::Load);recordIO();}
        }
    }
    void click(int x,int y,int width,int height){
        if(world||requestedStart||!clientToGame(x,y,width,height))return;
        if(title.attracting())title.activateMenu();else if(title.menuReady()&&y>=132&&y<166){title.choice=y<149?0:1;start(title.choice==1);}
    }
    void paint(HWND window,HDC target){
        RECT bounds{};GetClientRect(window,&bounds);
        const auto image=render();
        const auto interaction=world&&!loading()?world->interaction().kind:tt::WorldInteractionKind::None;
        // The original menu and shop planes draw a centered 256-pixel image in the 320-pixel frame.
        const bool menuPlane=interaction==tt::WorldInteractionKind::Menu||interaction==tt::WorldInteractionKind::Shop;
        surface.present(target,bounds.right,bounds.bottom,nullptr,320,224,&image,menuPlane?256:320);
        if(pendingLoad.valid())loadBlackPresented=true;
    }
    void focus(bool active){pacer.reset();if(!active)audio.pump(pending,false,muted,false);}
    unsigned tick(HWND window,uint64_t timestamp,bool enabled,tt::InputActions held){
        currentWindow=window;
        completeStart();
        completeLoad();
        if(loading()){
            audio.pump(pending,false,muted,false);
            return 0;
        }
        const unsigned count=pacer.due(timestamp,enabled);
        if(suppressConfirm){
            if(!held.any(tt::battleConfirmActions))suppressConfirm=false;
            held=held.without(tt::battleConfirmActions);
        }
        for(unsigned i=0;i<count;++i){
            if(!requestedStart){
                if(world)stepWorld(held);
                else title.advance();
            }
            if(loading()){
                audio.pump(pending,false,muted,false);
                return i+1;
            }
            audio.pump(pending,enabled,muted);
        }
        if(!count)audio.pump(pending,enabled,muted,false);
        return count;
    }
};
