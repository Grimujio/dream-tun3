#pragma once

#include "tt/render/viewport.hpp"
#include "tt/app/keyboard.hpp"
#include "tt/app/frame_pacer.hpp"
#include "tt/core/save_file.hpp"
#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "../platform/sdl_audio.hpp"
#include "../platform/sdl_client_surface.hpp"
#include "../platform/sdl_gamepad.hpp"
#include "../render/interface_ending_overlay.hpp"
#include "title_screen.hpp"
#include "world_trace.hpp"
#include <chrono>
#include <functional>
#include <future>

class WindowsApplication {
    tt::fs::path saveDirectory;
    tt::Content content;
    tt::WorldSaveSlots slots;
    TitleScreen title;
    std::unique_ptr<tt::WorldSession> world;
    SdlAudioDevice audio;
    tt::FramePacer pacer;
    tt::KeyboardBindings keyboard;
    tt::GamepadBindings gamepadKeys;
    SdlGamepadInput gamepadDevice;
    tt::GamepadState previousGamepad{};
    std::function<tt::GamepadState()> gamepadSource;
    bool gamepadEnabled = true;
    tt::BattleDifficulty difficulty = tt::BattleDifficulty::Easy;
    std::vector<tt::PlaybackRequest> pending{ tt::MusicId::Title };
    bool recordsFromTitle = false, suppressConfirm = false, muted = false;
    // Android starts in height-fitted letterboxing; the desktop client keeps
    // the historical full-window stretch.
    bool stretchFullscreenMode = true;
    unsigned slot = 0;
    SDL_Window* currentWindow = nullptr;
    std::future<std::unique_ptr<tt::WorldSession>> preparedWorld;
    std::future<std::unique_ptr<tt::WorldSession>> pendingLoad;
    bool loadBlackPresented = false;
    bool pendingCycleSave = false;
    std::future<std::array<tt::RecordPreview, 3>> preparedPreviews;
    std::array<tt::RecordPreview, 3> recordPreviews{};
    uint64_t previewRevision = 0, previewReadRevision = 0;
    bool haveRecordPreviews = false;
    std::optional<bool> requestedStart;
    tt::WorldLayeredFrame layeredFrame;
    tt::WorldTrace trace{ saveDirectory / "game.log" };
    uint32_t traceTicks = 0;
    // Fault recovery: the newest stable field state is kept in memory so a failing
    // frame can be rolled back instead of ending the game.
    std::optional<tt::Json> recovery;
    tt::WorldSession* recoveryOwner = nullptr;
    uint32_t recoveryTick = 0, lastFaultTick = 0;
    unsigned recentFaults = 0;
    std::function<void(const std::string& report, bool resumed)> faultReporter;
    static constexpr uint32_t recoveryInterval = 120;
    static constexpr unsigned faultLimit = 3;
    // Background work that already failed is consumed so it cannot fail again.
    template <class Work> static void dropFailure(Work& work) {
        if(!work.valid()) return;
        try {
            if(work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) work.get();
        } catch(...) {}
    }
    void captureRecovery() {
        if(!world || !world->canSave()) return;
        if(recoveryOwner != world.get()) {
            recoveryOwner = world.get();
            recovery.reset();
        }
        if(recovery && traceTicks - recoveryTick < recoveryInterval) return;
        try {
            recovery = world->checkpoint();
            recoveryTick = traceTicks;
        } catch(const std::exception&) {
            // An unstable moment keeps the previous snapshot.
        }
    }
    std::string faultContext() const {
        if(!world) return "title screen";
        try {
            const auto state = world->observe();
            return "map " + state.at("map").dump() + "/" + state.at("visual").dump() + ", event " +
                   state.at("node").dump() + ", operation " + state.at("last_operation").dump() + ", frame " +
                   state.at("frame").dump();
        } catch(const std::exception&) { return "world state unavailable"; }
    }
    // Called with the failure of a frame, an input or a paint. Rolls the game back to the
    // newest snapshot (or to the title screen), reports, and returns whether to keep running.
    bool recover(const std::string& detail) {
        const bool inWindow = traceTicks - lastFaultTick < 600;
        lastFaultTick = traceTicks;
        recentFaults = inWindow ? recentFaults + 1 : 1;
        const auto context = faultContext();
        const bool resumable = recovery && recoveryOwner == world.get() && recentFaults <= faultLimit;
        trace.note(context + ": " + detail);
        std::unique_ptr<tt::WorldSession> restored;
        if(resumable) {
            try {
                restored = tt::WorldSession::fromCheckpoint(content, *recovery);
            } catch(const std::exception& error) {
                trace.note(std::string("snapshot restore failed: ") + error.what());
            }
        }
        // The live world may hold whatever broke; it is never continued.
        world.reset();
        requestedStart.reset();
        dropFailure(preparedWorld);
        dropFailure(preparedPreviews);
        dropFailure(pendingLoad);
        audio.stop();
        pending.clear();
        const bool resumed = bool(restored);
        if(!restored)
            returnToTitle();
        else {
            world = std::move(restored);
            // The snapshot still describes the restored world, so a repeat fault can roll back again.
            recoveryOwner = world.get();
            world->setBattleDifficulty(difficulty);
            suppressConfirm = true;
            pacer.reset();
            world->recordFeedback(true, "游戏出错，已回到片刻之前并记录报告");
            collect();
        }
        if(faultReporter) faultReporter("where: " + context + "\nerror: " + detail + "\n\n" + trace.tail(), resumed);
        return recentFaults <= faultLimit;
    }
    // One dispatch path for both devices: the keyboard resolves a key code and
    // the gamepad resolves a control, then both publish the same key actions.
    void pressKeyAction(tt::KeyAction action) {
        using tt::KeyAction;
        if(action == KeyAction::Mute) {
            muted = !muted;
            return;
        }
        if(requestedStart || pendingLoad.valid()) return;
        if(!world) {
            if(title.attracting()) {
                if(action == KeyAction::Confirm || action == KeyAction::Menu) title.activateMenu();
                return;
            }
            if(title.transitioning()) return;
            if(action == KeyAction::North) {
                title.noteMenuInput();
                title.choice = 0;
            } else if(action == KeyAction::South) {
                title.noteMenuInput();
                title.choice = 1;
            } else if(action == KeyAction::Confirm || action == KeyAction::Menu)
                start(title.choice == 1);
            else if(action == KeyAction::Cancel)
                title.resetAttract();
            return;
        }
        if(action == KeyAction::Restart) {
            start();
            return;
        }
        if(world->ending()) {
            if(action == KeyAction::Confirm) {
                if(world->canStartNextCycle()) {
                    world->startNextCycle();
                    pendingCycleSave = true;
                    suppressConfirm = true;
                    pacer.reset();
                    audio.stop();
                    pending.clear();
                } else
                    returnToTitle();
            } else if(action == KeyAction::Cancel)
                returnToTitle();
            return;
        }
        if(world->finished() && action == KeyAction::Confirm) {
            start();
            return;
        }
        if(world->finished() && action == KeyAction::Cancel) {
            returnToTitle();
            return;
        }
        if(world->canSave()) {
            if(action == KeyAction::Save) {
                world->openRecords(tt::RecordAction::Save);
                recordIO();
            } else if(action == KeyAction::Load) {
                world->openRecords(tt::RecordAction::Load);
                recordIO();
            }
        }
    }
    // Discrete edges reach the title menu and the hotkeys; the held mask feeds
    // the frame input the domain samples.
    tt::InputActions pollGamepad(bool enabled) {
        if(!gamepadEnabled || !enabled) return {};
        const auto state = gamepadSource ? gamepadSource() : gamepadDevice.poll();
        for(const auto action : gamepadKeys.pressed(state, previousGamepad)) pressKeyAction(action);
        previousGamepad = state;
        return gamepadKeys.actions(state);
    }
    void collect() {
        if(world) {
            auto requests = world->drainAudio();
            pending.insert(pending.end(), requests.begin(), requests.end());
        }
    }
    void prepareRecordPreviews() {
        if(preparedPreviews.valid()) return;
        previewReadRevision = previewRevision;
        preparedPreviews = std::async(std::launch::async, [this] { return slots.previews(); });
    }
    void collectRecordPreviews() {
        using namespace std::chrono_literals;
        if(!preparedPreviews.valid() || preparedPreviews.wait_for(0ms) != std::future_status::ready) return;
        auto loaded = preparedPreviews.get();
        if(previewReadRevision == previewRevision) {
            recordPreviews = std::move(loaded);
            haveRecordPreviews = true;
        } else {
            prepareRecordPreviews();
            return;
        }
        if(world && world->interaction().kind == tt::WorldInteractionKind::Menu &&
           tt::isRecordPage(world->fieldInteraction().menuState().page))
            world->setRecordPreviews(recordPreviews);
    }
    void prepareStart() {
        if(!haveRecordPreviews) prepareRecordPreviews();
        if(!preparedWorld.valid())
            preparedWorld = std::async(std::launch::async, [this] {
                auto candidate = std::make_unique<tt::WorldSession>(content);
                candidate->newGame();
                candidate->render();
                return candidate;
            });
    }
    void completeStart() {
        using namespace std::chrono_literals;
        collectRecordPreviews();
        if(!requestedStart || preparedWorld.wait_for(0ms) != std::future_status::ready ||
           (*requestedStart && !haveRecordPreviews))
            return;
        auto candidate = preparedWorld.get();
        const bool records = *requestedStart;
        candidate->setBattleDifficulty(difficulty);
        if(records) {
            candidate->openLoadRecords();
            candidate->setRecordPreviews(recordPreviews);
        }
        audio.stop();
        pending.clear();
        world = std::move(candidate);
        recordsFromTitle = records;
        pendingCycleSave = false;
        requestedStart.reset();
        suppressConfirm = true;
        pacer.reset();
    }
    void start(bool records = false) {
        if(requestedStart) return;
        prepareStart();
        requestedStart = records;
        completeStart();
    }
    void returnToTitle() {
        world.reset();
        recordsFromTitle = false;
        pendingCycleSave = false;
        title.showMenu(1);
        suppressConfirm = true;
        audio.stop();
        pending = { tt::MusicId::Title };
        haveRecordPreviews = false;
        prepareStart();
    }
    void stepWorld(tt::InputActions held) {
        world->step(held);
        if(pendingCycleSave && world->canSave()) {
            pendingCycleSave = false;
            world->openRecords(tt::RecordAction::Save);
            recordIO();
        }
        if(recordsFromTitle && world->fieldInteraction().menuState().page == tt::MenuPage::Root) returnToTitle();
        recordIO();
        collect();
    }
    bool saveSlot() {
        try {
            slots.save(slot, *world);
            ++previewRevision;
            recordPreviews[slot] = tt::recordPreview(world->observe().at("frame"), world->playthrough(),
                                                     world->party().snapshot().formation);
            haveRecordPreviews = true;
            world->setRecordPreviews(recordPreviews);
            world->recordFeedback(true, "已保存");
            return true;
        } catch(const tt::SaveError& e) {
            world->recordFeedback(false, e.detail());
            return false;
        }
    }
    bool loadSlot(bool emptyStartsNewGame = false) {
        if(pendingLoad.valid()) return false;
        loadBlackPresented = false;
        pendingLoad = std::async(std::launch::async, [this, selected = slot, emptyStartsNewGame] {
            return slots.load(selected, emptyStartsNewGame);
        });
        suppressConfirm = true;
        return true;
    }
    void completeLoad() {
        using namespace std::chrono_literals;
        if(!pendingLoad.valid() || !loadBlackPresented || pendingLoad.wait_for(0ms) != std::future_status::ready)
            return;
        try {
            auto next = pendingLoad.get();
            next->setBattleDifficulty(difficulty);
            audio.stop();
            pending.clear();
            world = std::move(next);
            recordsFromTitle = false;
            pendingCycleSave = false;
            suppressConfirm = true;
            pacer.reset();
            world->recordFeedback(true, "已读取");
            collect();
            if(currentWindow) SDL_SetWindowTitle(currentWindow, u8"吞食天地 III · 已读取");
        } catch(const tt::SaveError& e) {
            if(world) world->recordFeedback(false, e.detail());
            collect();
            pacer.reset();
            suppressConfirm = true;
            if(currentWindow) SDL_SetWindowTitle(currentWindow, u8"吞食天地 III · 无法读取该存档");
        }
    }
    void recordIO() {
        collectRecordPreviews();
        if(!world) return;
        if(const auto request = world->takeRecordRequest()) {
            slot = request->slot;
            const bool saved = request->action == tt::RecordAction::Save;
            const bool success = saved ? saveSlot() : loadSlot(recordsFromTitle);
            if(currentWindow)
                SDL_SetWindowTitle(currentWindow,
                                   success
                                       ? (saved ? u8"吞食天地 III · 已保存" : u8"吞食天地 III · 正在载入")
                                       : (saved ? u8"吞食天地 III · 当前无法保存" : u8"吞食天地 III · 无法读取该存档"));
        }
        if(world->interaction().kind == tt::WorldInteractionKind::Menu &&
           tt::isRecordPage(world->fieldInteraction().menuState().page) &&
           !world->fieldInteraction().menuState().recordPreviewsLoaded)
            world->setRecordPreviews(recordPreviews);
    }

public:
    WindowsApplication(const tt::fs::path& contentRoot, const tt::fs::path& saveDirectory,
                       const tt::fs::path& checkpoint = {})
        : saveDirectory(saveDirectory), content(contentRoot), slots(content, saveDirectory),
          title(tt::ResourceBundle(content)), audio(tt::ResourceBundle(content)) {
        prepareRecordPreviews();
        if(checkpoint.empty())
            prepareStart();
        else {
            world = tt::WorldSession::fromSave(content, checkpoint);
            pending.clear();
            suppressConfirm = true;
        }
    }
    const TitleScreen& titleScreen() const { return title; }
    const tt::WorldSession* session() const { return world.get(); }
    // The diagnostic trail is switched once at startup from the saved game settings.
    void setLogging(bool on) { trace.setEnabled(on); }
    // Receives every recovered fault: the report text and whether the game resumed.
    void setFaultReporter(std::function<void(const std::string& report, bool resumed)> reporter) {
        faultReporter = std::move(reporter);
    }
    const SdlAudioDevice& audioDevice() const { return audio; }
    bool loading() const { return pendingLoad.valid(); }
    bool stretchFullscreen() const { return stretchFullscreenMode; }
    void setStretchFullscreen(bool enabled) { stretchFullscreenMode = enabled; }
    std::vector<uint32_t> render(bool windowDetail = false, double renderAlpha = 1.0) {
        if(loading()) return std::vector<uint32_t>(tt::gameFrame.pixels(), 0);
        if(!world) return title.render();
        auto pixels = world->render(windowDetail, renderAlpha);
        if(world->ending()) tt::drawEndingPrompt(content, pixels, world->playthrough(), world->canStartNextCycle());
        return pixels;
    }
    const tt::KeyboardBindings& bindings() const { return keyboard; }
    void setBindings(const tt::KeyboardBindings& bindings) { keyboard = bindings; }
    const tt::GamepadBindings& gamepadBindings() const { return gamepadKeys; }
    void setGamepadBindings(const tt::GamepadBindings& bindings) { gamepadKeys = bindings; }
    void setGamepadEnabled(bool enabled) { gamepadEnabled = enabled; }
    void setGamepadSource(std::function<tt::GamepadState()> source) { gamepadSource = std::move(source); }
    tt::BattleDifficulty battleDifficulty() const { return difficulty; }
    void setDifficulty(tt::BattleDifficulty mode) {
        difficulty = mode;
        if(world) world->setBattleDifficulty(mode);
    }
    unsigned audioVolume() const { return audio.volume(); }
    void setVolume(unsigned percent) { audio.setVolume(percent); }
    void key(unsigned code) {
        using tt::KeyAction;
        try {
            for(unsigned index = 0; index < unsigned(KeyAction::Count); ++index)
                if(keyboard.matches(KeyAction(index), code)) {
                    pressKeyAction(KeyAction(index));
                    return;
                }
            // The unassigned space bar still confirms on the title screen.
            if(!world && keyboard.titleConfirm(code)) pressKeyAction(KeyAction::Confirm);
        } catch(const std::exception& e) {
            if(!recover(e.what())) throw;
        } catch(...) {
            if(!recover("unknown exception")) throw;
        }
    }
    FrameViewport frameViewport(bool menu) const {
        const auto size = tt::gameFrame;
        return { size.width, size.height, size.width, menu ? tt::menuPlaneWidth : size.width, !stretchFullscreenMode };
    }
    void click(int x, int y, int width, int height) {
        if(world || requestedStart || !frameViewport(false).mapInput(x, y, width, height)) return;
        if(title.attracting())
            title.activateMenu();
        else if(title.menuReady() && y >= 132 && y < 166) {
            title.choice = y < 149 ? 0 : 1;
            start(title.choice == 1);
        }
    }
    bool paint(SdlClientSurface& surface) {
        try {
            return present(surface);
        } catch(const std::exception& e) {
            if(!recover(e.what())) throw;
        } catch(...) {
            if(!recover("unknown exception")) throw;
        }
        return present(surface);
    }
    bool present(SdlClientSurface& surface) {
        if(world && !loading() && world->buildLayeredFrame(layeredFrame, pacer.alpha())) {
            if(!surface.presentLayered(layeredFrame, !stretchFullscreenMode)) return false;
            if(pendingLoad.valid()) loadBlackPresented = true;
            return true;
        }
        const auto image = render(true, pacer.alpha());
        const auto interaction = world && !loading() ? world->interaction().kind : tt::WorldInteractionKind::None;
        // The original menu and shop planes draw a centered 256-pixel image in the 320-pixel frame.
        const bool menuPlane =
            interaction == tt::WorldInteractionKind::Menu || interaction == tt::WorldInteractionKind::Shop;
        auto viewport = frameViewport(menuPlane);
        if(image.size() == tt::gameFrame.pixels() * tt::battleDetailScale * tt::battleDetailScale) {
            viewport.width *= tt::battleDetailScale;
            viewport.height *= tt::battleDetailScale;
            viewport.cropWidth = viewport.stride = viewport.width;
        }
        if(!surface.present(image, viewport)) return false;
        if(pendingLoad.valid()) loadBlackPresented = true;
        return true;
    }
    void focus(bool active) {
        pacer.reset();
        if(!active) audio.pump(pending, false, muted, false);
    }
    unsigned tick(SDL_Window* window, uint64_t timestamp, bool enabled, tt::InputActions held) {
        currentWindow = window;
        try {
            return advance(timestamp, enabled, held);
        } catch(const std::exception& e) {
            if(!recover(e.what())) throw;
        } catch(...) {
            if(!recover("unknown exception")) throw;
        }
        audio.pump(pending, false, muted, false);
        return 0;
    }
    unsigned advance(uint64_t timestamp, bool enabled, tt::InputActions held) {
        completeStart();
        completeLoad();
        if(loading()) {
            audio.pump(pending, false, muted, false);
            return 0;
        }
        held |= pollGamepad(enabled);
        const unsigned count = pacer.due(timestamp, enabled);
        if(suppressConfirm) {
            if(!held.any(tt::battleConfirmActions)) suppressConfirm = false;
            held = held.without(tt::battleConfirmActions);
        }
        for(unsigned i = 0; i < count; ++i) {
            if(!requestedStart) {
                if(world)
                    stepWorld(held);
                else
                    title.advance();
            }
            captureRecovery();
            trace.step(world.get(), ++traceTicks);
            if(loading()) {
                audio.pump(pending, false, muted, false);
                return i + 1;
            }
            audio.pump(pending, enabled, muted);
        }
        if(!count) audio.pump(pending, enabled, muted, false);
        return count;
    }
};
