#include "tt/render/viewport.hpp"
#include <windows.h>
#include <shellapi.h>
#include "windows_application.hpp"
#include "touch_ui.hpp"
#include "../platform/sdl_client_surface.hpp"
#include "../platform/game_preferences.hpp"
#include "tt/platform/crash_report.hpp"
#include <chrono>
#include <cmath>

namespace {
uint64_t displayRefreshIntervalNs(SDL_Window* window) {
    if(!window) return 0;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if(!display) return 0;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display);
    if(!mode || mode->refresh_rate < 24.0f || mode->refresh_rate > 1000.0f) return 0;
    return uint64_t(std::llround(1.0e9 / double(mode->refresh_rate)));
}
// Snap small DWM VSync wake-up jitter to the active monitor's nominal VBlank
// cadence while gently phase-locking to wall time so scrolling stays uniform.
struct VSyncClockSmoother {
    uint64_t lastRaw = 0;
    uint64_t paced = 0;
    bool active = false;
    void reset() { active = false; }
    uint64_t advance(uint64_t rawNow, bool vsync, uint64_t nominalNs) {
        if(!vsync || !nominalNs || !active || rawNow < lastRaw) {
            lastRaw = rawNow;
            paced = rawNow;
            active = true;
            return rawNow;
        }
        const uint64_t rawDt = rawNow - lastRaw;
        lastRaw = rawNow;
        if(rawDt == 0 || rawDt > nominalNs * 4) {
            paced = rawNow;
            return rawNow;
        }
        const int64_t vblanks = std::llround(double(rawDt) / double(nominalNs));
        const int64_t expected = vblanks * int64_t(nominalNs);
        const int64_t jitter = int64_t(rawDt) - expected;
        const int64_t tolerance = int64_t(nominalNs) * 45 / 100;
        if(vblanks >= 1 && vblanks <= 3 && std::abs(jitter) <= tolerance) {
            uint64_t next = paced + uint64_t(expected);
            const int64_t drift = int64_t(rawNow) - int64_t(next);
            const int64_t maxNudge = std::max<int64_t>(1, int64_t(nominalNs) / 64);
            const int64_t nudge = std::clamp(drift / 8, -maxNudge, maxNudge);
            next = uint64_t(int64_t(next) + nudge);
            if(next < paced) next = paced;
            paced = next;
            return paced;
        }
        paced = rawNow;
        return rawNow;
    }
};
struct Options {
    tt::fs::path content, saves, load;
    tt::fs::path touchUi;
    bool touchUiEnabled = false;
};
tt::fs::path crashDirectory;
std::wstring wide(const std::string& s) {
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    std::wstring result(size_t(count), L' ');
    if(count) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), result.data(), count);
    return result;
}
tt::fs::path reportDirectory() {
    try {
        return windowsExecutableDirectory();
    } catch(...) { return tt::fs::temp_directory_path(); }
}
uint64_t now() {
    return uint64_t(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}
Options options() {
    Options result;
    int count = 0;
    auto** args = CommandLineToArgvW(GetCommandLineW(), &count);
    if(!args) throw std::runtime_error("Cannot read startup arguments");
    std::vector<std::wstring> values;
    for(int i = 1; i < count; ++i) values.emplace_back(args[i]);
    LocalFree(args);
    for(size_t i = 0; i < values.size(); ++i) {
        const auto& arg = values[i];
        if(arg == L"--content" || arg == L"--load") {
            if(++i == values.size()) throw std::runtime_error("Missing startup path");
            (arg == L"--content" ? result.content : result.load) = tt::fs::path(values[i]);
        } else if(arg == L"--touch-ui") {
            result.touchUiEnabled = true;
        } else if(arg == L"--touch-ui-dir") {
            if(++i == values.size()) throw std::runtime_error("Missing startup path");
            result.touchUi = tt::fs::path(values[i]);
        } else
            throw std::runtime_error("Unknown startup argument");
    }
    const auto base = windowsExecutableDirectory();
    result.saves = base;
    if(result.content.empty()) result.content = base / "content";
    result.content = tt::fs::absolute(result.content);
    if(result.touchUiEnabled) {
        // The debug switch reads the authored art from the checkout unless a
        // directory is named explicitly.
        if(result.touchUi.empty()) result.touchUi = tt::fs::current_path() / "editable_assets" / "android";
        result.touchUi = tt::fs::absolute(result.touchUi);
    }
    return result;
}
unsigned scancodeToVk(SDL_Scancode code) {
    if(code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) return unsigned('A') + unsigned(code - SDL_SCANCODE_A);
    if(code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) return unsigned('1') + unsigned(code - SDL_SCANCODE_1);
    if(code == SDL_SCANCODE_0) return unsigned('0');
    if(code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) return unsigned(VK_F1) + unsigned(code - SDL_SCANCODE_F1);
    if(code >= SDL_SCANCODE_F13 && code <= SDL_SCANCODE_F24)
        return unsigned(VK_F13) + unsigned(code - SDL_SCANCODE_F13);
    if(code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9)
        return unsigned(VK_NUMPAD1) + unsigned(code - SDL_SCANCODE_KP_1);
    switch(code) {
    case SDL_SCANCODE_KP_0: return VK_NUMPAD0;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return VK_RETURN;
    case SDL_SCANCODE_ESCAPE: return VK_ESCAPE;
    case SDL_SCANCODE_BACKSPACE: return VK_BACK;
    case SDL_SCANCODE_TAB: return VK_TAB;
    case SDL_SCANCODE_SPACE: return VK_SPACE;
    case SDL_SCANCODE_UP: return VK_UP;
    case SDL_SCANCODE_DOWN: return VK_DOWN;
    case SDL_SCANCODE_LEFT: return VK_LEFT;
    case SDL_SCANCODE_RIGHT: return VK_RIGHT;
    case SDL_SCANCODE_INSERT: return VK_INSERT;
    case SDL_SCANCODE_DELETE: return VK_DELETE;
    case SDL_SCANCODE_HOME: return VK_HOME;
    case SDL_SCANCODE_END: return VK_END;
    case SDL_SCANCODE_PAGEUP: return VK_PRIOR;
    case SDL_SCANCODE_PAGEDOWN: return VK_NEXT;
    case SDL_SCANCODE_KP_MULTIPLY: return VK_MULTIPLY;
    case SDL_SCANCODE_KP_PLUS: return VK_ADD;
    case SDL_SCANCODE_KP_MINUS: return VK_SUBTRACT;
    case SDL_SCANCODE_KP_PERIOD: return VK_DECIMAL;
    case SDL_SCANCODE_KP_DIVIDE: return VK_DIVIDE;
    case SDL_SCANCODE_SEMICOLON: return VK_OEM_1;
    case SDL_SCANCODE_EQUALS: return VK_OEM_PLUS;
    case SDL_SCANCODE_COMMA: return VK_OEM_COMMA;
    case SDL_SCANCODE_MINUS: return VK_OEM_MINUS;
    case SDL_SCANCODE_PERIOD: return VK_OEM_PERIOD;
    case SDL_SCANCODE_SLASH: return VK_OEM_2;
    case SDL_SCANCODE_GRAVE: return VK_OEM_3;
    case SDL_SCANCODE_LEFTBRACKET: return VK_OEM_4;
    case SDL_SCANCODE_BACKSLASH: return VK_OEM_5;
    case SDL_SCANCODE_RIGHTBRACKET: return VK_OEM_6;
    case SDL_SCANCODE_APOSTROPHE: return VK_OEM_7;
    case SDL_SCANCODE_NONUSBACKSLASH: return VK_OEM_102;
    default: return 0;
    }
}
SDL_Scancode vkToScancode(unsigned vk) {
    if(vk >= unsigned('A') && vk <= unsigned('Z')) return SDL_Scancode(SDL_SCANCODE_A + (vk - unsigned('A')));
    if(vk >= unsigned('1') && vk <= unsigned('9')) return SDL_Scancode(SDL_SCANCODE_1 + (vk - unsigned('1')));
    if(vk == unsigned('0')) return SDL_SCANCODE_0;
    if(vk >= VK_F1 && vk <= VK_F12) return SDL_Scancode(SDL_SCANCODE_F1 + (vk - VK_F1));
    if(vk >= VK_F13 && vk <= VK_F24) return SDL_Scancode(SDL_SCANCODE_F13 + (vk - VK_F13));
    if(vk >= VK_NUMPAD1 && vk <= VK_NUMPAD9) return SDL_Scancode(SDL_SCANCODE_KP_1 + (vk - VK_NUMPAD1));
    switch(vk) {
    case VK_NUMPAD0: return SDL_SCANCODE_KP_0;
    case VK_RETURN: return SDL_SCANCODE_RETURN;
    case VK_ESCAPE: return SDL_SCANCODE_ESCAPE;
    case VK_BACK: return SDL_SCANCODE_BACKSPACE;
    case VK_TAB: return SDL_SCANCODE_TAB;
    case VK_SPACE: return SDL_SCANCODE_SPACE;
    case VK_UP: return SDL_SCANCODE_UP;
    case VK_DOWN: return SDL_SCANCODE_DOWN;
    case VK_LEFT: return SDL_SCANCODE_LEFT;
    case VK_RIGHT: return SDL_SCANCODE_RIGHT;
    case VK_INSERT: return SDL_SCANCODE_INSERT;
    case VK_DELETE: return SDL_SCANCODE_DELETE;
    case VK_HOME: return SDL_SCANCODE_HOME;
    case VK_END: return SDL_SCANCODE_END;
    case VK_PRIOR: return SDL_SCANCODE_PAGEUP;
    case VK_NEXT: return SDL_SCANCODE_PAGEDOWN;
    case VK_MULTIPLY: return SDL_SCANCODE_KP_MULTIPLY;
    case VK_ADD: return SDL_SCANCODE_KP_PLUS;
    case VK_SUBTRACT: return SDL_SCANCODE_KP_MINUS;
    case VK_DECIMAL: return SDL_SCANCODE_KP_PERIOD;
    case VK_DIVIDE: return SDL_SCANCODE_KP_DIVIDE;
    case VK_OEM_1: return SDL_SCANCODE_SEMICOLON;
    case VK_OEM_PLUS: return SDL_SCANCODE_EQUALS;
    case VK_OEM_COMMA: return SDL_SCANCODE_COMMA;
    case VK_OEM_MINUS: return SDL_SCANCODE_MINUS;
    case VK_OEM_PERIOD: return SDL_SCANCODE_PERIOD;
    case VK_OEM_2: return SDL_SCANCODE_SLASH;
    case VK_OEM_3: return SDL_SCANCODE_GRAVE;
    case VK_OEM_4: return SDL_SCANCODE_LEFTBRACKET;
    case VK_OEM_5: return SDL_SCANCODE_BACKSLASH;
    case VK_OEM_6: return SDL_SCANCODE_RIGHTBRACKET;
    case VK_OEM_7: return SDL_SCANCODE_APOSTROPHE;
    case VK_OEM_102: return SDL_SCANCODE_NONUSBACKSLASH;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    crashDirectory = reportDirectory();
    tt::platform::installCrashReporter(crashDirectory);
    try {
        const auto config = options();
        bool dpiAware = false;
        if(HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
            auto entry = reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
            auto setDpi = reinterpret_cast<BOOL(WINAPI*)(long long)>(entry);
            dpiAware = entry && setDpi && setDpi(-4);
        }
        if(!dpiAware) SetProcessDPIAware();
        WindowsApplication app(config.content, config.saves, config.load);
        const auto prefs = loadGamePreferences(config.saves / gameSettingsFilename);
        app.setBindings(prefs.bindings);
        app.setGamepadBindings(prefs.gamepad);
        app.setDifficulty(prefs.difficulty);
        app.setVolume(prefs.volume);
        app.setLogging(prefs.logging);
        app.setFaultReporter([&](const std::string& report, bool resumed) {
            const auto written = tt::platform::writeCrashReport(crashDirectory, "runtime", 0, nullptr, report);
            std::wstring message = resumed ? L"游戏出错了，已回到片刻之前的状态，可以继续游玩。"
                                           : L"游戏出错了，已返回标题画面，请读取存档继续。";
            message += L"\n未保存的进度可能丢失。";
            if(written.log.empty())
                message += L"\n错误报告写入失败。";
            else
                message += L"\n错误报告：" + written.log.wstring();
            MessageBoxW(nullptr, message.c_str(), L"吞食天地 III", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
        });
        constexpr int gameScale = 4;
        SdlClientSurface surface;
        surface.createWindow(u8"吞食天地 III", tt::gameFrame.width * gameScale, tt::gameFrame.height * gameScale,
                             tt::gameFrame.width, tt::gameFrame.height, show == SW_HIDE);
        tt::TouchControls touch;
        TouchUi touchUi;
        if(config.touchUiEnabled) {
            touchUi.load(surface.sdlRenderer(), config.touchUi.u8string());
            surface.setOverlayCallback(
                [&](SDL_Renderer* renderer, int outW, int outH) { touchUi.render(renderer, touch, outW, outH); });
        }
        const auto refreshLayout = [&] {
            if(!config.touchUiEnabled) return;
            int windowWidth = 0, windowHeight = 0;
            SDL_GetWindowSize(surface.sdlWindow(), &windowWidth, &windowHeight);
            SDL_Rect safe{};
            if(!SDL_GetWindowSafeArea(surface.sdlWindow(), &safe) || safe.w <= 0 || safe.h <= 0)
                safe = { 0, 0, windowWidth, windowHeight };
            touch.setViewport(float(windowWidth), float(windowHeight),
                              { float(safe.x), float(safe.y), float(safe.w), float(safe.h) });
        };
        refreshLayout();
        bool quit = false;
        bool focused = (SDL_GetWindowFlags(surface.sdlWindow()) & SDL_WINDOW_INPUT_FOCUS) != 0;
        uint64_t previousFrame = now();
        VSyncClockSmoother vsyncClock;
        while(!quit) {
            SDL_Event event{};
            while(SDL_PollEvent(&event)) {
                surface.handleEvent(event);
                switch(event.type) {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quit = true; break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    focused = true;
                    vsyncClock.reset();
                    app.focus(true);
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    focused = false;
                    vsyncClock.reset();
                    app.focus(false);
                    touch.releaseAll();
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED: refreshLayout(); break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED: {
                    if(!config.touchUiEnabled) break;
                    int windowWidth = 0, windowHeight = 0;
                    SDL_GetWindowSize(surface.sdlWindow(), &windowWidth, &windowHeight);
                    const float x = event.tfinger.x * float(windowWidth);
                    const float y = event.tfinger.y * float(windowHeight);
                    if(event.type == SDL_EVENT_FINGER_DOWN)
                        touch.fingerDown(event.tfinger.fingerID, x, y);
                    else if(event.type == SDL_EVENT_FINGER_MOTION)
                        touch.fingerMove(event.tfinger.fingerID, x, y);
                    else
                        touch.fingerUp(event.tfinger.fingerID);
                    break;
                }
                case SDL_EVENT_KEY_DOWN:
                    if(!event.key.repeat) {
                        if(const unsigned vk = scancodeToVk(event.key.scancode)) app.key(vk);
                    }
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if(event.button.button == SDL_BUTTON_LEFT) {
                        int w = 0, h = 0;
                        SDL_GetWindowSize(surface.sdlWindow(), &w, &h);
                        app.click(int(event.button.x), int(event.button.y), w, h);
                    }
                    break;
                case SDL_EVENT_WINDOW_EXPOSED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    refreshLayout();
                    if(!(SDL_GetWindowFlags(surface.sdlWindow()) & SDL_WINDOW_MINIMIZED)) app.paint(surface);
                    break;
                default: break;
                }
            }
            if(quit) break;
            if(SDL_GetWindowFlags(surface.sdlWindow()) & SDL_WINDOW_MINIMIZED) {
                vsyncClock.reset();
                SDL_Delay(16);
                continue;
            }
            const uint64_t rawFrame = now();
            const uint64_t frame =
                vsyncClock.advance(rawFrame, surface.vsync() && focused, displayRefreshIntervalNs(surface.sdlWindow()));
            touch.advance(double(rawFrame - previousFrame) / 1.0e6);
            previousFrame = rawFrame;
            if(config.touchUiEnabled) {
                for(const auto action : touch.drainPressed()) {
                    const auto& row = app.bindings().entries()[size_t(action)];
                    if(row[0]) app.key(row[0]);
                }
            }
            int numKeys = 0;
            const bool* keyState = SDL_GetKeyboardState(&numKeys);
            const auto down = [&](int code) {
                const SDL_Scancode sc = vkToScancode(unsigned(code));
                if(sc != SDL_SCANCODE_UNKNOWN && int(sc) < numKeys && keyState[sc]) return true;
                if(code == VK_RETURN && int(SDL_SCANCODE_KP_ENTER) < numKeys && keyState[SDL_SCANCODE_KP_ENTER])
                    return true;
                return false;
            };
            app.tick(surface.sdlWindow(), frame, focused, app.bindings().actions(down) | touch.held());
            if(focused || app.loading()) {
                app.paint(surface);
                if(!surface.vsync()) SDL_Delay(1);
            } else {
                SDL_Delay(16);
            }
        }
        return 0;
    } catch(const std::exception& e) {
        tt::platform::writeCrashReport(crashDirectory, "fatal", 0, nullptr, e.what());
        MessageBoxW(nullptr, wide(std::string("游戏遇到无法继续的错误，即将退出。\n\n") + e.what()).c_str(),
                    L"吞食天地 III", MB_OK | MB_ICONERROR);
        return 1;
    }
}
