#include <windows.h>
#include "tt/app/keyboard.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/app/frame_pacer.hpp"
#include "../platform/win32_audio.hpp"
#include "../platform/win32_client_surface.hpp"
#include "../platform/win32_frame_timer.hpp"
#include "../platform/title_screen.hpp"
#include <chrono>
#include <fstream>
#include <future>

namespace {
enum class Smoke {None,World,Opening,Audio,Records,Load,Startup};
struct Options {tt::fs::path content,output,saves,load;Smoke smoke=Smoke::None;};
std::wstring wide(const std::string& s){
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    std::wstring result(size_t(count),L' ');if(count)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),result.data(),count);return result;
}
uint64_t now(){return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
Options options(){
    Options result;int count=0;auto** args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)throw std::runtime_error("Cannot read startup arguments");
    std::vector<std::wstring> values;for(int i=1;i<count;++i)values.emplace_back(args[i]);LocalFree(args);
    for(size_t i=0;i<values.size();++i){const auto& arg=values[i];
        if(arg==L"--smoke")result.smoke=Smoke::World;
        else if(arg==L"--smoke-opening")result.smoke=Smoke::Opening;
        else if(arg==L"--smoke-audio")result.smoke=Smoke::Audio;
        else if(arg==L"--smoke-records")result.smoke=Smoke::Records;
        else if(arg==L"--smoke-load")result.smoke=Smoke::Load;
        else if(arg==L"--smoke-startup")result.smoke=Smoke::Startup;
        else if(arg==L"--content"||arg==L"--output-dir"||arg==L"--load"){
            if(++i==values.size())throw std::runtime_error("Missing startup path");
            (arg==L"--content"?result.content:arg==L"--output-dir"?result.output:result.load)=tt::fs::path(values[i]);
        }else throw std::runtime_error("Unknown startup argument");
    }
    wchar_t executable[32768]{};const auto length=GetModuleFileNameW(nullptr,executable,32768);
    if(!length||length==32768)throw std::runtime_error("Cannot locate game directory");
    const auto base=tt::fs::path(executable).parent_path();result.saves=base;
    if(result.content.empty()){
        result.content=base/"content";
        if(!tt::fs::exists(result.content/"build-manifest.json"))result.content=base.parent_path()/"content";
    }
    result.content=tt::fs::absolute(result.content);
    if(result.smoke==Smoke::Load&&result.load.empty())throw std::runtime_error("--smoke-load requires --load");
    if(result.smoke!=Smoke::None){
        if(result.output.empty())throw std::runtime_error("Smoke checks require --output-dir");
        result.output=tt::fs::absolute(result.output);tt::fs::create_directories(result.output);
        result.saves=result.output;
    }
    return result;
}
class Application {
    const Options config;
    tt::Content content;
    tt::WorldSaveSlots slots;
    TitleScreen title;
    std::unique_ptr<tt::WorldSession> world;
    NativeAudioDevice audio;
    Win32ClientSurface surface;
    tt::FramePacer pacer;
    std::vector<uint16_t> pending{10};
    bool recordsFromTitle=false,suppressConfirm=false,muted=false,pauseVerified=false;
    uint64_t pauseUntil=0,pauseSample=0,pauseDelta=0,started=0;
    unsigned frames=0;
    unsigned slot=0;
    unsigned startupPhase=0;
    HWND currentWindow=nullptr;
    tt::Json report=tt::Json::object();
    std::future<std::unique_ptr<tt::WorldSession>> preparedWorld;
    std::future<std::unique_ptr<tt::WorldSession>> pendingLoad;
    bool loadBlackPresented=false,loadSucceeded=false;
    std::future<std::array<tt::RecordPreview,3>> preparedPreviews;
    std::array<tt::RecordPreview,3> recordPreviews{};
    uint64_t previewRevision=0,previewReadRevision=0;
    bool haveRecordPreviews=false;
    std::optional<bool> requestedStart;
    void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
    void collect(){if(world){auto requests=world->drainSounds();pending.insert(pending.end(),requests.begin(),requests.end());}}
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
        if(records){candidate->openLoadRecords();candidate->setRecordPreviews(recordPreviews);}
        audio.stop();pending.clear();world=std::move(candidate);recordsFromTitle=records;
        requestedStart.reset();suppressConfirm=true;pacer.reset();
    }
    void start(bool records=false){
        if(requestedStart)return;
        prepareStart();requestedStart=records;
        if(config.smoke!=Smoke::None&&config.smoke!=Smoke::Startup){preparedWorld.wait();if(records&&preparedPreviews.valid())preparedPreviews.wait();}
        completeStart();
    }
    void returnToTitle(){
        world.reset();recordsFromTitle=false;title.showMenu(1);suppressConfirm=true;audio.stop();pending={10};
        haveRecordPreviews=false;
        prepareStart();
    }
    void stepWorld(tt::InputActions held){
        world->step(held);require(world->failure().empty(),world->failure().c_str());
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
        catch(const std::exception& e){world->recordFeedback(false,e.what());return false;}
    }
    bool loadSlot(bool emptyStartsNewGame=false){
        if(pendingLoad.valid())return false;
        loadBlackPresented=loadSucceeded=false;
        pendingLoad=std::async(std::launch::async,[this,selected=slot,emptyStartsNewGame]{return slots.load(selected,emptyStartsNewGame);});
        suppressConfirm=true;return true;
    }
    void completeLoad(){
        using namespace std::chrono_literals;
        if(!pendingLoad.valid()||!loadBlackPresented||pendingLoad.wait_for(0ms)!=std::future_status::ready)return;
        try{
            auto next=pendingLoad.get();
            audio.stop();pending.clear();world=std::move(next);recordsFromTitle=false;suppressConfirm=true;pacer.reset();
            world->recordFeedback(true,"已读取");loadSucceeded=true;collect();
            if(currentWindow)SetWindowTextW(currentWindow,L"吞食天地 III · 已读取");
        }catch(const std::exception& e){
            if(world)world->recordFeedback(false,e.what());collect();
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
    std::vector<uint32_t> pixels(){return pendingLoad.valid()?std::vector<uint32_t>(320*224,0):world?world->render():title.render();}
    void capture(const char* name){
        const auto image=pixels();std::ofstream out(config.output/name,std::ios::binary);out<<"P6\n320 224\n255\n";
        for(auto pixel:image)for(unsigned shift:{16u,8u,0u})out.put(char(pixel>>shift));
        require(bool(out),"Cannot write smoke image");
    }
    void finish(HWND window){
        report["passed"]=true;report["simulation_frames"]=frames;report["real_user_saves_used"]=false;
        report["device_available"]=audio.available();report["audio_frames_rendered"]=audio.framesRendered();
        report["blocks_submitted"]=audio.blocksSubmitted();report["device_played_samples"]=audio.playedSamples();
        report["effect_requests"]=audio.soundCommandsSubmitted();report["backpressure_resets"]=audio.overflowResets();report["pcm_writes"]=audio.pcmWrites();
        report["record_io_complete"]=true;report["full_game_verified"]=false;
        if(world)report["world"]=world->observe();
        writeReport();DestroyWindow(window);
    }
    void openingSmoke(HWND window){
        for(auto tick:{900u,3000u,90u}){
            title.resetAttract();for(unsigned i=0;i<tick;++i)title.advance();
            capture(("attract-"+std::to_string(tick)+".ppm").c_str());
        }
        key(VK_RETURN);require(title.transitioning(),"Title did not begin its menu transition");
        for(unsigned frame=1;frame<=60;++frame){
            title.advance();
            if(frame==14||frame==48){const auto pixels=title.render();require(std::all_of(pixels.begin(),pixels.end(),[](uint32_t pixel){return pixel==0;}),"Title black interval differs");}
            if(frame==14||frame==49||frame==60)capture(("title-transition-"+std::to_string(frame)+".ppm").c_str());
            if(frame<60)require(title.transitioning(),"Title menu became ready early");
        }
        require(title.menuReady(),"Title menu was not ready at frame 60");
        for(unsigned frame=0;frame<599;++frame){
            title.advance();
            require(title.menuReady(),"Title menu returned to attract before the idle timeout");
        }
        title.noteMenuInput();
        for(unsigned frame=0;frame<599;++frame){
            title.advance();
            require(title.menuReady(),"Title input did not reset the attract timer");
        }
        title.advance();
        require(title.attracting(),"Title menu did not return to the attract animation");
        capture("title-menu-idle-return.ppm");
        title.activateMenu();
        for(unsigned frame=1;frame<=60;++frame)title.advance();
        require(title.menuReady(),"Title did not return from attract after idle");
        title.choice=1;capture("title-continue.ppm");key(VK_RETURN);
        require(world&&recordsFromTitle&&world->fieldInteraction().menuState().page==tt::MenuPage::LoadRecords&&world->fieldInteraction().menuState().row==0,"Continue did not open the first load slot");capture("title-records.ppm");
        stepWorld(tt::InputAction::Cancel);require(!world&&title.menuReady()&&title.choice==1,"Record cancellation did not return to title");
        title.choice=0;capture("title-start.ppm");key(VK_RETURN);require(world&&!recordsFromTitle,"Start did not open world");
        for(unsigned i=0;i<120;++i)stepWorld(tt::InputActions{});capture("title-start-world.ppm");
        report["title_continue_cancel_start_verified"]=true;
        report["title_idle_attract_return_verified"]=true;finish(window);
    }
    void recordsSmoke(HWND window){
        require(world&&world->freeToMove(),"Record smoke has not reached stable field");
        auto tap=[&](tt::InputAction key){stepWorld(tt::InputActions{});stepWorld(key);};
        auto finishLoad=[&]{
            require(pendingLoad.valid(),"Load was not started asynchronously");
            const auto* prior=world.get();completeLoad();
            require(world.get()==prior&&pendingLoad.valid(),"Load skipped the black presentation barrier");
            const auto image=pixels();require(std::all_of(image.begin(),image.end(),[](uint32_t p){return p==0;}),"Load did not present black");
            InvalidateRect(window,nullptr,FALSE);SendMessageW(window,WM_PAINT,0,0);
            require(loadBlackPresented,"Load did not paint the transition frame");
            pendingLoad.wait();completeLoad();
        };
        tap(tt::InputAction::Menu);for(unsigned i=0;i<8;++i)tap(tt::InputAction::South);
        const auto beforeMenu=now();tap(tt::InputAction::Confirm);
        report["records_menu_open_ns"]=now()-beforeMenu;
        require(now()-beforeMenu<100000000&&world->fieldInteraction().menuState().recordPreviewsLoaded,
                "Game menu save entry blocked or did not publish cached previews");
        tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);
        for(unsigned index=0;index<3;++index){
            const auto beforeOpen=now();
            key(VK_F5,window);
            require(now()-beforeOpen<100000000,"Opening save slots blocked the UI");
            require(world->fieldInteraction().menuState().stage==tt::MenuStage::List,"F5 bypassed slot selection");
            for(unsigned i=0;i<index;++i)tap(tt::InputAction::South);
            tap(tt::InputAction::Confirm);require(slot==index&&tt::fs::exists(slots.path(index)),"Save did not use selected slot");
            const auto& preview=world->fieldInteraction().menuState().recordPreviews[index];
            require(preview.valid&&preview.frames==world->observe().at("frame")&&preview.party==world->party().snapshot().formation,
                    "Saving did not immediately refresh the displayed slot");
            key(VK_F9,window);for(unsigned i=0;i<index;++i)tap(tt::InputAction::South);
            const auto beforeLoad=now();tap(tt::InputAction::Confirm);const auto submission=now()-beforeLoad;
            report["load_submit_ns"].push_back(submission);require(submission<100000000,"Load confirmation blocked the UI");
            finishLoad();require(loadSucceeded,"Selected slot failed to load");
            require(world->freeToMove(),"Selected slot did not restore field control");
        }
        key(VK_F5,window);capture("records-three-slots.ppm");
        for(const auto& preview:world->fieldInteraction().menuState().recordPreviews)require(preview.valid,"Slot preview missing");
        tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);tap(tt::InputAction::Cancel);
        slot=2;{std::ofstream out(slots.path(slot));out<<"invalid";}
        const auto* published=world.get();require(loadSlot(),"Corrupt-slot load was not queued");finishLoad();
        require(!loadSucceeded&&world.get()==published,"Bad slot replaced the active session");
        returnToTitle();title.choice=1;key(VK_RETURN);
        require(world&&recordsFromTitle&&world->fieldInteraction().menuState().recordPreviews[0].valid,"Continue bypassed the slot screen or reused stale previews");capture("continue-three-slots.ppm");
        tap(tt::InputAction::Confirm);finishLoad();require(loadSucceeded&&world&&!recordsFromTitle&&world->freeToMove(),"Continue did not load selected slot");
        report["three_slots_save_load_continue_and_corruption_verified"]=true;
        report["black_transition_before_async_load_verified"]=true;
        report["nonblocking_records_entry_and_live_preview_verified"]=true;finish(window);
    }
    void audioSmoke(HWND window,uint64_t timestamp){
        if(pauseUntil){
            pacer.due(timestamp,false);audio.pump(pending,false,muted,false);
            if(timestamp<pauseUntil)return;
            const auto current=audio.playedSamples();pauseDelta=current>=pauseSample?current-pauseSample:UINT64_MAX;
            require(pauseDelta<=735&&pending==std::vector<uint16_t>{0x8077},"Pause advanced audio or consumed queued effects");
            pauseVerified=true;pauseUntil=0;pacer.reset();return;
        }
        for(unsigned i=0,count=pacer.due(timestamp,true);i<count;++i){
            if(!frames){started=timestamp;pending={4,0x8077,0x809f};}
            if(frames==10)pending.push_back(0x13);
            if(frames==20||frames==40)muted=!muted;
            audio.pump(pending,true,muted);const auto rendered=audio.framesRendered();
            audio.pump(pending,true,muted,false);require(audio.framesRendered()==rendered,"Idle pump rendered an extra block");
            ++frames;
            if(frames==30){audio.pump(pending,false,muted,false);pauseSample=audio.playedSamples();pending.push_back(0x8077);pauseUntil=timestamp+150000000;return;}
            if(frames==60){
                require(audio.available()&&audio.framesRendered()==60&&audio.playedSamples()&&pauseVerified,"Timed device playback check failed");
                report["pause_verified"]=pauseVerified;report["pause_sample_delta"]=pauseDelta;report["elapsed_nanoseconds"]=timestamp-started;finish(window);return;
            }
        }
    }
public:
    int exitCode=0;
    explicit Application(Options opts):config(std::move(opts)),content(config.content),slots(content,config.saves),title(config.content),audio(config.content){
        prepareRecordPreviews();
        if(!config.load.empty()){world=tt::WorldSession::fromSave(content,config.load);pending.clear();suppressConfirm=true;}
        else if(config.smoke==Smoke::World||config.smoke==Smoke::Records)start();
        else prepareStart();
    }
    void writeReport(){if(config.smoke!=Smoke::None){std::ofstream out(config.output/"report.json");out<<report.dump(2)<<'\n';}}
    void fail(HWND window,const std::exception& e){
        exitCode=1;report["passed"]=false;report["error"]=e.what();writeReport();
        if(config.smoke==Smoke::None)MessageBoxW(window,wide(e.what()).c_str(),L"吞食天地 III",MB_OK|MB_ICONERROR);
        if(window)DestroyWindow(window);
    }
    void key(WPARAM code,HWND window=nullptr){
        if(code==VK_F10){muted=!muted;return;}
        if(requestedStart||pendingLoad.valid())return;
        if(!world){
            if(title.attracting()){if(tt::KeyboardBindings::titleConfirm(unsigned(code)))title.activateMenu();return;}
            if(title.transitioning())return;
            if(code==VK_UP||code=='W'){title.noteMenuInput();title.choice=0;}
            else if(code==VK_DOWN||code=='S'){title.noteMenuInput();title.choice=1;}
            else if(tt::KeyboardBindings::titleConfirm(unsigned(code)))start(title.choice==1);
            else if(tt::KeyboardBindings::titleCancel(unsigned(code)))title.resetAttract();
        }else if(code==VK_F1||(world->finished()&&(code==VK_RETURN||code=='J')))start();
        else if((code==VK_F5||code==VK_F9)&&world->canSave()){
            world->openRecords(code==VK_F5?tt::RecordAction::Save:tt::RecordAction::Load);recordIO();
        }
    }
    void click(int x,int y,int width,int height){
        if(world||requestedStart)return;const int scale=std::max(1,std::min(width/320,height/224));
        x=(x-(width-320*scale)/2)/scale;y=(y-(height-224*scale)/2)/scale;
        if(x<0||x>=320||y<0||y>=224)return;
        if(title.attracting())title.activateMenu();else if(title.menuReady()&&y>=132&&y<166){title.choice=y<149?0:1;start(title.choice==1);}
    }
    void paint(HWND window,HDC target){RECT bounds{};GetClientRect(window,&bounds);const auto image=pixels();surface.present(target,bounds.right,bounds.bottom,nullptr,320,224,&image);if(pendingLoad.valid())loadBlackPresented=true;}
    void focus(bool active){pacer.reset();if(!active)audio.pump(pending,false,muted,false);}
    void tick(HWND window){
        currentWindow=window;
        completeStart();
        completeLoad();
        if(pendingLoad.valid()){audio.pump(pending,false,muted,false);InvalidateRect(window,nullptr,FALSE);return;}
        const auto timestamp=now();if(config.smoke==Smoke::Audio){audioSmoke(window,timestamp);return;}
        const bool enabled=config.smoke!=Smoke::None||GetForegroundWindow()==window;
        const unsigned count=config.smoke!=Smoke::None?1:pacer.due(timestamp,enabled);
        auto down=[](int code){return (GetAsyncKeyState(code)&0x8000)!=0;};
        auto held=tt::KeyboardBindings::actions(down);
        if(suppressConfirm){if(!held.any(tt::battleConfirmActions)&&!down(VK_SPACE))suppressConfirm=false;held=held.without(tt::battleConfirmActions);}
        for(unsigned i=0;i<count;++i){
            if(config.smoke==Smoke::World||config.smoke==Smoke::Records)held=frames%17==0?tt::InputAction::Confirm:tt::InputActions{};
            else if(config.smoke!=Smoke::None)held={};
            if(!requestedStart){if(world)stepWorld(held);else title.advance();}
            if(pendingLoad.valid()){audio.pump(pending,false,muted,false);InvalidateRect(window,nullptr,FALSE);return;}
            audio.pump(pending,enabled,muted);++frames;
            if(config.smoke==Smoke::Startup){
                if(startupPhase==0||(startupPhase==1&&world)){
                    if(startupPhase==1)returnToTitle();
                    title.showMenu(startupPhase);const auto before=now();key(VK_RETURN);
                    const auto latency=now()-before;
                    report[startupPhase?"continue_input_ns":"start_input_ns"]=latency;
                    require(latency<100000000,"Title input blocked on session preparation");++startupPhase;
                }else if(startupPhase==2&&world){
                    require(recordsFromTitle&&world->fieldInteraction().menuState().page==tt::MenuPage::LoadRecords,
                            "Asynchronous continue did not publish the records page");
                    report["asynchronous_start_and_continue_verified"]=true;finish(window);return;
                }
            }
            if(config.smoke==Smoke::Opening&&frames==2){openingSmoke(window);return;}
            if(config.smoke==Smoke::Load&&frames==2){require(world&&world->freeToMove(),"Startup checkpoint did not restore field control");capture("startup-load.ppm");report["startup_checkpoint_loaded"]=true;finish(window);return;}
            if(config.smoke==Smoke::Records&&frames==2000){recordsSmoke(window);return;}
            if(config.smoke==Smoke::World){
                if(frames==400)capture("dialogue.ppm");
                if(frames==2000){
                    require(world&&world->freeToMove(),"Opening did not reach normal field control");capture("field.ppm");
                    const auto before=world->observe();const auto image=world->render();
                    for(unsigned j=0;j<30;++j)require(world->render()==image&&world->observe()==before,"Repaint changed world state");
                    world->step(tt::InputActions{});world->step(tt::InputAction::Menu);require(world->interaction().kind==tt::WorldInteractionKind::Menu,"Keyboard menu did not open");capture("menu.ppm");
                    world->step(tt::InputActions{});world->step(tt::InputAction::Cancel);require(world->freeToMove(),"Keyboard menu did not close");
                    report["opening_and_menu_verified"]=true;report["paint_only_checks"]=30;finish(window);return;
                }
            }
        }
        if(!count)audio.pump(pending,enabled,muted,false);
        if(count)InvalidateRect(window,nullptr,FALSE);
    }
};
Application* active=nullptr;
LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM wp,LPARAM lp){
    try{switch(message){
    case WM_GETMINMAXINFO:{
        RECT minimum{0,0,320,224};AdjustWindowRect(&minimum,DWORD(GetWindowLongW(window,GWL_STYLE)),FALSE);
        auto* limits=reinterpret_cast<MINMAXINFO*>(lp);
        limits->ptMinTrackSize={minimum.right-minimum.left,minimum.bottom-minimum.top};return 0;}
    case WM_SIZE:InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_KEYDOWN:active->key(wp,window);InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_LBUTTONDOWN:{RECT r{};GetClientRect(window,&r);active->click(GET_X_LPARAM(lp),GET_Y_LPARAM(lp),r.right,r.bottom);InvalidateRect(window,nullptr,FALSE);return 0;}
    case WM_ACTIVATEAPP:active->focus(wp!=0);return 0;
    case WM_TIMER:active->tick(window);return 0;
    case WM_PAINT:{PAINTSTRUCT paint;HDC dc=BeginPaint(window,&paint);try{active->paint(window,dc);}catch(...){EndPaint(window,&paint);throw;}EndPaint(window,&paint);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_DESTROY:PostQuitMessage(active->exitCode);return 0;
    }}catch(const std::exception& e){active->fail(window,e);return 0;}
    return DefWindowProcW(window,message,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){
    Options config;
    try{
        config=options();bool dpiAware=false;
        if(HMODULE user32=GetModuleHandleW(L"user32.dll")){
            auto entry=reinterpret_cast<void*>(GetProcAddress(user32,"SetProcessDpiAwarenessContext"));
            auto setDpi=reinterpret_cast<BOOL(WINAPI*)(long long)>(entry);dpiAware=entry&&setDpi&&setDpi(-4);
        }
        if(!dpiAware)SetProcessDPIAware();Application app(config);active=&app;
        WNDCLASSW cls{};cls.lpfnWndProc=procedure;cls.hInstance=instance;cls.lpszClassName=L"TunshiRefactored";cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClassW(&cls))throw std::runtime_error("Cannot register game window");
        constexpr DWORD style=WS_OVERLAPPEDWINDOW;
        constexpr int gameScale=4;
        RECT rect{0,0,320*gameScale,224*gameScale};AdjustWindowRect(&rect,style,FALSE);
        HWND window=CreateWindowW(cls.lpszClassName,L"吞食天地 III",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
        if(!window)throw std::runtime_error("Cannot create game window");ShowWindow(window,config.smoke==Smoke::None?show:SW_HIDE);
        Win32FrameTimer timer;HANDLE wake=timer.handle();MSG message{};bool quit=false;
        while(!quit){const DWORD ready=MsgWaitForMultipleObjects(1,&wake,FALSE,INFINITE,QS_ALLINPUT);
            if(ready==WAIT_OBJECT_0)SendMessageW(window,WM_TIMER,1,0);
            else if(ready!=WAIT_OBJECT_0+1)throw std::runtime_error("Game message wait failed");
            while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){if(message.message==WM_QUIT){quit=true;break;}TranslateMessage(&message);DispatchMessageW(&message);}
        }
        return app.exitCode;
    }catch(const std::exception& e){
        if(config.smoke!=Smoke::None&&!config.output.empty()){std::ofstream out(config.output/"report.json");out<<tt::Json({{"passed",false},{"error",e.what()}}).dump(2);}
        else MessageBoxW(nullptr,wide(e.what()).c_str(),L"Tunshi startup error",MB_OK|MB_ICONERROR);
        return 1;
    }
}
