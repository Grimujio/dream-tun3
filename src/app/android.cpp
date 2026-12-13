#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "tt/render/viewport.hpp"
#include "windows_application.hpp"
#include "touch_controls.hpp"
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

std::string readAssetBytes(const std::string& assetPath) {
    SDL_IOStream* io = SDL_IOFromFile(assetPath.c_str(), "rb");
    if(!io) throw std::runtime_error("Cannot open Android asset: " + assetPath + " (" + SDL_GetError() + ")");
    const Sint64 size = SDL_GetIOSize(io);
    std::string data;
    if(size > 0) {
        data.resize(size_t(size));
        size_t offset = 0;
        while(offset < data.size()) {
            const size_t n = SDL_ReadIO(io, data.data() + offset, data.size() - offset);
            if(n == 0) break;
            offset += n;
        }
        data.resize(offset);
    } else {
        char chunk[4096];
        for(;;) {
            const size_t n = SDL_ReadIO(io, chunk, sizeof(chunk));
            if(n == 0) break;
            data.append(chunk, n);
        }
    }
    SDL_CloseIO(io);
    return data;
}

tt::fs::path ensureExtractedContent(const tt::fs::path& baseDir) {
    const tt::fs::path contentDir = baseDir / "content";
    const tt::fs::path stampFile = contentDir / ".android_content_stamp";
    const std::string manifest = readAssetBytes("content_manifest.txt");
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
        const std::string bytes = readAssetBytes("content/" + rel);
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
        TouchControls touch;
        SdlClientSurface surface;
        surface.createWindow(u8"吞食天地 III", 1280, 720, 320, 224, false);
        surface.setOverlayCallback(
            [&](SDL_Renderer* renderer, int outW, int outH) { touch.render(renderer, outW, outH); });

        bool quit = false;
        bool active = true;
        std::vector<tt::KeyAction> pressedTouchKeys;
        while(!quit) {
            SDL_Event event{};
            while(SDL_PollEvent(&event)) {
                surface.handleEvent(event);
                if(touch.handleEvent(event)) continue;
                switch(event.type) {
                case SDL_EVENT_QUIT:
                case SDL_EVENT_TERMINATING:
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quit = true; break;
                case SDL_EVENT_WILL_ENTER_BACKGROUND:
                case SDL_EVENT_DID_ENTER_BACKGROUND:
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    active = false;
                    touch.clear();
                    app.focus(false);
                    break;
                case SDL_EVENT_WILL_ENTER_FOREGROUND:
                case SDL_EVENT_DID_ENTER_FOREGROUND:
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    active = true;
                    app.focus(true);
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if(!event.key.repeat && event.key.scancode == SDL_SCANCODE_AC_BACK) {
                        if(const unsigned vk = keyActionToVk(tt::KeyAction::Cancel, app.bindings())) app.key(vk);
                    }
                    break;
                default: break;
                }
            }
            if(quit) break;
            if(!active) {
                app.tick(surface.sdlWindow(), now(), false, {});
                SDL_Delay(16);
                continue;
            }
            int winW = 0, winH = 0;
            SDL_GetWindowSize(surface.sdlWindow(), &winW, &winH);
            pressedTouchKeys.clear();
            const tt::InputActions touchHeld = touch.sample(winW, winH, pressedTouchKeys);
            for(const auto action : pressedTouchKeys) {
                if(const unsigned vk = keyActionToVk(action, app.bindings())) app.key(vk);
            }
            app.tick(surface.sdlWindow(), now(), true, touchHeld);
            app.paint(surface);
            if(!surface.vsync()) SDL_Delay(1);
        }
        return 0;
    } catch(const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Tunshi Android fatal error: %s", e.what());
        return 1;
    }
}
