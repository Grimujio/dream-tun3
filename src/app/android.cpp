#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <jni.h>
#include "tt/render/viewport.hpp"
#include "android_settings.hpp"
#include "windows_application.hpp"
#include "settings_button.hpp"
#include "touch_ui.hpp"
#include "../platform/sdl_client_surface.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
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

AAssetManager* loadAssetManager() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if(!env || !activity) return nullptr;
    const jclass activityClass = env->GetObjectClass(activity);
    const jmethodID getAssets = env->GetMethodID(activityClass, "getAssets", "()Landroid/content/res/AssetManager;");
    const jobject assets = getAssets ? env->CallObjectMethod(activity, getAssets) : nullptr;
    const bool failed = env->ExceptionCheck();
    if(failed) env->ExceptionClear();
    env->DeleteLocalRef(activityClass);
    if(failed || !assets) return nullptr;
    AAssetManager* manager = AAssetManager_fromJava(env, assets);
    env->DeleteLocalRef(assets);
    return manager;
}

// SDL_IOFromFile() resolves a relative path against internal storage before it falls back to the APK
// assets. The extracted content sits at exactly those paths, so an upgrade would read the previous
// build's files back instead of the new assets; the asset manager is the only source read here.
std::string readAsset(const std::string& path) {
    static AAssetManager* manager = loadAssetManager();
    AAsset* asset = manager ? AAssetManager_open(manager, path.c_str(), AASSET_MODE_STREAMING) : nullptr;
    if(!asset) throw std::runtime_error("Cannot open Android asset: " + path);
    std::string data;
    if(const off_t length = AAsset_getLength(asset); length > 0) data.reserve(size_t(length));
    char chunk[65536];
    for(;;) {
        const int read = AAsset_read(asset, chunk, sizeof(chunk));
        if(read < 0) {
            AAsset_close(asset);
            throw std::runtime_error("Cannot read Android asset: " + path);
        }
        if(read == 0) break;
        data.append(chunk, size_t(read));
    }
    AAsset_close(asset);
    if(data.empty()) throw std::runtime_error("Empty Android asset: " + path);
    return data;
}

tt::fs::path ensureExtractedContent(const tt::fs::path& baseDir) {
    const tt::fs::path contentDir = baseDir / "content";
    const tt::fs::path stampFile = contentDir / ".android_content_stamp";
    const std::string manifest = readAsset("content_manifest.txt");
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
        const std::string bytes = readAsset("content/" + rel);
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

void playTouchFeedback() {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if(!env) return;
    const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if(!activity) return;
    const jclass activityClass = env->GetObjectClass(activity);
    if(activityClass) {
        const jmethodID play = env->GetMethodID(activityClass, "playTouchFeedback", "()V");
        if(play) env->CallVoidMethod(activity, play);
        env->DeleteLocalRef(activityClass);
    }
    if(env->ExceptionCheck()) {
        env->ExceptionClear();
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Android touch feedback unavailable");
    }
    env->DeleteLocalRef(activity);
}

// The settings panel is a native Android dialog. Java hands every request back
// through JNI; the main loop applies them in order between frames.
enum class SettingsRequestKind { Preview, Confirm, Revert, BeginEditing };
struct SettingsRequest {
    SettingsRequestKind kind;
    AndroidSettings settings{}; // Preview: sizes and picture mode; Confirm: everything but positions
};
struct SettingsPort {
    std::mutex mutex;
    std::vector<SettingsRequest> queue;
};
SettingsPort settingsPort;

void queueSettings(SettingsRequest request) {
    std::lock_guard<std::mutex> lock(settingsPort.mutex);
    settingsPort.queue.push_back(std::move(request));
}

std::vector<SettingsRequest> takeSettingsRequests() {
    std::lock_guard<std::mutex> lock(settingsPort.mutex);
    std::vector<SettingsRequest> requests;
    requests.swap(settingsPort.queue);
    return requests;
}

// duration 1 is long; gravity is android.view.Gravity.BOTTOM (80), which SDL forwards as is.
void showToast(const char* message) { SDL_ShowAndroidToast(message, 1, 80, 0, 120); }

void showSettingsPanel(const AndroidSettings& settings) {
    auto* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    const auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if(!env || !activity) return;
    const jclass activityClass = env->GetObjectClass(activity);
    if(activityClass) {
        const jmethodID show = env->GetMethodID(activityClass, "showGameSettings", "(IIZZZ)V");
        if(show)
            env->CallVoidMethod(activity, show, jint(settings.sizes.buttons), jint(settings.sizes.pad),
                                jboolean(settings.vibration), jboolean(settings.hard), jboolean(settings.stretch));
        env->DeleteLocalRef(activityClass);
    }
    if(env->ExceptionCheck()) {
        env->ExceptionClear();
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Android settings panel unavailable");
    }
    env->DeleteLocalRef(activity);
}

} // namespace

extern "C" JNIEXPORT void JNICALL Java_com_tunshi_game_TunshiActivity_nativePreviewGameSettings(JNIEnv*, jclass,
                                                                                                jint buttons, jint pad,
                                                                                                jboolean stretch) {
    SettingsRequest request{ SettingsRequestKind::Preview };
    request.settings.sizes = { tt::snapTouchSize(buttons), tt::snapTouchSize(pad) };
    request.settings.stretch = stretch != JNI_FALSE;
    queueSettings(std::move(request));
}

extern "C" JNIEXPORT void JNICALL Java_com_tunshi_game_TunshiActivity_nativeApplyGameSettings(
    JNIEnv*, jclass, jint buttons, jint pad, jboolean vibration, jboolean hard, jboolean stretch) {
    AndroidSettings settings;
    settings.sizes = { tt::snapTouchSize(buttons), tt::snapTouchSize(pad) };
    settings.vibration = vibration != JNI_FALSE;
    settings.hard = hard != JNI_FALSE;
    settings.stretch = stretch != JNI_FALSE;
    queueSettings({ SettingsRequestKind::Confirm, settings });
}

extern "C" JNIEXPORT void JNICALL Java_com_tunshi_game_TunshiActivity_nativeCancelGameSettings(JNIEnv*, jclass) {
    queueSettings({ SettingsRequestKind::Revert, {} });
}

extern "C" JNIEXPORT void JNICALL Java_com_tunshi_game_TunshiActivity_nativeBeginLayoutEdit(JNIEnv*, jclass) {
    queueSettings({ SettingsRequestKind::BeginEditing, {} });
}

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
        AndroidSettings settings = loadAndroidSettings(baseDir / androidSettingsFilename);
        app.setDifficulty(settings.hard ? tt::BattleDifficulty::Hard : tt::BattleDifficulty::Easy);
        app.setStretchFullscreen(settings.stretch);
        tt::TouchControls touch;
        SdlClientSurface surface;
        TouchUi touchUi;
        SettingsButton settingsButton;
        // The native panel is up: the game waits for it. While placing keys, the
        // player drags them to where the thumbs rest and the game waits too; the
        // panel's own save or cancel then decides, like every other setting.
        bool panelOpen = false;
        bool editing = false;
        int64_t gearFinger = tt::touchNoFinger;
        int64_t editFinger = tt::touchNoFinger;
        unsigned editTarget = tt::touchPadControl;
        tt::TouchPoint editGrab{};
        SDL_Rect viewportSafe{};
        int viewportWidth = 0, viewportHeight = 0;
        surface.createWindow(u8"吞食天地 III", 1280, 720, 320, 224, false);
        touchUi.load(surface.sdlRenderer(), "touch_ui");
        surface.setOverlayCallback([&](SDL_Renderer* renderer, int outW, int outH) {
            touchUi.render(renderer, touch, outW, outH);
            settingsButton.render(renderer, outW, outH);
        });

        // The layout follows the safe area of the window, so every init and
        // every size change recomputes it.
        const auto refreshLayout = [&] {
            SDL_GetWindowSize(surface.sdlWindow(), &viewportWidth, &viewportHeight);
            if(!SDL_GetWindowSafeArea(surface.sdlWindow(), &viewportSafe) || viewportSafe.w <= 0 || viewportSafe.h <= 0)
                viewportSafe = { 0, 0, viewportWidth, viewportHeight };
            const tt::TouchRect safe{ float(viewportSafe.x), float(viewportSafe.y), float(viewportSafe.w),
                                      float(viewportSafe.h) };
            touch.setViewport(float(viewportWidth), float(viewportHeight), safe, touch.sizes());
            settingsButton.layout(float(viewportWidth), float(viewportHeight), viewportSafe);
        };
        const auto persistSettings = [&] {
            try {
                saveAndroidSettings(baseDir / androidSettingsFilename, settings);
            } catch(const std::exception& error) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Android settings were not saved: %s", error.what());
            }
        };
        // The confirmed state: applied to the game and written to disk. The
        // places of the keys belong to the layout editor and are kept as they are.
        const auto applySettings = [&](const AndroidSettings& next) {
            settings = next;
            settings.positions = touch.positions();
            touch.setSizes(settings.sizes);
            app.setDifficulty(settings.hard ? tt::BattleDifficulty::Hard : tt::BattleDifficulty::Easy);
            app.setStretchFullscreen(settings.stretch);
            persistSettings();
        };
        const auto showPreview = [&](const AndroidSettings& preview) {
            touch.setSizes(preview.sizes);
            app.setStretchFullscreen(preview.stretch);
        };
        // The default places for the current sizes; the editor stores offsets from them.
        const auto defaultLayout = [&] {
            const tt::TouchRect safe{ float(viewportSafe.x), float(viewportSafe.y), float(viewportSafe.w),
                                      float(viewportSafe.h) };
            return tt::TouchLayout::compute(float(viewportWidth), float(viewportHeight), safe, touch.sizes());
        };
        // The key under a point, else the pad; keys win when they overlap the pad.
        const auto pickControl = [&](tt::TouchPoint point) {
            const auto& layout = touch.layout();
            int best = tt::touchNoButton;
            float bestDistance = 0.0f;
            for(unsigned index = 0; index < tt::touchButtonCount; ++index) {
                const float distance = tt::touchDistance(point, layout.buttonCenter[index]);
                if(distance > 1.25f * layout.buttonRadius[index]) continue;
                if(best == tt::touchNoButton || distance < bestDistance) {
                    best = int(index);
                    bestDistance = distance;
                }
            }
            if(best != tt::touchNoButton) return best;
            return layout.directionPad.contains(point) ? int(tt::touchPadControl) : tt::touchNoButton;
        };
        const auto beginEditing = [&] {
            touch.releaseAll();
            editing = true;
            editFinger = tt::touchNoFinger;
            showToast("拖动按键和方向键到顺手的位置。摆好后点右上角的齿轮，在设置里保存");
        };
        const auto dragControl = [&](tt::TouchPoint point) {
            const auto base = defaultLayout();
            const float x = point.x - editGrab.x, y = point.y - editGrab.y;
            auto offsets = touch.positions();
            if(editTarget == tt::touchPadControl)
                offsets.pad = { (x - base.directionPad.x) / base.layout.w, (y - base.directionPad.y) / base.layout.h };
            else
                offsets.buttons[editTarget] = { (x - base.buttonCenter[editTarget].x) / base.layout.w,
                                                (y - base.buttonCenter[editTarget].y) / base.layout.h };
            touch.setPositions(offsets);
        };
        const auto paused = [&] { return panelOpen || editing; };
        refreshLayout();
        touch.setSizes(settings.sizes);
        settings.positions = touch.setPositions(settings.positions).positions;

        bool quit = false;
        bool active = true;
        uint64_t previousFrame = now();
        while(!quit) {
            for(const auto& request : takeSettingsRequests()) {
                switch(request.kind) {
                case SettingsRequestKind::Preview: showPreview(request.settings); break;
                case SettingsRequestKind::Confirm:
                    applySettings(request.settings);
                    panelOpen = false;
                    break;
                case SettingsRequestKind::Revert:
                    showPreview(settings);
                    touch.setPositions(settings.positions);
                    panelOpen = false;
                    break;
                case SettingsRequestKind::BeginEditing:
                    panelOpen = false;
                    beginEditing();
                    break;
                }
            }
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
                    gearFinger = tt::touchNoFinger;
                    editFinger = tt::touchNoFinger;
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
                    if(!active || panelOpen) break;
                    int windowWidth = 0, windowHeight = 0;
                    SDL_GetWindowSize(surface.sdlWindow(), &windowWidth, &windowHeight);
                    const float x = event.tfinger.x * float(windowWidth);
                    const float y = event.tfinger.y * float(windowHeight);
                    // An overlay button owns its finger so the tap never
                    // reaches the virtual controls.
                    const auto track = [&](int64_t& owner, bool inside, const auto& tap) {
                        const auto finger = int64_t(event.tfinger.fingerID);
                        if(owner != tt::touchNoFinger && finger == owner) {
                            if(event.type == SDL_EVENT_FINGER_UP) {
                                if(inside) tap();
                                owner = tt::touchNoFinger;
                            } else if(event.type == SDL_EVENT_FINGER_CANCELED)
                                owner = tt::touchNoFinger;
                            return true;
                        }
                        if(event.type == SDL_EVENT_FINGER_DOWN && inside) {
                            owner = finger;
                            return true;
                        }
                        return false;
                    };
                    // The gear opens the panel; after placing keys it ends the
                    // placing, and the panel's save or cancel settles the rest.
                    if(track(gearFinger, settingsButton.hitTest(x, y), [&] {
                           editing = false;
                           editFinger = tt::touchNoFinger;
                           panelOpen = true;
                           showSettingsPanel(settings);
                       }))
                        break;
                    if(editing) {
                        const auto finger = int64_t(event.tfinger.fingerID);
                        const tt::TouchPoint point{ x, y };
                        if(editFinger != tt::touchNoFinger && finger == editFinger) {
                            if(event.type == SDL_EVENT_FINGER_MOTION)
                                dragControl(point);
                            else
                                editFinger = tt::touchNoFinger;
                        } else if(event.type == SDL_EVENT_FINGER_DOWN && editFinger == tt::touchNoFinger) {
                            const int target = pickControl(point);
                            if(target != tt::touchNoButton) {
                                const auto& layout = touch.layout();
                                editFinger = finger;
                                editTarget = unsigned(target);
                                // The control keeps the point where it was grabbed.
                                editGrab = editTarget == tt::touchPadControl
                                               ? tt::TouchPoint{ x - layout.directionPad.x, y - layout.directionPad.y }
                                               : tt::TouchPoint{ x - layout.buttonCenter[editTarget].x,
                                                                 y - layout.buttonCenter[editTarget].y };
                            }
                        }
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
            // The picture keeps drawing under the panel and the editor so size
            // changes show at once, but the game itself does not advance.
            if(paused()) {
                app.paint(surface);
                SDL_Delay(16);
                continue;
            }
            if(!active) {
                app.tick(surface.sdlWindow(), frame, false, {});
                SDL_Delay(16);
                continue;
            }
            for(const auto action : touch.drainPressed()) {
                if(settings.vibration) playTouchFeedback();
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
