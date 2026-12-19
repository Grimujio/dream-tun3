#include "tt/app/touch_controls.hpp"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace tt;
    try {
        const auto check = [](bool condition, const char* message) {
            if(!condition) throw std::runtime_error(message);
        };
        TouchControls controls;
        const TouchRect safe{ 70, 25, 1100, 660 };
        controls.setViewport(1280, 720, safe);
        const auto center = [&](TouchDirection direction) {
            const auto region = controls.layout().directionRegion(direction);
            return TouchPoint{ region.x + region.w / 2, region.y + region.h / 2 };
        };
        const auto down = [&](int finger, TouchPoint point) { controls.fingerDown(finger, point.x, point.y); };
        const auto move = [&](int finger, TouchPoint point) { controls.fingerMove(finger, point.x, point.y); };
        const auto edge = [&](KeyAction action) { return controls.drainPressed() == std::vector<KeyAction>{ action }; };

        const auto pad = controls.layout().directionPad;
        check(safe.contains({ pad.x, pad.y }) && safe.contains({ pad.x + pad.w, pad.y + pad.h }),
              "The pad crosses the safe area");
        down(1, { pad.x, pad.y });
        check(controls.drainPressed().empty(), "The transparent corner activated the pad");
        down(1, center(TouchDirection::None));
        check(controls.drainPressed().empty(), "The pad center activated a direction");

        struct DirectionCase {
            TouchDirection region;
            KeyAction key;
            InputAction action;
        };
        for(const auto [region, key, action] :
            { DirectionCase{ TouchDirection::North, KeyAction::North, InputAction::North },
              DirectionCase{ TouchDirection::West, KeyAction::West, InputAction::West },
              DirectionCase{ TouchDirection::South, KeyAction::South, InputAction::South },
              DirectionCase{ TouchDirection::East, KeyAction::East, InputAction::East } }) {
            move(1, center(region));
            check(controls.held().has(action) && controls.held().without(action).empty() && edge(key),
                  "A pad arm sent the wrong direction");
            check(controls.highlightedDirection() == region && controls.directionHighlight() > 0,
                  "The active pad arm did not light up");
            move(1, center(region));
            check(controls.drainPressed().empty(), "Holding the same arm repeated its press");
        }

        for(unsigned index = 0; index < touchButtonCount; ++index) {
            const auto button = TouchButton(index);
            const auto point = controls.layout().buttonCenter[index];
            const auto idleAlpha = controls.buttonAlpha(button);
            down(2, point);
            check(controls.held().has(InputAction::East) && controls.held().has(touchButtonActions[index]) &&
                      edge(touchButtonKeys[index]),
                  "The action button and direction did not work together");
            check(controls.buttonAlpha(button) > idleAlpha, "The button did not show its pressed state");
            down(3, point);
            controls.fingerUp(3);
            check(controls.drainPressed().empty(), "A second finger reactivated an occupied button");
            move(2, { 0, 0 });
            check(controls.held().has(InputAction::East) && controls.held().without(InputAction::East).empty(),
                  "Dragging away left the button held");
            controls.advance(1000);
            check(controls.buttonAlpha(button) == idleAlpha, "The released button did not return to idle");
        }

        controls.fingerUp(1);
        controls.advance(1000);
        check(controls.held().empty() && controls.directionHighlight() == 0,
              "Releasing the pad left input or feedback active");
        down(1, center(TouchDirection::South));
        controls.setViewport(1280, 720, { 350, 25, 820, 660 });
        check(controls.held().empty(), "Moving the pad left its old direction held");
        down(1, center(TouchDirection::North));
        down(2, controls.layout().buttonCenter[unsigned(TouchButton::A)]);
        controls.releaseAll();
        check(controls.held().empty() && controls.drainPressed().empty() && controls.directionHighlight() == 0,
              "Losing focus left touch input or feedback active");
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
