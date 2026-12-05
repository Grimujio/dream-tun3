#pragma once
#include <windows.h>
#include <xinput.h>
#include <array>
#include "win32_dinput_gamepad.hpp"
#include "tt/app/gamepad.hpp"

// Polls XInput controllers. The library is resolved at run time, so the client
// still starts on systems without an XInput DLL and needs no import library.
class Win32Gamepad {
    using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    HMODULE library = nullptr;
    GetState getState = nullptr;

public:
    Win32Gamepad() {
        for(const wchar_t* name : { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" }) {
            library = LoadLibraryW(name);
            if(!library) continue;
            auto entry = reinterpret_cast<void*>(GetProcAddress(library, "XInputGetState"));
            getState = reinterpret_cast<GetState>(entry);
            if(getState) break;
            FreeLibrary(library);
            library = nullptr;
        }
    }
    Win32Gamepad(const Win32Gamepad&) = delete;
    Win32Gamepad& operator=(const Win32Gamepad&) = delete;
    ~Win32Gamepad() {
        if(library) FreeLibrary(library);
    }

    // XInput reports into the raw control space: the ten digital buttons become
    // Button1..10, the triggers Button11/12, the d-pad the hat, and the two
    // sticks axes 1/2 and 3/4.
    static tt::GamepadState convert(const XINPUT_STATE& state) {
        tt::GamepadState result;
        result.connected = true;
        static constexpr struct {
            uint16_t mask;
            unsigned button;
        } buttons[]{ { 0x1000, 1 }, { 0x2000, 2 }, { 0x4000, 3 }, { 0x8000, 4 }, { 0x0100, 5 },
                     { 0x0200, 6 }, { 0x0020, 7 }, { 0x0010, 8 }, { 0x0040, 9 }, { 0x0080, 10 } };
        for(const auto& row : buttons)
            if(state.Gamepad.wButtons & row.mask) result.buttons |= 1u << (row.button - 1);
        if(state.Gamepad.bLeftTrigger >= tt::GamepadBindings::triggerThreshold) result.buttons |= 1u << 10;
        if(state.Gamepad.bRightTrigger >= tt::GamepadBindings::triggerThreshold) result.buttons |= 1u << 11;
        if(state.Gamepad.wButtons & 0x0001) result.hat |= 0x1;
        if(state.Gamepad.wButtons & 0x0008) result.hat |= 0x2;
        if(state.Gamepad.wButtons & 0x0002) result.hat |= 0x4;
        if(state.Gamepad.wButtons & 0x0004) result.hat |= 0x8;
        result.axes[0] = state.Gamepad.sThumbLX;
        result.axes[1] = state.Gamepad.sThumbLY;
        result.axes[2] = state.Gamepad.sThumbRX;
        result.axes[3] = state.Gamepad.sThumbRY;
        return result;
    }

    // The first connected controller wins; a controller that reports input takes
    // over from an idle one so the pad in hand always drives the game. Returns 4
    // when no controller is connected.
    static DWORD choose(const std::array<bool, 4>& connected, const std::array<bool, 4>& active) {
        DWORD chosen = 4;
        bool chosenActive = false;
        for(DWORD index = 0; index < 4; ++index) {
            if(!connected[index]) continue;
            if(chosen != 4 && (!active[index] || chosenActive)) continue;
            chosen = index;
            chosenActive = active[index];
        }
        return chosen;
    }

    tt::GamepadState poll() const {
        if(!getState) return {};
        std::array<bool, 4> connected{}, active{};
        std::array<XINPUT_STATE, 4> states{};
        for(DWORD index = 0; index < 4; ++index) {
            if(getState(index, &states[index]) != ERROR_SUCCESS) continue;
            connected[index] = true;
            active[index] = tt::GamepadBindings::active(convert(states[index]));
        }
        const DWORD chosen = choose(connected, active);
        if(chosen == 4) return {};
        return convert(states[chosen]);
    }
};

// Both sources behind one poll: XInput slots first, then a DirectInput pad.
// Whichever reports input wins so the pad in hand always drives the game.
class Win32GamepadInput {
public:
    tt::GamepadState poll(HWND window) {
        const auto xbox = xboxPad.poll();
        const auto direct = directInput.poll(window);
        if(tt::GamepadBindings::active(xbox)) return xbox;
        if(tt::GamepadBindings::active(direct)) return direct;
        if(xbox.connected) return xbox;
        return direct;
    }

private:
    Win32Gamepad xboxPad;
    tt::Win32DirectInputGamepad directInput;
};
