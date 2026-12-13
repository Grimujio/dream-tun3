#pragma once
#include "tt/app/gamepad.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

// Cross-platform SDL3 gamepad/joystick poller (Windows XInput/DirectInput/HID, Android, Linux, macOS).
class SdlGamepadInput {
    bool initialized = false;
    std::unordered_map<SDL_JoystickID, SDL_Gamepad*> pads;
    std::unordered_map<SDL_JoystickID, SDL_Joystick*> sticks;

    static int16_t clampAxis(int value) { return int16_t(std::clamp(value, -32768, 32767)); }
    static uint8_t sdlHatToMask(uint8_t sdlHat) {
        uint8_t mask = 0;
        if(sdlHat & SDL_HAT_UP) mask |= 0x1;
        if(sdlHat & SDL_HAT_RIGHT) mask |= 0x2;
        if(sdlHat & SDL_HAT_DOWN) mask |= 0x4;
        if(sdlHat & SDL_HAT_LEFT) mask |= 0x8;
        return mask;
    }
    static tt::GamepadState readGamepad(SDL_Gamepad* pad) {
        tt::GamepadState result;
        result.connected = true;
        static constexpr struct {
            SDL_GamepadButton sdl;
            unsigned button;
        } buttons[]{ { SDL_GAMEPAD_BUTTON_SOUTH, 1 },         { SDL_GAMEPAD_BUTTON_EAST, 2 },
                     { SDL_GAMEPAD_BUTTON_WEST, 3 },          { SDL_GAMEPAD_BUTTON_NORTH, 4 },
                     { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 5 }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 6 },
                     { SDL_GAMEPAD_BUTTON_BACK, 7 },          { SDL_GAMEPAD_BUTTON_START, 8 },
                     { SDL_GAMEPAD_BUTTON_LEFT_STICK, 9 },    { SDL_GAMEPAD_BUTTON_RIGHT_STICK, 10 } };
        for(const auto& row : buttons)
            if(SDL_GetGamepadButton(pad, row.sdl)) result.buttons |= 1u << (row.button - 1);
        constexpr int triggerThreshold = int(tt::GamepadBindings::triggerThreshold) * 32767 / 255;
        if(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >= triggerThreshold) result.buttons |= 1u << 10;
        if(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >= triggerThreshold) result.buttons |= 1u << 11;
        if(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) result.hat |= 0x1;
        if(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) result.hat |= 0x2;
        if(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) result.hat |= 0x4;
        if(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) result.hat |= 0x8;
        result.axes[0] = clampAxis(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX));
        // SDL Y axes are down-positive; GamepadState expects up-positive (matching XInput).
        result.axes[1] = clampAxis(-int(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)));
        result.axes[2] = clampAxis(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX));
        result.axes[3] = clampAxis(-int(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)));
        return result;
    }
    static tt::GamepadState readJoystick(SDL_Joystick* stick) {
        tt::GamepadState result;
        result.connected = true;
        const int buttonCount = std::min(SDL_GetNumJoystickButtons(stick), 32);
        for(int i = 0; i < buttonCount; ++i)
            if(SDL_GetJoystickButton(stick, i)) result.buttons |= 1u << unsigned(i);
        if(SDL_GetNumJoystickHats(stick) > 0) result.hat = sdlHatToMask(SDL_GetJoystickHat(stick, 0));
        const int axisCount = std::min(SDL_GetNumJoystickAxes(stick), int(result.axes.size()));
        for(int i = 0; i < axisCount; ++i) result.axes[size_t(i)] = clampAxis(SDL_GetJoystickAxis(stick, i));
        return result;
    }
    void refreshDevices() {
        if(!initialized) return;
        int count = 0;
        SDL_JoystickID* ids = SDL_GetJoysticks(&count);
        std::vector<SDL_JoystickID> current(ids ? ids : nullptr, ids ? ids + count : nullptr);
        if(ids) SDL_free(ids);
        auto present = [&](SDL_JoystickID id) {
            return std::find(current.begin(), current.end(), id) != current.end();
        };
        for(auto it = pads.begin(); it != pads.end();) {
            if(!present(it->first)) {
                SDL_CloseGamepad(it->second);
                it = pads.erase(it);
            } else
                ++it;
        }
        for(auto it = sticks.begin(); it != sticks.end();) {
            if(!present(it->first)) {
                SDL_CloseJoystick(it->second);
                it = sticks.erase(it);
            } else
                ++it;
        }
        for(SDL_JoystickID id : current) {
            if(pads.count(id) || sticks.count(id)) continue;
            if(SDL_IsGamepad(id)) {
                if(SDL_Gamepad* pad = SDL_OpenGamepad(id)) pads.emplace(id, pad);
            } else {
                if(SDL_Joystick* stick = SDL_OpenJoystick(id)) sticks.emplace(id, stick);
            }
        }
    }

public:
    SdlGamepadInput() {
        if(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) initialized = true;
    }
    SdlGamepadInput(const SdlGamepadInput&) = delete;
    SdlGamepadInput& operator=(const SdlGamepadInput&) = delete;
    ~SdlGamepadInput() {
        for(auto& [id, pad] : pads) SDL_CloseGamepad(pad);
        for(auto& [id, stick] : sticks) SDL_CloseJoystick(stick);
        pads.clear();
        sticks.clear();
        if(initialized) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }

    static size_t choose(const std::vector<bool>& connected, const std::vector<bool>& active) {
        size_t chosen = connected.size();
        bool chosenActive = false;
        for(size_t index = 0; index < connected.size(); ++index) {
            if(!connected[index]) continue;
            if(chosen != connected.size() && (!active[index] || chosenActive)) continue;
            chosen = index;
            chosenActive = active[index];
        }
        return chosen;
    }

    tt::GamepadState poll() {
        if(!initialized) return {};
        SDL_UpdateGamepads();
        SDL_UpdateJoysticks();
        refreshDevices();
        std::vector<tt::GamepadState> states;
        std::vector<bool> connected, active;
        for(const auto& [id, pad] : pads) {
            const auto st = readGamepad(pad);
            states.push_back(st);
            connected.push_back(true);
            active.push_back(tt::GamepadBindings::active(st));
        }
        for(const auto& [id, stick] : sticks) {
            const auto st = readJoystick(stick);
            states.push_back(st);
            connected.push_back(true);
            active.push_back(tt::GamepadBindings::active(st));
        }
        const size_t chosen = choose(connected, active);
        return chosen < states.size() ? states[chosen] : tt::GamepadState{};
    }
};
