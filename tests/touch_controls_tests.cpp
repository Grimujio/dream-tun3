#include "tt/app/touch_controls.hpp"
#include <cmath>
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

        // Player-adjustable sizes: the default is the historical layout, every
        // combination stays inside the safe area, the two sizes do not influence
        // each other, and TouchControls re-lays out on request.
        const TouchRect wide{ 70, 25, 1100, 660 };
        const auto plain = TouchLayout::compute(1280, 720, wide);
        const auto defaults = TouchLayout::compute(1280, 720, wide, TouchSizes{});
        check(plain.directionPad.w == defaults.directionPad.w &&
                  plain.buttonCenter[unsigned(TouchButton::A)].x == defaults.buttonCenter[unsigned(TouchButton::A)].x,
              "The default sizes changed the layout");
        for(unsigned buttons = touchSizeMinimum; buttons <= touchSizeMaximum; buttons += touchSizeStep)
            for(unsigned pad = touchSizeMinimum; pad <= touchSizeMaximum; pad += touchSizeStep) {
                const auto sized = TouchLayout::compute(1280, 720, wide, TouchSizes{ buttons, pad });
                const float padBottom = sized.directionPad.y + sized.directionPad.h;
                check(sized.directionPad.x >= sized.layout.x && padBottom <= sized.layout.y + sized.layout.h + 0.5f &&
                          sized.buttonCenter[unsigned(TouchButton::C)].y -
                                  sized.buttonRadius[unsigned(TouchButton::C)] >=
                              sized.layout.y - 0.5f,
                      "A size combination left the layout");
                // The keys depend on the key size only, the pad on the pad size only.
                check(sized.buttonRadius[0] ==
                              TouchLayout::compute(1280, 720, wide, TouchSizes{ buttons, touchSizeDefault })
                                  .buttonRadius[0] &&
                          sized.directionPad.w ==
                              TouchLayout::compute(1280, 720, wide, TouchSizes{ touchSizeDefault, pad }).directionPad.w,
                      "One size influenced the other control");
            }
        const auto large = TouchLayout::compute(1280, 720, wide, TouchSizes{ 150, 150 });
        const auto small = TouchLayout::compute(1280, 720, wide, TouchSizes{ 60, 60 });
        check(large.directionPad.w > defaults.directionPad.w && large.buttonRadius[0] > defaults.buttonRadius[0] &&
                  small.directionPad.w < defaults.directionPad.w && small.buttonRadius[0] < defaults.buttonRadius[0],
              "A size change did not scale the controls");
        const auto mixed = TouchLayout::compute(1280, 720, wide, TouchSizes{ 130, 80 });
        const auto widePad = TouchLayout::compute(1280, 720, wide, TouchSizes{ 150, 60 });
        TouchControls sized;
        sized.setViewport(1280, 720, wide, TouchSizes{ 130, 80 });
        check(sized.layout().buttonRadius[0] == mixed.buttonRadius[0] &&
                  sized.layout().directionPad.w == mixed.directionPad.w && sized.sizes().buttons == 130 &&
                  sized.sizes().pad == 80,
              "The viewport ignored the requested sizes");
        sized.setSizes(TouchSizes{ 150, 60 });
        check(sized.layout().buttonRadius[0] == widePad.buttonRadius[0] &&
                  sized.layout().directionPad.w == widePad.directionPad.w && sized.sizes().pad == 60,
              "Changing the sizes did not re-lay out the current viewport");
        sized.setViewport(1280, 720, wide, TouchSizes{ 1000, 1 });
        check(sized.sizes().buttons == touchSizeMaximum && sized.sizes().pad == touchSizeMinimum,
              "Out-of-range sizes were not clamped");
        check(snapTouchSize(0) == touchSizeMinimum && snapTouchSize(999) == touchSizeMaximum &&
                  snapTouchSize(103) == 105 && snapTouchSize(102) == 100,
              "Sizes were not snapped to the step grid");

        // Dragged positions: each control moves by its offset and stops at the layout edge.
        TouchPositions moved;
        moved.buttons[unsigned(TouchButton::A)] = { -0.5f, -0.5f };
        moved.buttons[unsigned(TouchButton::C)] = { 9.0f, 9.0f };
        moved.pad = { 0.25f, -0.25f };
        const auto placed = TouchLayout::compute(1280, 720, wide, TouchSizes{}, moved);
        const auto movedPad = placed.directionPad;
        check(placed.buttonCenter[unsigned(TouchButton::A)].x <
                      defaults.buttonCenter[unsigned(TouchButton::A)].x - 0.4f * defaults.layout.w &&
                  placed.buttonCenter[unsigned(TouchButton::B)].x ==
                      defaults.buttonCenter[unsigned(TouchButton::B)].x &&
                  std::fabs(movedPad.x - (defaults.directionPad.x + 0.25f * defaults.layout.w)) < 0.01f &&
                  std::fabs(movedPad.y - (defaults.directionPad.y - 0.25f * defaults.layout.h)) < 0.01f,
              "A position offset did not move its own control");
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            const auto centre = placed.buttonCenter[index];
            const float radius = placed.buttonRadius[index];
            check(placed.layout.contains({ centre.x - radius, centre.y - radius }) &&
                      placed.layout.contains({ centre.x + radius - 0.01f, centre.y + radius - 0.01f }),
                  "A dragged key left the layout");
        }
        check(placed.layout.contains({ movedPad.x, movedPad.y }) &&
                  placed.layout.contains({ movedPad.x + movedPad.w - 0.01f, movedPad.y + movedPad.h - 0.01f }),
              "A dragged pad left the layout");
        check(placed.buttonCenter[unsigned(TouchButton::C)].x ==
                  placed.layout.x + placed.layout.w - placed.buttonRadius[unsigned(TouchButton::C)],
              "A key dragged past the edge was not stopped at it");
        TouchControls dragged;
        dragged.setViewport(1280, 720, wide);
        dragged.setPositions(moved);
        check(dragged.layout().buttonCenter[unsigned(TouchButton::A)].x ==
                      placed.buttonCenter[unsigned(TouchButton::A)].x &&
                  dragged.layout().directionPad.x == movedPad.x,
              "Applying positions did not move the controls");
        // Resizing keeps the player's places: the offsets survive a new size.
        dragged.setSizes(TouchSizes{ 80, 120 });
        const auto resized = TouchLayout::compute(1280, 720, wide, TouchSizes{ 80, 120 }, moved);
        check(dragged.layout().directionPad.x == resized.directionPad.x &&
                  dragged.layout().buttonCenter[unsigned(TouchButton::A)].x ==
                      resized.buttonCenter[unsigned(TouchButton::A)].x,
              "Changing the sizes lost the dragged positions");
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
