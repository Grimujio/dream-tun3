#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include "windows_application.hpp"
#include "../platform/win32_frame_timer.hpp"
#include "../platform/game_preferences.hpp"
#include "tt/platform/crash_report.hpp"
#include <chrono>

namespace {
struct Options {tt::fs::path content,saves,load;};
tt::fs::path crashDirectory;
std::wstring wide(const std::string& s){
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    std::wstring result(size_t(count),L' ');if(count)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),result.data(),count);return result;
}
tt::fs::path reportDirectory() {
    try {
        return windowsExecutableDirectory();
    } catch(...) { return tt::fs::temp_directory_path(); }
}
uint64_t now(){return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
Options options(){
    Options result;int count=0;auto** args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)throw std::runtime_error("Cannot read startup arguments");
    std::vector<std::wstring> values;for(int i=1;i<count;++i)values.emplace_back(args[i]);LocalFree(args);
    for(size_t i=0;i<values.size();++i){const auto& arg=values[i];
        if(arg==L"--content"||arg==L"--load"){
            if(++i==values.size())throw std::runtime_error("Missing startup path");
            (arg==L"--content"?result.content:result.load)=tt::fs::path(values[i]);
        }else throw std::runtime_error("Unknown startup argument");
    }
    const auto base=windowsExecutableDirectory();result.saves=base;
    if(result.content.empty())result.content=base/"content";
    result.content=tt::fs::absolute(result.content);
    return result;
}
WindowsApplication* active=nullptr;
int exitCode=0;
LRESULT CALLBACK procedure(HWND window,UINT message,WPARAM wp,LPARAM lp){
    try{switch(message){
    case WM_GETMINMAXINFO:{
        RECT minimum{0,0,320,224};AdjustWindowRect(&minimum,DWORD(GetWindowLongW(window,GWL_STYLE)),FALSE);
        auto* limits=reinterpret_cast<MINMAXINFO*>(lp);
        limits->ptMinTrackSize={minimum.right-minimum.left,minimum.bottom-minimum.top};return 0;}
    case WM_SIZE:InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_KEYDOWN:if(!(lp&(1L<<30)))active->key(unsigned(wp));InvalidateRect(window,nullptr,FALSE);return 0;
    case WM_LBUTTONDOWN:{RECT r{};GetClientRect(window,&r);active->click(GET_X_LPARAM(lp),GET_Y_LPARAM(lp),r.right,r.bottom);InvalidateRect(window,nullptr,FALSE);return 0;}
    case WM_ACTIVATEAPP:active->focus(wp!=0);return 0;
    case WM_TIMER:{
        const auto down=[](int code){return (GetAsyncKeyState(code)&0x8000)!=0;};
        const auto count=active->tick(window,now(),GetForegroundWindow()==window,
                                      active->bindings().actions(down));
        if(count||active->loading())InvalidateRect(window,nullptr,FALSE);
        return 0;}
    case WM_PAINT:{PAINTSTRUCT paint;HDC dc=BeginPaint(window,&paint);try{active->paint(window,dc);}catch(...){EndPaint(window,&paint);throw;}EndPaint(window,&paint);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_DESTROY:PostQuitMessage(exitCode);return 0;
    }
    } catch(const std::exception& e) {
        exitCode = 1;
        tt::platform::writeCrashReport(crashDirectory, "window-procedure", 0, nullptr, e.what());
        MessageBoxW(window, wide(e.what()).c_str(), L"吞食天地 III", MB_OK | MB_ICONERROR);
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window,message,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){
    crashDirectory = reportDirectory();
    tt::platform::installCrashReporter(crashDirectory);
    try{
        const auto config=options();bool dpiAware=false;
        if(HMODULE user32=GetModuleHandleW(L"user32.dll")){
            auto entry=reinterpret_cast<void*>(GetProcAddress(user32,"SetProcessDpiAwarenessContext"));
            auto setDpi=reinterpret_cast<BOOL(WINAPI*)(long long)>(entry);dpiAware=entry&&setDpi&&setDpi(-4);
        }
        if(!dpiAware)SetProcessDPIAware();
        WindowsApplication app(config.content,config.saves,config.load);active=&app;
        const auto prefs=loadGamePreferences(config.saves/gameSettingsFilename);
        app.setBindings(prefs.bindings);
        app.setGamepadBindings(prefs.gamepad);
        app.setDifficulty(prefs.difficulty);
        app.setVolume(prefs.volume);
        WNDCLASSW cls{};cls.lpfnWndProc=procedure;cls.hInstance=instance;cls.lpszClassName=L"TunshiRefactored";cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if(!RegisterClassW(&cls))throw std::runtime_error("Cannot register game window");
        constexpr DWORD style=WS_OVERLAPPEDWINDOW;
        constexpr int gameScale=4;
        RECT rect{0,0,320*gameScale,224*gameScale};AdjustWindowRect(&rect,style,FALSE);
        HWND window=CreateWindowW(cls.lpszClassName,L"吞食天地 III",style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
        if(!window)throw std::runtime_error("Cannot create game window");
        ShowWindow(window,show);
        Win32FrameTimer timer;HANDLE wake=timer.handle();MSG message{};bool quit=false;
        while(!quit){const DWORD ready=MsgWaitForMultipleObjects(1,&wake,FALSE,INFINITE,QS_ALLINPUT);
            if(ready==WAIT_OBJECT_0)SendMessageW(window,WM_TIMER,1,0);
            else if(ready!=WAIT_OBJECT_0+1)throw std::runtime_error("Game message wait failed");
            while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){if(message.message==WM_QUIT){quit=true;break;}TranslateMessage(&message);DispatchMessageW(&message);}
        }
        return exitCode;
    }catch(const std::exception& e){
        tt::platform::writeCrashReport(crashDirectory, "startup", 0, nullptr, e.what());
        MessageBoxW(nullptr,wide(e.what()).c_str(),L"Tunshi startup error",MB_OK|MB_ICONERROR);
        return 1;
    }
}
