#pragma once
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <array>
#include "tt/app/gamepad.hpp"

namespace tt {
// Reads the first attached DirectInput controller. Generic HID pads (most low
// cost and older models) report here instead of an XInput slot, so the state is
// translated into the raw control space the bindings expect: reported buttons
// keep their report order, all six axes are exposed in both directions and the
// d-pad arrives on the hat.
class Win32DirectInputGamepad {
public:
    Win32DirectInputGamepad() {
        if(FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                     reinterpret_cast<LPVOID*>(&input), nullptr)))
            input = nullptr;
    }
    Win32DirectInputGamepad(const Win32DirectInputGamepad&) = delete;
    Win32DirectInputGamepad& operator=(const Win32DirectInputGamepad&) = delete;
    ~Win32DirectInputGamepad() {
        release();
        if(input) input->Release();
    }

    // Axes must already be normalized to the symmetric range so the pure layer
    // can apply one deadzone to every source.
    static int16_t normalize(int32_t raw, int32_t low, int32_t high) {
        const int32_t center = low + (high - low) / 2;
        const int32_t half = (high - low) / 2;
        if(half <= 0) return 0;
        int64_t scaled = (int64_t(raw - center) * 32767) / half;
        if(scaled < -32768) scaled = -32768;
        if(scaled > 32767) scaled = 32767;
        return int16_t(scaled);
    }

    static GamepadState convert(const DIJOYSTATE2& state) {
        GamepadState result;
        result.connected = true;
        for(unsigned index = 0; index < gamepadButtonCount; ++index)
            if(state.rgbButtons[index] & 0x80) result.buttons |= 1u << index;
        // The d-pad arrives as a POV hat in hundredths of a degree.
        const DWORD pov = state.rgdwPOV[0];
        if(pov != 0xFFFFFFFF && pov <= 35999) {
            // Sector 0 is up and every step of 4500 rotates one eighth turn.
            const unsigned sector = unsigned(pov / 4500) % 8;
            if(sector <= 1 || sector == 7) result.hat |= 0x1;
            if(sector >= 1 && sector <= 3) result.hat |= 0x2;
            if(sector >= 3 && sector <= 5) result.hat |= 0x4;
            if(sector >= 5) result.hat |= 0x8;
        }
        const LONG rawAxes[] = { state.lX, state.lY, state.lZ, state.lRx, state.lRy, state.lRz };
        for(unsigned axis = 0; axis < gamepadAxisCount; ++axis) result.axes[axis] = static_cast<int16_t>(rawAxes[axis]);
        return result;
    }

    GamepadState poll(HWND window) {
        if(!input) return {};
        if(!device && !open(window)) return {};
        device->Poll();
        DIJOYSTATE2 state{};
        if(FAILED(device->GetDeviceState(sizeof(state), &state))) {
            // A lost device is released so the next poll can enumerate again.
            release();
            return {};
        }
        GamepadState result = convert(state);
        const LONG rawAxes[] = { state.lX, state.lY, state.lZ, state.lRx, state.lRy, state.lRz };
        for(unsigned axis = 0; axis < gamepadAxisCount; ++axis)
            result.axes[axis] = normalize(rawAxes[axis], lows[axis], highs[axis]);
        return result;
    }

private:
    struct Discovery {
        DIDEVICEINSTANCEW instance{};
        bool found = false;
    };

    static BOOL CALLBACK discover(const DIDEVICEINSTANCEW* instance, void* context) {
        auto* target = static_cast<Discovery*>(context);
        target->instance = *instance;
        target->found = true;
        return DIENUM_STOP;
    }

    bool open(HWND window) {
        Discovery discovery;
        if(FAILED(input->EnumDevices(DI8DEVCLASS_GAMECTRL, discover, &discovery, DIEDFL_ATTACHEDONLY)) ||
           !discovery.found)
            return false;
        IDirectInputDevice8W* candidate = nullptr;
        if(FAILED(input->CreateDevice(discovery.instance.guidInstance, &candidate, nullptr)) || !candidate)
            return false;
        device = candidate;
        bool ready = SUCCEEDED(device->SetDataFormat(&c_dfDIJoystick2));
        if(ready) ready = SUCCEEDED(device->SetCooperativeLevel(window, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE));
        if(ready) prepareAxes();
        if(ready) ready = SUCCEEDED(device->Acquire());
        if(!ready) release();
        return ready;
    }

    void prepareAxes() {
        static constexpr DWORD offsets[] = { DIJOFS_X, DIJOFS_Y, DIJOFS_Z, DIJOFS_RX, DIJOFS_RY, DIJOFS_RZ };
        lows.fill(-32768);
        highs.fill(32767);
        for(unsigned index = 0; index < gamepadAxisCount; ++index) {
            DIPROPRANGE range{};
            range.diph.dwSize = sizeof(range);
            range.diph.dwHeaderSize = sizeof(range.diph);
            range.diph.dwObj = offsets[index];
            range.diph.dwHow = DIPH_BYOFFSET;
            range.lMin = -32768;
            range.lMax = 32767;
            // Generic pads ignore the request and keep 0..65535; the queried
            // range decides the normalization either way.
            device->SetProperty(DIPROP_RANGE, &range.diph);
            DIPROPRANGE current{};
            current.diph.dwSize = sizeof(current);
            current.diph.dwHeaderSize = sizeof(current.diph);
            current.diph.dwObj = offsets[index];
            current.diph.dwHow = DIPH_BYOFFSET;
            if(SUCCEEDED(device->GetProperty(DIPROP_RANGE, &current.diph))) {
                lows[index] = current.lMin;
                highs[index] = current.lMax;
            }
        }
    }

    void release() {
        if(!device) return;
        device->Unacquire();
        device->Release();
        device = nullptr;
    }

    IDirectInput8W* input = nullptr;
    IDirectInputDevice8W* device = nullptr;
    std::array<int32_t, gamepadAxisCount> lows{};
    std::array<int32_t, gamepadAxisCount> highs{};
};
}
