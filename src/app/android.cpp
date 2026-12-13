#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "tt/render/viewport.hpp"
#include "windows_application.hpp"
#include "display_mode_button.hpp"
#include "touch_ui.hpp"
#include "../platform/sdl_client_surface.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
uint64_t now() {
    return uint64_t(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

tt::fs::path ensureExtractedContent(const tt::fs::path& baseDir) {
    const tt::fs::path contentDir = baseDir / "content";
    const tt::fs::path stampFile = contentDir / ".android_content_stamp";
    const std::string manifest = TouchUi::readFile("content_manifest.txt");
    std::istringstream in(manifest);
    std::string stamp;
    if(!std::getline(in, stamp)) throw std::runtime_error("Empty Android content manifest");
    if(!stamp.empty() && stamp.back() == '\r') stamp.pop_back();

    if(std::filesystem::exists(stampFile)) {
        std::ifstream existing(stampFile, std::ios::binary);
        std::string current;
        if(std::getline(existing, current)) {
            if(!current.empty() && current.back() == '\r') current.pop_back();
            if(current == stamp) return contentDir;
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(contentDir, ec);
    std::string rel;
    while(std::getline(in, rel)) {
        if(!rel.empty() && rel.back() == '\r') rel.pop_back();
        if(rel.empty()) continue;
        const tt::fs::path target = contentDir / tt::fs::u8path(rel);
        std::filesystem::create_directories(target.parent_path(), ec);
        const std::string bytes = TouchUi::readFile("content/" + rel);
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if(!out) throw std::runtime_error("Cannot write extracted asset: " + target.u8string());
        out.write(bytes.data(), std::streamsize(bytes.size()));
    }
    std::ofstream outStamp(stampFile, std::ios::binary | std::ios::trunc);
    outStamp << stamp << '\n';
    return contentDir;
}

unsigned keyActionToVk(tt::KeyAction action, const tt::KeyboardBindings& bindings) {
    const auto entries = bindings.entries();
    const auto& row = entries[size_t(action)];
    return row[0];
}
} // namespace

int SDL_main(int, char**) {
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    try {
        char* pref = SDL_GetPrefPath("com.tunshi.game", "tunshi3");
        if(!pref) throw std::runtime_error(std::string("SDL_GetPrefPath failed: ") + SDL_GetError());
        const tt::fs::path baseDir = tt::fs::u8path(pref);
        SDL_free(pref);

        const tt::fs::path contentDir = ensureExtractedContent(baseDir);
        const tt::fs::path saveDir = baseDir / "saves";
        std::error_code ec;
        std::filesystem::create_directories(saveDir, ec);

        WindowsApplication app(contentDir, saveDir);
        app.setStretchFullscreen(false);
        tt::TouchControls touch;
        TouchUi touchUi;
        DisplayModeButton displayButton;
        bool stretchFullscreen = false;
        int64_t displayButtonFinger = tt::touchNoFinger;
        SdlClientSurface surface;
        surface.createWindow(u8"吞食天地 III", 1280, 720, 320, 224, false);
        touchUi.load(surface.sdlRenderer(), "touch_ui");
        surface.setOverlayCallback([&](SDL_Renderer* renderer, int outW, int outH) {
            touchUi.render(renderer, touch, outW, outH);
            if(!app.session()) displayButton.render(renderer, outW, outH, stretchFullscreen);
        });

        // The layout follows the safe area of the window, so every init and
        // every size change recomputes it.
        const auto refreshLayout = [&] {
            int windowWidth = 0, windowHeight = 0;
            SDL_GetWindowSize(surface.sdlWindow(), &windowWidth, &windowHeight);
            SDL_Rect safe{};
            if(!SDL_GetWindowSafeArea(surface.sdlWindow(), &safe) || safe.w <= 0 || safe.h <= 0)
                safe = { 0, 0, windowWidth, windowHeight };
            touch.setViewport(float(windowWidth), float(windowHeight),
                              { float(safe.x), float(safe.y), float(safe.w), float(safe.h) });
            displayButton.layout(float(windowWidth), float(windowHeight), safe);
        };
        refreshLayout();

        bool quit = false;
        bool active = true;
        uint64_t previousFrame = now();
        while(!quit) {
            SDL_Event event{};
            while(SDL_PollEvent(&event)) {
                surface.handleEvent(event);
                switch(event.type) {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_TERMINATING:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quit = true; break;
                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                case SDL_EVENT_DID_ENTER_BACKGROUND:
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    active = false;
                    touch.releaseAll();
                    displayButtonFinger = tt::touchNoFinger;
                    app.focus(false);
                    break;
                case SDL_EVENT_WILL_ENTER_FOREGROUND:
                case SDL_EVENT_DID_ENTER_FOREGROUND:
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    active = true;
                    app.focus(true);
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED: refreshLayout(); break;
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED: {
                    int windowWidth = 0, windowHeight = 0;
                    SDL_GetWindowSize(surface.sdlWindow(), &windowWidth, &windowHeight);
                    const float x = event.tfinger.x * float(windowWidth);
                    const float y = event.tfinger.y * float(windowHeight);
                    // The display toggle owns its finger so the tap never reaches
                    // the virtual controls.
                    if(displayButtonFinger != tt::touchNoFinger &&
                       event.tfinger.fingerID == SDL_FingerID(displayButtonFinger)) {
                        if(event.type == SDL_EVENT_FINGER_UP) {
                            if(!app.session() && displayButton.hitTest(x, y)) {
                                stretchFullscreen = !stretchFullscreen;
                                app.setStretchFullscreen(stretchFullscreen);
                            }
                            displayButtonFinger = tt::touchNoFinger;
                        } else if(event.type == SDL_EVENT_FINGER_CANCELED)
                            displayButtonFinger = tt::touchNoFinger;
                        break;
                    }
                    if(event.type == SDL_EVENT_FINGER_DOWN && !app.session() && displayButton.hitTest(x, y)) {
                        displayButtonFinger = event.tfinger.fingerID;
                        break;
                    }
                    if(event.type == SDL_EVENT_FINGER_DOWN)
                        touch.fingerDown(event.tfinger.fingerID, x, y);
                    else if(event.type == SDL_EVENT_FINGER_MOTION)
                        touch.fingerMove(event.tfinger.fingerID, x, y);
                    else
                        touch.fingerUp(event.tfinger.fingerID);
                    break;
                }
                case SDL_EVENT_KEY_DOWN:
                    if(!event.key.repeat && event.key.scancode == SDL_SCANCODE_AC_BACK) {
                        if(const unsigned vk = keyActionToVk(tt::KeyAction::Cancel, app.bindings())) app.key(vk);
                    }
                    break;
                default: break;
                }
            }
            if(quit) break;
            const uint64_t frame = now();
            touch.advance(double(frame - previousFrame) / 1.0e6);
            previousFrame = frame;
            if(!active) {
                app.tick(surface.sdlWindow(), frame, false, {});
                SDL_Delay(16);
                continue;
            }
            for(const auto action : touch.drainPressed()) {
                if(const unsigned vk = keyActionToVk(action, app.bindings())) app.key(vk);
            }
            app.tick(surface.sdlWindow(), frame, true, touch.held());
            app.paint(surface);
            if(!surface.vsync()) SDL_Delay(1);
        }
        return 0;
    } catch(const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Tunshi Android fatal error: %s", e.what());
        return 1;
    }
}
