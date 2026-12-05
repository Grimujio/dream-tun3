#pragma once
#include "tt/app/keyboard.hpp"
#include "tt/core/input.hpp"
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace tt {
inline constexpr unsigned gamepadButtonCount = 16;
inline constexpr unsigned gamepadAxisCount = 6;

// Raw controls in report order: sixteen buttons, six axes in both directions
// and a hat. Every source maps its hardware into this one space, so binding is
// manual and works for any pad without a per-brand template.
enum class GamepadControl : uint8_t {
    None = 0,
    Button1,
    Button2,
    Button3,
    Button4,
    Button5,
    Button6,
    Button7,
    Button8,
    Button9,
    Button10,
    Button11,
    Button12,
    Button13,
    Button14,
    Button15,
    Button16,
    Axis1Minus,
    Axis1Plus,
    Axis2Minus,
    Axis2Plus,
    Axis3Minus,
    Axis3Plus,
    Axis4Minus,
    Axis4Plus,
    Axis5Minus,
    Axis5Plus,
    Axis6Minus,
    Axis6Plus,
    HatUp,
    HatRight,
    HatDown,
    HatLeft,
    Count
};

// One polled controller in raw control space. The hat carries the d-pad:
// 1 up, 2 right, 4 down, 8 left. Axes are normalized around a centered zero.
struct GamepadState {
    bool connected = false;
    uint32_t buttons = 0;
    std::array<int16_t, gamepadAxisCount> axes{};
    uint8_t hat = 0;
};

// Maps raw controls onto the shared key actions. A pad ships unassigned; the
// player binds every action in the settings tool.
class GamepadBindings {
public:
    using Controls = std::array<unsigned, 3>;
    using Table = std::array<Controls, unsigned(KeyAction::Count)>;
    static constexpr int stickDeadzone = 12000;
    static constexpr unsigned triggerThreshold = 128;

    const Table& entries() const { return controls; }

    bool matches(KeyAction action, unsigned control) const {
        if(!control) return false;
        for(auto bound : controls[unsigned(action)])
            if(bound == control) return true;
        return false;
    }

    bool rebind(KeyAction action, unsigned control) {
        if(!supported(control)) return false;
        for(unsigned index = 0; index < controls.size(); ++index)
            if(index != unsigned(action) && matches(KeyAction(index), control)) return false;
        controls[unsigned(action)] = { control, 0, 0 };
        return true;
    }

    bool replace(const Table& candidate) {
        std::array<bool, 256> used{};
        for(unsigned index = 0; index < candidate.size(); ++index) {
            for(unsigned control : candidate[index]) {
                if(!control) continue;
                if(!supported(control) || used[control]) return false;
                used[control] = true;
            }
        }
        controls = candidate;
        return true;
    }

    // Settings capture: fills the first free slot of the action. Conflicts and
    // full rows fail so the tool can ask the player to resolve them.
    bool bindCaptured(KeyAction action, unsigned control) {
        if(!supported(control)) return false;
        for(unsigned index = 0; index < controls.size(); ++index) {
            if(index == unsigned(action)) continue;
            if(matches(KeyAction(index), control)) return false;
        }
        auto row = controls[unsigned(action)];
        for(unsigned slot : row)
            if(slot == control) return true; // Already bound to this action.
        for(unsigned slot = 0; slot < row.size(); ++slot) {
            if(row[slot]) continue;
            row[slot] = control;
            controls[unsigned(action)] = row;
            return true;
        }
        return false;
    }

    static bool supported(unsigned control) { return control > 0 && control < unsigned(GamepadControl::Count); }

    static bool down(unsigned control, const GamepadState& state) {
        if(!state.connected || !supported(control)) return false;
        if(control <= gamepadButtonCount) return (state.buttons & (1u << (control - 1))) != 0;
        if(control <= gamepadButtonCount + gamepadAxisCount * 2) {
            const unsigned offset = control - gamepadButtonCount;
            const unsigned axis = (offset - 1) / 2;
            const int value = state.axes[axis];
            return offset % 2 != 0 ? value <= -stickDeadzone : value >= stickDeadzone;
        }
        static constexpr uint8_t hatBits[] = { 0x1, 0x2, 0x4, 0x8 };
        return (state.hat & hatBits[control - gamepadButtonCount - gamepadAxisCount * 2 - 1]) != 0;
    }

    static bool active(const GamepadState& state) {
        if(!state.connected) return false;
        if(state.buttons || state.hat) return true;
        for(auto value : state.axes)
            if(value >= stickDeadzone || value <= -stickDeadzone) return true;
        return false;
    }

    bool holds(KeyAction action, const GamepadState& state) const {
        for(auto control : controls[unsigned(action)])
            if(control && down(control, state)) return true;
        return false;
    }

    InputActions actions(const GamepadState& state) const {
        InputActions held;
        for(const auto& [command, action] : heldActions)
            if(holds(command, state)) held |= action;
        return held;
    }

    // Discrete edges for the title menu, the hotkeys and the ending prompt.
    std::vector<KeyAction> pressed(const GamepadState& state, const GamepadState& previous) const {
        std::vector<KeyAction> result;
        for(unsigned index = 0; index < controls.size(); ++index) {
            const auto action = KeyAction(index);
            if(holds(action, state) && !holds(action, previous)) result.push_back(action);
        }
        return result;
    }

private:
    inline static constexpr std::pair<KeyAction, InputAction> heldActions[]{
        { KeyAction::North, InputAction::North },     { KeyAction::South, InputAction::South },
        { KeyAction::West, InputAction::West },       { KeyAction::East, InputAction::East },
        { KeyAction::Cancel, InputAction::Cancel },   { KeyAction::Menu, InputAction::Menu },
        { KeyAction::Confirm, InputAction::Confirm }, { KeyAction::WorldMap, InputAction::WorldMap }
    };
    inline static constexpr Table defaults{ { { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 },
                                              { 0, 0, 0 } } };
    Table controls = defaults;
};
}
