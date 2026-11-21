#pragma once
#include <array>
#include <cstdint>

namespace tt {
enum class InputAction : uint8_t {North,South,West,East,Cancel,Menu,Confirm,WorldMap};

class InputActions {
public:
    constexpr InputActions()=default;
    constexpr InputActions(InputAction action):mask(bit(action)){}
    constexpr bool has(InputAction action) const {return (mask&bit(action))!=0;}
    constexpr bool any(InputActions actions) const {return (mask&actions.mask)!=0;}
    constexpr bool empty() const {return mask==0;}
    constexpr InputActions without(InputActions actions) const {return InputActions(uint8_t(mask&~actions.mask));}
    constexpr InputActions& operator|=(InputActions actions){mask|=actions.mask;return *this;}
    friend constexpr InputActions operator|(InputActions left,InputActions right){return left|=right;}
private:
    uint8_t mask=0;
    explicit constexpr InputActions(uint8_t mask):mask(mask){}
    static constexpr uint8_t bit(InputAction action){return uint8_t(1u<<unsigned(action));}
};

constexpr InputActions operator|(InputAction left,InputAction right){return InputActions(left)|right;}
inline constexpr std::array inputDirections{InputAction::North,InputAction::South,InputAction::West,InputAction::East};
inline constexpr auto verticalActions=InputAction::North|InputAction::South;
inline constexpr auto horizontalActions=InputAction::West|InputAction::East;
inline constexpr auto directionActions=verticalActions|horizontalActions;
inline constexpr auto battleConfirmActions=InputAction::Menu|InputAction::Confirm;
inline constexpr auto confirmCancelActions=InputAction::Confirm|InputAction::Cancel;
inline constexpr auto dismissActions=battleConfirmActions|InputAction::Cancel|InputAction::WorldMap;

struct InputFrame {
    InputActions held,pressed;
    bool isHeld(InputAction action) const {return held.has(action);}
    bool isPressed(InputAction action) const {return pressed.has(action);}
};

class InputTracker {
public:
    InputFrame sample(InputActions held){
        const InputFrame frame{held,held.without(previous)};
        previous=held;
        return frame;
    }
    void reset(){previous={};}
private:
    InputActions previous;
};
}
