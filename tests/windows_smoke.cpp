#include "../src/app/windows_application.hpp"
#include <fstream>
#include <iostream>
#include <string_view>
#include <thread>

namespace {
using namespace std::chrono_literals;

void require(bool condition, const char* message) {
    if(!condition) throw std::runtime_error(message);
}

uint64_t now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

class Window {
    SdlClientSurface surface;
    bool attached = false;

public:
    HWND handle = nullptr;
    Window() {
        surface.createWindow("Tunshi application test", 320, 224, 320, 224, true);
        handle = surface.nativeHandle();
        require(handle != nullptr, "Cannot create test window");
        attached = true;
    }
    ~Window() { surface.reset(); }
    SDL_Window* sdlWindow() const { return surface.sdlWindow(); }
    void paint(WindowsApplication& app) {
        require(attached && app.paint(surface), "SDL presentation skipped the test frame");
    }
};

bool black(const std::vector<uint32_t>& pixels) {
    return std::all_of(pixels.begin(), pixels.end(), [](uint32_t pixel) { return pixel == 0; });
}

class Driver {
    const tt::fs::path content, output, saves;
    Window window;
    WindowsApplication app;
    uint64_t timestamp = 0;
    unsigned frames = 0;
    tt::Json report = tt::Json::object();
    tt::GamepadState pad{};

    unsigned step(tt::InputActions held = {}, bool active = true) {
        timestamp += 16666667;
        const auto count = app.tick(window.sdlWindow(), timestamp, active, held);
        frames += count;
        return count;
    }

    template <class Ready> void wait(Ready ready, const char* message) {
        const auto limit = now() + 10000000000ull;
        while(!ready()) {
            require(now() < limit, message);
            step();
            std::this_thread::sleep_for(1ms);
        }
    }

    void advance(unsigned count) {
        for(unsigned i = 0; i < count; ++i) require(step() == 1, "Unexpected frame pacing");
    }

    void capture(const std::string& name) {
        const auto pixels = app.render();
        std::ofstream out(output / name, std::ios::binary);
        out << "P6\n320 224\n255\n";
        for(const auto pixel : pixels) {
            for(unsigned shift : { 16u, 8u, 0u }) out.put(char(pixel >> shift));
        }
        require(bool(out), "Cannot write application screenshot");
    }

    const tt::MenuState& menu() const { return app.session()->fieldInteraction().menuState(); }

    void openTitleMenu() {
        app.key(VK_RETURN);
        advance(60);
        require(app.titleScreen().menuReady(), "Title did not reach its menu");
    }

    void selectTitle(unsigned choice) {
        app.key(choice ? VK_DOWN : VK_UP);
        const auto before = now();
        app.key(VK_RETURN);
        const auto latency = now() - before;
        report[choice ? "continue_input_ns" : "start_input_ns"] = latency;
        require(latency < 100000000, "Title input blocked on session preparation");
        if(app.session())
            require(step() == 0, "Published session skipped its frame-clock reset");
        else
            wait([&] { return app.session() != nullptr; }, "Title did not publish a session");
    }

    void tap(tt::InputAction action) {
        step();
        step(action);
    }

    void continueCancel() {
        selectTitle(1);
        require(menu().page == tt::MenuPage::LoadRecords && menu().row == 0,
                "Continue did not open the first load slot");
        capture("title-records.ppm");
        tap(tt::InputAction::Cancel);
        require(!app.session() && app.titleScreen().menuReady() && app.titleScreen().choice == 1,
                "Record cancellation did not return to Continue");
    }

    void startup() {
        openTitleMenu();
        continueCancel();
        selectTitle(0);
        const auto before = app.session()->observe();
        const auto rendered = app.audioDevice().framesRendered();
        app.focus(false);
        for(unsigned i = 0; i < 30; ++i) require(step(tt::InputAction::Confirm, false) == 0, "Inactive app advanced");
        require(app.session()->observe() == before && app.audioDevice().framesRendered() == rendered,
                "Inactive app advanced the world or audio");
        app.focus(true);
        require(step() == 0 && step() == 1 && app.session()->observe() != before,
                "Focus did not resume at the normal rate");
        report["asynchronous_start_and_continue_verified"] = true;
        report["focus_pause_resume_verified"] = true;
    }

    void opening() {
        for(auto tick : { 900u, 3000u, 90u }) {
            advance(tick);
            capture("attract-" + std::to_string(tick) + ".ppm");
            if(tick != 90) {
                openTitleMenu();
                app.key(VK_ESCAPE);
                require(app.titleScreen().attracting(), "Title cancel did not restore attract");
            }
        }
        app.key(VK_RETURN);
        require(app.titleScreen().transitioning(), "Title did not begin its menu transition");
        for(unsigned frame = 1; frame <= 60; ++frame) {
            advance(1);
            if(frame == 14 || frame == 48) require(black(app.render()), "Title black interval differs");
            if(frame == 14 || frame == 49 || frame == 60) capture("title-transition-" + std::to_string(frame) + ".ppm");
            if(frame < 60) require(app.titleScreen().transitioning(), "Title menu became ready early");
        }
        require(app.titleScreen().menuReady(), "Title menu was not ready at frame 60");
        advance(599);
        require(app.titleScreen().menuReady(), "Title menu returned to attract early");
        app.key(VK_DOWN);
        advance(599);
        require(app.titleScreen().menuReady(), "Title input did not reset the idle timer");
        advance(1);
        require(app.titleScreen().attracting(), "Title did not return to attract after idle");
        capture("title-menu-idle-return.ppm");
        openTitleMenu();
        app.key(VK_DOWN);
        capture("title-continue.ppm");
        continueCancel();
        app.key(VK_UP);
        capture("title-start.ppm");
        selectTitle(0);
        advance(120);
        capture("title-start-world.ppm");
        report["title_continue_cancel_start_verified"] = true;
        report["title_idle_attract_return_verified"] = true;
    }

    void reachField() {
        openTitleMenu();
        selectTitle(0);
        for(unsigned i = 0; i < 2000; ++i) {
            require(step(i % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{}) == 1, "Intro dropped a frame");
            if(i == 399) capture("dialogue.ppm");
        }
        require(app.session()->freeToMove(), "Opening did not reach normal field control");
    }

    void world() {
        reachField();
        capture("field.ppm");
        const auto before = app.session()->observe();
        const auto image = app.render();
        for(unsigned i = 0; i < 30; ++i) {
            window.paint(app);
            require(app.render() == image && app.session()->observe() == before, "Repaint changed world state");
        }
        tap(tt::InputAction::Menu);
        require(app.session()->interaction().kind == tt::WorldInteractionKind::Menu, "Keyboard menu did not open");
        capture("menu.ppm");
        tap(tt::InputAction::Cancel);
        require(app.session()->freeToMove(), "Keyboard menu did not close");
        report["opening_and_menu_verified"] = true;
        report["paint_only_checks"] = 30;
    }

    void padTap(uint32_t buttons) {
        pad.buttons = buttons;
        step();
        pad.buttons = 0;
        step();
    }

    void gamepad() {
        pad.connected = true;
        app.setGamepadSource([this] { return pad; });
        app.setGamepadEnabled(true);
        // A pad ships unassigned; this check plays the role of the player who
        // bound the four face actions and both hat directions.
        tt::GamepadBindings bindings;
        require(bindings.rebind(tt::KeyAction::Confirm, unsigned(tt::GamepadControl::Button1)),
                "Pad confirm rebind failed");
        require(bindings.rebind(tt::KeyAction::Cancel, unsigned(tt::GamepadControl::Button2)),
                "Pad cancel rebind failed");
        require(bindings.rebind(tt::KeyAction::Menu, unsigned(tt::GamepadControl::Button3)), "Pad menu rebind failed");
        require(bindings.rebind(tt::KeyAction::WorldMap, unsigned(tt::GamepadControl::Button4)),
                "Pad map rebind failed");
        require(bindings.rebind(tt::KeyAction::North, unsigned(tt::GamepadControl::HatUp)), "Pad north rebind failed");
        require(bindings.rebind(tt::KeyAction::South, unsigned(tt::GamepadControl::HatDown)),
                "Pad south rebind failed");
        app.setGamepadBindings(bindings);
        advance(60);
        require(app.titleScreen().attracting(), "Title did not attract before the pad input");
        padTap(0x1);
        advance(60);
        require(app.titleScreen().menuReady(), "Pad confirm did not activate the title menu");
        pad.hat = 0x4;
        step();
        pad.hat = 0;
        step();
        require(app.titleScreen().choice == 1, "Pad direction did not move the title selection");
        pad.hat = 0x1;
        step();
        pad.hat = 0;
        step();
        require(app.titleScreen().choice == 0, "Pad direction did not move the title selection back");
        padTap(0x1);
        wait([&] { return app.session() != nullptr; }, "Pad confirm did not start the game");
        for(unsigned i = 0; i < 2000; ++i) {
            pad.buttons = (i % 17 == 0) ? 0x1 : 0;
            step();
            if(app.session() && app.session()->freeToMove()) break;
        }
        pad.buttons = 0;
        require(app.session() && app.session()->freeToMove(), "Pad input did not reach normal field control");
        capture("gamepad-field.ppm");
        padTap(0x4);
        require(app.session()->interaction().kind == tt::WorldInteractionKind::Menu, "Pad menu did not open");
        capture("gamepad-menu.ppm");
        padTap(0x2);
        require(app.session()->freeToMove(), "Pad cancel did not close the menu");
        padTap(0x8);
        require(app.session()->viewingWorldMap(), "Pad map control did not open the world map");
        padTap(0x8);
        require(app.session()->freeToMove(), "Pad map control did not close the world map");
        app.setGamepadEnabled(false);
        report["gamepad_title_menu_and_map_verified"] = true;
    }

    void finishLoad() {
        require(app.loading(), "Load was not started asynchronously");
        const auto* prior = app.session();
        step();
        require(app.session() == prior && app.loading(), "Load skipped the black presentation barrier");
        require(black(app.render()), "Load did not present black");
        step();
        require(app.session() == prior && app.loading(), "Rendering without presentation released the load barrier");
        window.paint(app);
        wait([&] { return !app.loading(); }, "Load did not finish after painting black");
    }

    void records() {
        reachField();
        tap(tt::InputAction::Menu);
        for(unsigned i = 0; i < 8; ++i) tap(tt::InputAction::South);
        auto before = now();
        tap(tt::InputAction::Confirm);
        report["records_menu_open_ns"] = now() - before;
        require(now() - before < 100000000 && menu().recordPreviewsLoaded,
                "Record menu blocked or did not display cached previews");
        tap(tt::InputAction::Cancel);
        tap(tt::InputAction::Cancel);
        for(unsigned index = 0; index < 3; ++index) {
            before = now();
            app.key(VK_F5);
            require(now() - before < 100000000 && menu().stage == tt::MenuStage::List,
                    "F5 blocked or bypassed slot selection");
            for(unsigned i = 0; i < index; ++i) tap(tt::InputAction::South);
            tap(tt::InputAction::Confirm);
            require(tt::fs::exists(saves / ("slot" + std::to_string(index + 1) + ".json")),
                    "Save did not use selected slot");
            const auto& preview = menu().recordPreviews[index];
            require(preview.valid && preview.playthrough == app.session()->playthrough() &&
                        preview.frames == app.session()->observe().at("frame") &&
                        preview.party == tt::recordPreview(app.session()->observe().at("frame"),
                                                           app.session()->playthrough(),
                                                           app.session()->party().snapshot().formation)
                                             .party,
                    "Slot preview did not update");
            app.key(VK_F9);
            for(unsigned i = 0; i < index; ++i) tap(tt::InputAction::South);
            before = now();
            tap(tt::InputAction::Confirm);
            const auto submission = now() - before;
            report["load_submit_ns"].push_back(submission);
            require(submission < 100000000, "Load confirmation blocked");
            const auto* prior = app.session();
            finishLoad();
            require(app.session() != prior && app.session()->freeToMove(),
                    "Selected slot did not restore field control");
        }
        app.key(VK_F5);
        capture("records-three-slots.ppm");
        for(const auto& preview : menu().recordPreviews) require(preview.valid, "Slot preview missing");
        tap(tt::InputAction::Cancel);
        tap(tt::InputAction::Cancel);
        tap(tt::InputAction::Cancel);
        {
            std::ofstream out(saves / "slot3.json");
            out << "invalid";
        }
        app.key(VK_F9);
        tap(tt::InputAction::South);
        tap(tt::InputAction::South);
        const auto* published = app.session();
        tap(tt::InputAction::Confirm);
        finishLoad();
        require(app.session() == published, "Bad slot replaced the active session");

        Driver resumed(content, output, {}, saves);
        resumed.openTitleMenu();
        resumed.selectTitle(1);
        require(resumed.menu().recordPreviews[0].valid, "Continue bypassed records or displayed stale previews");
        resumed.capture("continue-three-slots.ppm");
        resumed.tap(tt::InputAction::Confirm);
        const auto* selection = resumed.app.session();
        resumed.finishLoad();
        require(resumed.app.session() != selection && resumed.app.session()->freeToMove(),
                "Continue did not restore field control");
        report["three_slots_save_load_continue_and_corruption_verified"] = true;
        report["black_transition_before_async_load_verified"] = true;
        report["nonblocking_records_entry_and_live_preview_verified"] = true;
    }

    void checkpoint() {
        advance(1);
        require(app.session() && app.session()->freeToMove(), "Startup checkpoint did not restore field control");
        capture("startup-load.ppm");
        report["startup_checkpoint_loaded"] = true;
    }

    void checkpointBattle() {
        advance(1);
        require(app.session() && app.session()->freeToMove(), "Startup checkpoint did not restore field control");
        for(unsigned i = 0; i < 3000 && !app.session()->battling(); ++i) {
            if(app.session()->freeToMove())
                step(tt::InputAction::North);
            else
                step(i % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        }
        require(app.session()->battling(), "Checkpoint did not trigger the Huang Zhong battle");
        bool huangZhong = false;
        for(const auto& unit : app.session()->battle().state.units)
            if(!unit.ally && unit.enemyId == 80) huangZhong = true;
        require(huangZhong, "Checkpoint battle is not the Huang Zhong encounter");
        report["checkpoint_battle_triggered"] = true;
    }

public:
    Driver(const tt::fs::path& resourceRoot, const tt::fs::path& outputRoot, const tt::fs::path& load,
           const tt::fs::path& saveRoot)
        : content(resourceRoot), output(outputRoot), saves(saveRoot), app(content, saves, load) {
        // A controller plugged into the test machine must not steer the checks.
        app.setGamepadEnabled(false);
        step();
    }

    tt::Json run(const std::wstring& mode) {
        if(mode == L"opening")
            opening();
        else if(mode == L"startup")
            startup();
        else if(mode == L"world")
            world();
        else if(mode == L"records")
            records();
        else if(mode == L"gamepad")
            gamepad();
        else if(mode == L"load")
            checkpoint();
        else if(mode == L"checkpoint-battle")
            checkpointBattle();
        else
            throw std::runtime_error("Unknown application test");
        report["simulation_frames"] = frames;
        report["record_io_complete"] = true;
        if(mode == L"records") report["save_directory"] = saves.filename().u8string();
        if(app.session()) report["world"] = app.session()->observe();
        return report;
    }
};

class LaunchedClient {
    PROCESS_INFORMATION process{};

public:
    explicit LaunchedClient(const tt::fs::path& executable) {
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_HIDE;
        require(CreateProcessW(executable.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                               &process),
                "Cannot start packaged game");
        CloseHandle(process.hThread);
    }
    ~LaunchedClient() {
        if(WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT) {
            TerminateProcess(process.hProcess, 1);
            WaitForSingleObject(process.hProcess, 2000);
        }
        CloseHandle(process.hProcess);
    }
    HWND window() const {
        struct Search {
            DWORD pid;
            HWND window;
        };
        Search search{ process.dwProcessId, nullptr };
        EnumWindows(
            [](HWND window, LPARAM data) -> BOOL {
                auto& result = *reinterpret_cast<Search*>(data);
                DWORD pid = 0;
                GetWindowThreadProcessId(window, &pid);
                if(pid != result.pid) return TRUE;
                wchar_t name[64]{};
                GetClassNameW(window, name, 64);
                if(std::wstring_view(name) != L"SDL_app") return TRUE;
                wchar_t title[128]{};
                GetWindowTextW(window, title, 128);
                if(std::wstring_view(title).find(L"吞食天地") == std::wstring_view::npos) return TRUE;
                result.window = window;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&search));
        return search.window;
    }
    bool running() const { return WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT; }
    void close(HWND window) const {
        require(PostMessageW(window, WM_CLOSE, 0, 0), "Cannot close packaged game window");
        require(WaitForSingleObject(process.hProcess, 5000) == WAIT_OBJECT_0, "Packaged game did not exit");
        DWORD code = 1;
        require(GetExitCodeProcess(process.hProcess, &code) && code == 0, "Packaged game exited with an error");
    }
};

tt::Json launchCheck(const tt::fs::path& executable) {
    LaunchedClient client(executable);
    HWND window = nullptr;
    const auto limit = now() + 15000000000ull;
    while(!(window = client.window())) {
        require(client.running() && now() < limit, "Packaged game window did not appear");
        std::this_thread::sleep_for(20ms);
    }
    DWORD_PTR reply = 0;
    require(SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 5000, &reply),
            "Packaged game did not process window messages");
    client.close(window);
    return { { "message_loop_verified", true }, { "simulation_frames", 0 } };
}

tt::Json audioCheck(const tt::fs::path& content) {
    tt::Content data(content);
    SdlAudioDevice audio{ tt::ResourceBundle(content) };
    tt::FramePacer pacer;
    const auto progress = data.soundCommand(tt::SoundSignal::Progress);
    const auto falling = data.soundCommand(tt::SoundSignal::Falling);
    std::vector<tt::PlaybackRequest> pending{ tt::MusicId(4), progress, falling };
    bool muted = false, pauseVerified = false;
    unsigned frames = 0;
    uint64_t pauseDelta = 0;
    const auto started = now();
    while(frames < 60) {
        const auto timestamp = now();
        for(unsigned i = 0, count = pacer.due(timestamp, true); i < count && frames < 60; ++i) {
            if(frames == 10) pending.push_back(tt::MusicId::Victory);
            if(frames == 20 || frames == 40) muted = !muted;
            audio.pump(pending, true, muted);
            const auto rendered = audio.framesRendered();
            audio.pump(pending, true, muted, false);
            require(audio.framesRendered() == rendered, "Idle pump rendered an extra block");
            ++frames;
            if(frames == 30) {
                audio.pump(pending, false, muted, false);
                const auto sample = audio.playedSamples();
                pending.push_back(progress);
                std::this_thread::sleep_for(150ms);
                audio.pump(pending, false, muted, false);
                const auto current = audio.playedSamples();
                pauseDelta = current >= sample ? current - sample : UINT64_MAX;
                require(pauseDelta <= 735 && pending == std::vector<tt::PlaybackRequest>{ progress },
                        "Pause advanced audio or consumed queued effects");
                pauseVerified = true;
                pacer.reset();
                break;
            }
        }
        std::this_thread::sleep_for(1ms);
    }
    require(audio.available() && audio.framesRendered() == 60 && audio.playedSamples() && pauseVerified,
            "Timed device playback check failed");
    return { { "pause_verified", pauseVerified },
             { "pause_sample_delta", pauseDelta },
             { "elapsed_nanoseconds", now() - started },
             { "device_available", audio.available() },
             { "device_played_samples", audio.playedSamples() },
             { "audio_frames_rendered", audio.framesRendered() },
             { "blocks_submitted", audio.blocksSubmitted() },
             { "effect_requests", audio.soundCommandsSubmitted() },
             { "backpressure_resets", audio.overflowResets() },
             { "pcm_writes", audio.pcmWrites() },
             { "simulation_frames", frames } };
}
}

int wmain(int argc, wchar_t** argv) {
    if(argc < 4 || argc > 5) {
        std::cerr << "Usage: tunshi_windows_checks mode content-or-client output [checkpoint]\n";
        return 1;
    }
    const std::wstring mode = argv[1];
    const tt::fs::path input = tt::fs::absolute(argv[2]), output = tt::fs::absolute(argv[3]);
    const tt::fs::path load = argc == 5 ? tt::fs::path(argv[4]) : tt::fs::path();
    int status = 0;
    tt::Json report;
    try {
        tt::fs::create_directories(output);
        const auto saves = output / ("saves-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(now()));
        if(mode == L"load" && load.empty()) throw std::runtime_error("Load check requires an isolated checkpoint");
        if(mode == L"launch")
            report = launchCheck(input);
        else if(mode == L"audio")
            report = audioCheck(input);
        else if(mode == L"smoke") {
            report = tt::Json::object();
            const std::pair<const char*, const wchar_t*> checks[] = {
                { "startup", L"startup" },
                { "world", L"world" },
                { "records", L"records" },
                { "gamepad", L"gamepad" },
            };
            for(const auto& [name, subMode] : checks) {
                const auto subOut = output / name;
                tt::fs::create_directories(subOut);
                report[name] = Driver(input, subOut, load, saves / name).run(subMode);
            }
            report["audio"] = audioCheck(input);
        } else
            report = Driver(input, output, load, saves).run(mode);
        report["passed"] = true;
    } catch(const std::exception& e) {
        status = 1;
        report = { { "passed", false }, { "error", e.what() } };
        std::cerr << e.what() << '\n';
    }
    report["real_user_saves_used"] = false;
    std::ofstream out(output / "report.json");
    out << report.dump(2) << '\n';
    return out ? status : 1;
}
