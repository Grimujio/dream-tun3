#pragma once

#include "tt/core/input.hpp"
#include <utility>

namespace tt {

enum class KeyAction : uint8_t {
    North, South, West, East, Cancel, Menu, Confirm, WorldMap, Save, Load, Restart, Mute, Count
};

class KeyboardBindings {
public:
    using Keys = std::array<unsigned, 3>;
    using Table = std::array<Keys, unsigned(KeyAction::Count)>;

    const Table& entries() const { return keys; }

    bool matches(KeyAction action, unsigned key) const {
        if (!key) return false;
        for (auto code : keys[unsigned(action)])
            if (code == key) return true;
        return false;
    }

    bool titleConfirm(unsigned key) const {
        return matches(KeyAction::Confirm, key) || matches(KeyAction::Menu, key)
            || (key == 32 && keys[unsigned(KeyAction::Confirm)] == defaults[unsigned(KeyAction::Confirm)]
                && !assigned(key));
    }

    bool rebind(KeyAction action, unsigned key) {
        if (!supported(key)) return false;
        for (unsigned index = 0; index < keys.size(); ++index)
            if (index != unsigned(action) && matches(KeyAction(index), key)) return false;
        keys[unsigned(action)] = {key, 0, 0};
        return true;
    }

    bool replace(const Table& candidate) {
        std::array<bool, 256> used{};
        for (const auto& row : candidate) {
            if (!row.front()) return false;
            for (unsigned key : row) {
                if (!key) continue;
                if (!supported(key) || used[key]) return false;
                used[key] = true;
            }
        }
        keys = candidate;
        return true;
    }

    static bool supported(unsigned key) {
        return key == 8 || key == 9 || key == 13 || key == 27
            || (key >= 32 && key <= 40) || key == 45 || key == 46
            || (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z')
            || (key >= 96 && key <= 111) || (key >= 112 && key <= 135)
            || (key >= 186 && key <= 192) || (key >= 219 && key <= 222) || key == 226;
    }

    template<class Down> InputActions actions(Down down) const {
        InputActions held;
        for (const auto& [command, action] : heldActions) {
            for (auto key : keys[unsigned(command)]) {
                if (!key || !down(key)) continue;
                held |= action;
                break;
            }
        }
        return held;
    }

    template<class Down> bool anyDown(Down down) const {
        for (const auto& row : keys)
            for (auto key : row)
                if (key && down(key)) return true;
        return false;
    }

private:
    inline static constexpr std::pair<KeyAction, InputAction> heldActions[]{
        {KeyAction::North, InputAction::North}, {KeyAction::South, InputAction::South},
        {KeyAction::West, InputAction::West}, {KeyAction::East, InputAction::East},
        {KeyAction::Cancel, InputAction::Cancel}, {KeyAction::Menu, InputAction::Menu},
        {KeyAction::Confirm, InputAction::Confirm}, {KeyAction::WorldMap, InputAction::WorldMap}
    };
    inline static constexpr Table defaults{{
        {0x26, 'W'}, {0x28, 'S'}, {0x25, 'A'}, {0x27, 'D'},
        {'K', 27}, {'L'}, {'J', 13}, {'1', 0x61, 'N'},
        {0x74}, {0x78}, {0x70}, {0x79}
    }};
    Table keys = defaults;

    bool assigned(unsigned key) const {
        for (unsigned index = 0; index < keys.size(); ++index)
            if (matches(KeyAction(index), key)) return true;
        return false;
    }
};

}
