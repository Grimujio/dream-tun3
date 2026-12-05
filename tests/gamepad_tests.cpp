#include "tt/app/gamepad.hpp"
#include "tt/app/keyboard.hpp"
#ifdef _WIN32
#include "../src/platform/game_preferences.hpp"
#include "../src/platform/win32_gamepad.hpp"
#include <fstream>
#endif
#include <iostream>
#include <stdexcept>

int main() {
    using tt::GamepadControl;
    using tt::InputAction;
    using tt::KeyAction;
    auto check = [](bool ok, const char* message) {
        if(!ok) throw std::runtime_error(message);
    };
    const auto control = [](GamepadControl value) { return unsigned(value); };
    const auto state = [](uint32_t buttons = 0, int16_t axis1 = 0, int16_t axis2 = 0, uint8_t hat = 0) {
        tt::GamepadState result;
        result.connected = true;
        result.buttons = buttons;
        result.axes[0] = axis1;
        result.axes[1] = axis2;
        result.hat = hat;
        return result;
    };

    check(tt::GamepadBindings::down(control(GamepadControl::Button1), state(0x1)), "Button1 did not press");
    check(tt::GamepadBindings::down(control(GamepadControl::Button16), state(1u << 15)), "Button16 did not press");
    check(!tt::GamepadBindings::down(control(GamepadControl::Button1), tt::GamepadState{}),
          "Disconnected pad reported a button");
    check(tt::GamepadBindings::down(control(GamepadControl::Axis1Minus), state(0, -12000)),
          "Axis1 minus did not press");
    check(!tt::GamepadBindings::down(control(GamepadControl::Axis1Minus), state(0, -11999)),
          "Axis inside the deadzone pressed");
    check(tt::GamepadBindings::down(control(GamepadControl::Axis1Plus), state(0, 12000)), "Axis1 plus did not press");
    check(tt::GamepadBindings::down(control(GamepadControl::Axis2Minus), state(0, 0, -12000)),
          "Axis2 minus did not press");
    check(tt::GamepadBindings::down(control(GamepadControl::HatUp), state(0, 0, 0, 0x1)), "Hat up did not press");
    check(tt::GamepadBindings::down(control(GamepadControl::HatLeft), state(0, 0, 0, 0x8)), "Hat left did not press");
    check(!tt::GamepadBindings::supported(0) && !tt::GamepadBindings::supported(control(GamepadControl::Count)),
          "Control range changed");
    check(tt::GamepadBindings::active(state(0, 0, 0, 0x1)), "Hat activity was not reported");
    check(tt::GamepadBindings::active(state(0, 12000)), "Axis activity was not reported");
    check(!tt::GamepadBindings::active(state(0)), "Idle pad reported activity");
    check(!tt::GamepadBindings::active(tt::GamepadState{}), "Disconnected pad reported activity");

    tt::GamepadBindings bindings;
    // A pad starts with nothing bound; the player assigns every action.
    check(bindings.actions(state(0x1)).empty(), "An unassigned pad produced input");
    check(bindings.actions(state(0, 12000)).empty(), "An unassigned stick produced input");
    check(bindings.pressed(state(0xFFFF), tt::GamepadState{}).empty(), "An unassigned pad published edges");
    check(bindings.replace(tt::GamepadBindings::Table{}), "An all-empty pad table was rejected");

    check(bindings.rebind(KeyAction::Confirm, control(GamepadControl::Button1)), "Confirm rebind was rejected");
    check(bindings.rebind(KeyAction::Cancel, control(GamepadControl::Button2)), "Cancel rebind was rejected");
    check(bindings.rebind(KeyAction::Menu, control(GamepadControl::Button3)), "Menu rebind was rejected");
    check(bindings.rebind(KeyAction::WorldMap, control(GamepadControl::Button4)), "WorldMap rebind was rejected");
    check(bindings.rebind(KeyAction::Save, control(GamepadControl::Button5)), "Hotkey rebind was rejected");
    auto assigned = bindings.entries();
    assigned[unsigned(KeyAction::North)] = { control(GamepadControl::HatUp), control(GamepadControl::Axis1Minus), 0 };
    assigned[unsigned(KeyAction::South)] = { control(GamepadControl::HatDown), control(GamepadControl::Axis1Plus), 0 };
    assigned[unsigned(KeyAction::West)] = { control(GamepadControl::HatLeft), control(GamepadControl::Axis2Minus), 0 };
    assigned[unsigned(KeyAction::East)] = { control(GamepadControl::HatRight), control(GamepadControl::Axis2Plus), 0 };
    check(bindings.replace(assigned), "A mixed hat and stick table was rejected");

    check(bindings.actions(state(0x1)).has(InputAction::Confirm), "Button1 did not confirm");
    check(bindings.actions(state(0x2)).has(InputAction::Cancel), "Button2 did not cancel");
    check(bindings.actions(state(0x4)).has(InputAction::Menu), "Button3 did not open the menu");
    check(bindings.actions(state(0x8)).has(InputAction::WorldMap), "Button4 did not open the map");
    for(auto entry : { std::pair<uint8_t, InputAction>{ 0x1, InputAction::North },
                       { 0x4, InputAction::South },
                       { 0x8, InputAction::West },
                       { 0x2, InputAction::East } })
        check(bindings.actions(state(0, 0, 0, entry.first)).has(entry.second), "Hat mapping mismatch");
    check(bindings.actions(state(0, -12000)).has(InputAction::North), "Stick up did not move north");
    check(bindings.actions(state(0, 12000)).has(InputAction::South), "Stick down did not move south");
    check(bindings.actions(state(0, 0, -12000)).has(InputAction::West), "Stick left did not move west");
    check(bindings.actions(state(0, 0, 12000)).has(InputAction::East), "Stick right did not move east");
    check(bindings.actions(state(0, -11999)).empty(), "Stick inside the deadzone produced input");
    const auto diagonal = bindings.actions(state(0, -30000, -30000));
    check(diagonal.has(InputAction::North) && diagonal.has(InputAction::West), "Diagonal tilt lost a direction");
    check(bindings.actions(state(0x10)).empty(), "A bound hotkey leaked into the held actions");
    check(bindings.actions(state(0)).empty(), "Idle pad produced input");
    check(bindings.actions(tt::GamepadState{}).empty(), "Disconnected pad produced input");

    const auto idle = state(0);
    const auto confirm = bindings.pressed(state(0x1), idle);
    check(confirm.size() == 1 && confirm.front() == KeyAction::Confirm, "Confirm edge was not published once");
    check(bindings.pressed(state(0x1), state(0x1)).empty(), "Held control repeated its edge");
    check(bindings.pressed(idle, state(0x1)).empty(), "Release published an edge");
    check(bindings.pressed(state(0x3), idle).size() == 2, "Two controls did not publish two edges");

    check(!bindings.rebind(KeyAction::Confirm, control(GamepadControl::Button2)),
          "Control owned by another action was accepted");
    check(!bindings.rebind(KeyAction::Confirm, 0), "Empty control was accepted");
    check(!bindings.rebind(KeyAction::Confirm, control(GamepadControl::Count)), "Out-of-range control was accepted");
    check(bindings.rebind(KeyAction::Confirm, control(GamepadControl::Button6)), "Valid rebind was rejected");
    check(bindings.actions(state(1u << 5)).has(InputAction::Confirm) &&
              !bindings.actions(state(0x1)).has(InputAction::Confirm),
          "Rebind did not replace the old control");
    check(bindings.holds(KeyAction::Save, state(0x10)) && !bindings.actions(state(0x10)).has(InputAction::Confirm),
          "Hotkey leaked into the held actions");
    const auto saved = bindings.pressed(state(0x10), idle);
    check(saved.size() == 1 && saved.front() == KeyAction::Save, "Hotkey edge was not published");

    // Capturing fills the free slots of an action so a pad can bind several
    // controls to one operation.
    tt::GamepadBindings captured;
    check(captured.bindCaptured(KeyAction::North, control(GamepadControl::HatUp)), "Hat capture was rejected");
    check(captured.holds(KeyAction::North, state(0, 0, 0, 0x1)), "Hat capture did not bind");
    check(captured.bindCaptured(KeyAction::North, control(GamepadControl::Axis1Minus)), "Axis capture was rejected");
    check(captured.holds(KeyAction::North, state(0, -12000)), "Axis capture did not bind");
    check(captured.entries()[unsigned(KeyAction::North)] ==
              tt::GamepadBindings::Controls{ control(GamepadControl::HatUp), control(GamepadControl::Axis1Minus), 0 },
          "Capture did not fill the slots in order");
    check(captured.bindCaptured(KeyAction::North, control(GamepadControl::HatUp)),
          "A repeated capture was not idempotent");
    tt::GamepadBindings full;
    check(full.bindCaptured(KeyAction::Confirm, control(GamepadControl::Button1)), "The first capture was rejected");
    check(full.bindCaptured(KeyAction::Confirm, control(GamepadControl::Button2)), "The second capture was rejected");
    check(full.bindCaptured(KeyAction::Confirm, control(GamepadControl::Button3)), "The third capture was rejected");
    check(full.bindCaptured(KeyAction::Confirm, control(GamepadControl::Button1)), "A repeated capture was rejected");
    check(!full.bindCaptured(KeyAction::Confirm, control(GamepadControl::Button4)), "A fourth control was accepted");
    check(!captured.bindCaptured(KeyAction::Confirm, control(GamepadControl::HatUp)),
          "A control owned by another action was accepted");

    auto stored = bindings.entries();
    tt::GamepadBindings loaded;
    check(loaded.replace(stored) && loaded.matches(KeyAction::Confirm, control(GamepadControl::Button6)),
          "Valid stored mapping was rejected");
    stored[unsigned(KeyAction::Cancel)] = { control(GamepadControl::Button6), 0, 0 };
    check(!loaded.replace(stored) && loaded.matches(KeyAction::Confirm, control(GamepadControl::Button6)),
          "Conflicting stored mapping was partially applied");
    stored = bindings.entries();
    stored[unsigned(KeyAction::Save)] = { control(GamepadControl::Count), 0, 0 };
    check(!loaded.replace(stored), "Unsupported stored control was accepted");
    check(loaded.replace(tt::GamepadBindings::Table{}), "An all-empty stored table was rejected");
    check(loaded.actions(state(0x1)).empty(), "A cleared table still produced input");
    bindings = {};
    check(bindings.actions(state(0x1)).empty(), "Reset did not leave the pad unassigned");

#ifdef _WIN32
    {
        const auto file = std::filesystem::temp_directory_path() / L"tunshi_gamepad_settings_test.json";
        struct Guard {
            std::filesystem::path path;
            ~Guard() {
                std::error_code ec;
                std::filesystem::remove(path, ec);
            }
        } guard{ file };
        std::error_code ec;
        std::filesystem::remove(file, ec);

        const auto defaults = loadGamePreferences(file);
        check(defaults.gamepad.actions(state(0x1)).empty(), "Missing settings did not leave the pad unassigned");

        GamePreferences preferences;
        check(preferences.gamepad.rebind(KeyAction::Confirm, control(GamepadControl::Button6)),
              "Test pad rebind failed");
        check(preferences.bindings.rebind(KeyAction::Confirm, 'X'), "Test key rebind failed");
        preferences.difficulty = tt::BattleDifficulty::Hard;
        preferences.volume = 35;
        saveGamePreferences(file, preferences);
        const auto reloaded = loadGamePreferences(file);
        check(reloaded.gamepad.matches(KeyAction::Confirm, control(GamepadControl::Button6)) &&
                  reloaded.bindings.matches(KeyAction::Confirm, 'X') &&
                  reloaded.difficulty == tt::BattleDifficulty::Hard && reloaded.volume == 35,
              "Saved game preferences did not round-trip");

        {
            std::ofstream legacy(file, std::ios::binary | std::ios::trunc);
            legacy << "{\"difficulty\":\"hard\"}";
        }
        const auto legacyLoaded = loadGamePreferences(file);
        check(legacyLoaded.difficulty == tt::BattleDifficulty::Hard && legacyLoaded.gamepad.actions(state(0x1)).empty(),
              "Settings without a pad table did not leave the pad unassigned");

        {
            std::ofstream invalid(file, std::ios::binary | std::ios::trunc);
            invalid << "{\"gamepadRaw\":[[1,2,3]]}";
        }
        check(loadGamePreferences(file).gamepad.actions(state(0x1)).empty(), "Malformed pad table was not ignored");

        XINPUT_STATE raw{};
        raw.Gamepad.wButtons = 0x1000 | 0x0020 | 0x0001; // A, Back, d-pad up
        raw.Gamepad.bLeftTrigger = 255;
        raw.Gamepad.sThumbLX = -32768;
        raw.Gamepad.sThumbLY = 32767;
        const auto converted = Win32Gamepad::convert(raw);
        check(converted.connected && converted.buttons == (0x1 | 0x40 | 0x400) && converted.hat == 0x1 &&
                  converted.axes[0] == -32768 && converted.axes[1] == 32767,
              "XInput state conversion mismatch");

        check(Win32Gamepad::choose({ false, false, false, false }, { false, false, false, false }) == 4,
              "Disconnected controllers produced a selection");
        check(Win32Gamepad::choose({ true, false, true, false }, { false, false, false, false }) == 0,
              "The first connected controller was not chosen");
        check(Win32Gamepad::choose({ true, false, true, false }, { false, false, true, false }) == 2,
              "An active controller did not take over an idle one");
        check(Win32Gamepad::choose({ true, true, false, false }, { true, true, false, false }) == 0,
              "An idle controller replaced an active one");

        DIJOYSTATE2 direct{};
        direct.rgbButtons[0] = 0x80;
        direct.rgbButtons[15] = 0x80;
        direct.rgdwPOV[0] = 9000; // d-pad right
        direct.lX = -20000;
        direct.lY = 20000;
        const auto pad = tt::Win32DirectInputGamepad::convert(direct);
        check(pad.connected && pad.buttons == (0x1 | (1u << 15)) && pad.hat == 0x2 && pad.axes[0] == -20000 &&
                  pad.axes[1] == 20000,
              "DirectInput state conversion mismatch");
        direct.rgdwPOV[0] = 0xFFFFFFFF;
        check(!(tt::Win32DirectInputGamepad::convert(direct).hat & 0x2), "Centered POV produced a direction");

        // The run-time library lookup must stay harmless without a controller.
        Win32Gamepad device;
        const auto polled = device.poll();
        if(!polled.connected)
            check(!polled.buttons && !polled.hat && !polled.axes[0] && !polled.axes[1] && !polled.axes[5],
                  "Disconnected poll reported input");
    }
#endif
    std::cout << "PASS gamepad raw controls, deadzone, edges, capture and preferences\n";
}
