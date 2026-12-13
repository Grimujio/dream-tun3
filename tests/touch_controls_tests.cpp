#include "tt/app/touch_controls.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

int run() {
    using tt::InputAction;
    using tt::KeyAction;
    using tt::TouchButton;
    using tt::TouchControls;
    using tt::TouchDirection;
    using tt::TouchLayout;
    using tt::TouchPoint;
    using tt::TouchRect;
    const auto check = [](bool ok, const char* message) {
        if(!ok) throw std::runtime_error(message);
    };
    const auto near = [](float left, float right, float tolerance = 0.01f) {
        return std::fabs(left - right) <= tolerance;
    };
    const auto buttonIndex = [](TouchButton button) { return int(button); };

    // Layout: the safe area is shrunk by 0.04 * height and every size follows D.
    {
        const TouchLayout layout = TouchLayout::compute(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const float inset = 0.04f * 1080.0f;
        check(near(layout.layout.x, inset) && near(layout.layout.y, inset), "The layout rect was not inset");
        check(near(layout.layout.w, 1920.0f - 2.0f * inset) && near(layout.layout.h, 1080.0f - 2.0f * inset),
              "The layout rect size does not follow the safe area");
        const float height = layout.layout.h;
        const float diameter = 0.145f * height;
        check(near(layout.diameter, diameter), "The key diameter is not 0.145 * H");
        for(unsigned index = 0; index < tt::touchMainButtonCount; ++index)
            check(near(layout.buttonRadius[index], 0.5f * diameter), "A/B/C are not the same visual size");
        check(near(layout.buttonRadius[buttonIndex(TouchButton::N)], 0.5f * 0.68f * diameter), "N is not 0.68 * D");
        check(near(layout.stickBaseRadius, 0.5f * 2.10f * diameter), "The stick base is not 2.10 * D");
        check(near(layout.stickKnobRadius, 0.5f * 0.82f * diameter), "The stick knob is not 0.82 * D");

        const auto& a = layout.buttonCenter[buttonIndex(TouchButton::A)];
        const auto& b = layout.buttonCenter[buttonIndex(TouchButton::B)];
        const auto& c = layout.buttonCenter[buttonIndex(TouchButton::C)];
        const auto& n = layout.buttonCenter[buttonIndex(TouchButton::N)];
        check(near(tt::touchDistance(a, b), 1.32f * diameter) && near(tt::touchDistance(b, c), 1.32f * diameter),
              "Neighbouring keys are not 1.32 * D apart");
        // The arc centre is the shared corner: A lies 180 degrees from it, B 135
        // and C 90.
        const TouchPoint pivot{ c.x, a.y };
        check(near(a.y, pivot.y) && a.x < pivot.x, "A is not at 180 degrees");
        check(near(c.x, pivot.x) && c.y < pivot.y, "C is not at 90 degrees");
        check(near(pivot.x - b.x, pivot.y - b.y) && b.x < pivot.x && b.y < pivot.y, "B is not at 135 degrees");
        check(near(pivot.x - a.x, pivot.y - c.y), "A and C are not on the same arc radius");
        check(n.x < a.x && near(n.y, a.y), "N is not left of A");
        check(tt::touchDistance(a, n) >= 1.15f * layout.buttonRadius[0] + 1.25f * layout.buttonRadius[3],
              "The N hot zone overlaps the A hot zone");
        // Nothing may leave the layout rect.
        for(unsigned index = 0; index < tt::touchButtonCount; ++index) {
            const auto& center = layout.buttonCenter[index];
            const float radius = layout.buttonRadius[index];
            check(center.x - radius >= layout.layout.x && center.y - radius >= layout.layout.y &&
                      center.x + radius <= layout.layout.x + layout.layout.w &&
                      center.y + radius <= layout.layout.y + layout.layout.h,
                  "A key leaves the layout rect");
        }
        check(near(layout.stickDock.x - layout.stickBaseRadius, layout.layout.x) &&
                  near(layout.stickDock.y + layout.stickBaseRadius, layout.layout.y + layout.layout.h),
              "The docked stick does not sit inside the bottom left corner");
    }

    // A safe area that is smaller than the window (notch, gesture bar) drives
    // the layout, not the window size.
    {
        const TouchLayout layout = TouchLayout::compute(2400.0f, 1080.0f, { 120.0f, 60.0f, 2000.0f, 900.0f });
        const float inset = 0.04f * 900.0f;
        check(near(layout.layout.x, 120.0f + inset) && near(layout.layout.y, 60.0f + inset) &&
                  near(layout.layout.w, 2000.0f - 2.0f * inset) && near(layout.layout.h, 900.0f - 2.0f * inset),
              "The layout ignored the safe area");
        check(near(layout.diameter, 0.145f * layout.layout.h), "The key diameter ignored the safe height");
    }

    // Hot zones: the default layout has no overlap, and a hand built overlap
    // resolves to the nearest main key, with N only as a fallback.
    {
        const TouchLayout layout = TouchLayout::compute(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& a = layout.buttonCenter[buttonIndex(TouchButton::A)];
        const auto& b = layout.buttonCenter[buttonIndex(TouchButton::B)];
        const auto& n = layout.buttonCenter[buttonIndex(TouchButton::N)];
        check(layout.hitTest(a) == buttonIndex(TouchButton::A), "The A centre did not hit A");
        check(layout.hitTest(n) == buttonIndex(TouchButton::N), "The N centre did not hit N");
        check(layout.hitTest({ 0.5f * (a.x + b.x), 0.5f * (a.y + b.y) }) == tt::touchNoButton,
              "The gap between A and B reported a hit");
        check(layout.hitTest({ a.x + 1.2f * layout.buttonRadius[0], a.y }) == tt::touchNoButton,
              "A point outside the hot zone reported a hit");

        TouchLayout overlap;
        overlap.buttonRadius = { 100.0f, 100.0f, 100.0f, 60.0f };
        overlap.buttonCenter[buttonIndex(TouchButton::A)] = { 500.0f, 500.0f };
        overlap.buttonCenter[buttonIndex(TouchButton::B)] = { 600.0f, 500.0f };
        overlap.buttonCenter[buttonIndex(TouchButton::C)] = { 900.0f, 500.0f };
        overlap.buttonCenter[buttonIndex(TouchButton::N)] = { 560.0f, 500.0f };
        check(overlap.hitTest({ 540.0f, 500.0f }) == buttonIndex(TouchButton::A), "The nearest key was not A");
        check(overlap.hitTest({ 560.0f, 500.0f }) == buttonIndex(TouchButton::B),
              "The nearest key was not B, or N stole a main key hit");
        check(overlap.hitTest({ 550.0f, 500.0f }) == buttonIndex(TouchButton::A),
              "An exact tie did not resolve to the first key");
        overlap.buttonCenter[buttonIndex(TouchButton::N)] = { 700.0f, 900.0f };
        check(overlap.hitTest({ 700.0f, 900.0f }) == buttonIndex(TouchButton::N), "N did not answer alone");
        check(overlap.hitTest({ 700.0f, 900.0f + 1.3f * 60.0f }) == tt::touchNoButton,
              "N answered outside its hot zone");
    }

    // Dead zone and hysteresis.
    {
        TouchControls controls;
        controls.setViewport(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& layout = controls.layout();
        const float radius = layout.stickBaseRadius;
        const TouchPoint dock = layout.stickDock;
        controls.fingerDown(1, dock.x, dock.y);
        check(controls.stickActive() && controls.direction() == TouchDirection::None, "A resting stick reported input");
        controls.fingerMove(1, dock.x + 0.17f * radius, dock.y);
        check(controls.direction() == TouchDirection::None, "A stick inside the 18% dead zone reported a direction");
        controls.fingerMove(1, dock.x + 0.19f * radius, dock.y);
        check(controls.direction() == TouchDirection::East, "A stick outside the dead zone reported no direction");
        check(controls.held().has(InputAction::East), "The stick did not hold East");
        check(controls.drainPressed().size() == 1, "The stick did not publish one edge");

        // 44 degrees stays East, 52 degrees flips to South and 44 degrees again
        // stays South: the 5 degree band around the boundary removes the jitter.
        const float reach = 0.5f * radius;
        const auto at = [&](float degrees) {
            const float radians = degrees * 3.14159265358979323846f / 180.0f;
            controls.fingerMove(1, dock.x + reach * std::cos(radians), dock.y + reach * std::sin(radians));
        };
        at(44.0f);
        check(controls.direction() == TouchDirection::East, "Hysteresis did not keep East at 44 degrees");
        at(52.0f);
        check(controls.direction() == TouchDirection::South, "Hysteresis did not switch to South at 52 degrees");
        at(44.0f);
        check(controls.direction() == TouchDirection::South, "Hysteresis flipped back inside the band");
        at(30.0f);
        check(controls.direction() == TouchDirection::East, "The stick did not return to East");
        at(0.0f);
        check(controls.direction() == TouchDirection::East, "The stick lost East on the axis");

        // The knob stops at 0.78 of the base radius.
        controls.fingerMove(1, dock.x + 5.0f * radius, dock.y);
        check(near(tt::touchDistance(controls.stickKnob(), controls.stickBase()), 0.78f * radius, 0.05f),
              "The knob travelled past 0.78 of the base radius");

        controls.fingerUp(1);
        check(!controls.stickActive() && controls.direction() == TouchDirection::None, "The stick stayed held");
        check(controls.held().empty(), "A released stick still holds input");
        check(near(controls.stickBase().x, dock.x) && near(controls.stickBase().y, dock.y), "The stick did not dock");
    }

    // The dynamic stick follows the finger, stays inside the layout rect and
    // ignores the right half of the window.
    {
        TouchControls controls;
        controls.setViewport(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& layout = controls.layout();
        controls.fingerDown(1, 1920.0f * 0.45f, 500.0f);
        check(!controls.stickActive(), "The stick claimed the 45% boundary");
        controls.fingerDown(2, 1920.0f * 0.2f, 500.0f);
        check(controls.stickActive() && near(controls.stickBase().x, 1920.0f * 0.2f) &&
                  near(controls.stickBase().y, 500.0f),
              "The stick did not follow the finger");
        controls.fingerDown(3, 100.0f, 900.0f);
        check(controls.stickFinger() == 2, "A second finger stole the stick");
        controls.fingerUp(2);
        controls.fingerDown(4, 4.0f, 1076.0f);
        const float radius = controls.layout().stickBaseRadius;
        check(controls.stickBase().x - radius >= layout.layout.x - 0.01f &&
                  controls.stickBase().y + radius <= layout.layout.y + layout.layout.h + 0.01f,
              "The stick base left the layout rect");
    }

    // Multi finger isolation and the slide out release.
    {
        TouchControls controls;
        controls.setViewport(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& layout = controls.layout();
        const auto& a = layout.buttonCenter[buttonIndex(TouchButton::A)];
        const auto& b = layout.buttonCenter[buttonIndex(TouchButton::B)];
        const auto& n = layout.buttonCenter[buttonIndex(TouchButton::N)];
        const TouchPoint dock = layout.stickDock;
        controls.fingerDown(1, dock.x, dock.y);
        controls.fingerMove(1, dock.x + 0.5f * layout.stickBaseRadius, dock.y);
        controls.fingerDown(2, a.x, a.y);
        controls.fingerDown(3, b.x, b.y);
        controls.fingerDown(4, n.x, n.y);
        check(controls.direction() == TouchDirection::East && controls.buttonDown(TouchButton::A) &&
                  controls.buttonDown(TouchButton::B) && controls.buttonDown(TouchButton::N),
              "Fingers interfered with each other");
        check(controls.held().has(InputAction::East) && controls.held().has(InputAction::Confirm) &&
                  controls.held().has(InputAction::Cancel) && controls.held().has(InputAction::WorldMap),
              "The held actions do not cover the stick and three keys");
        check(controls.buttonFinger(TouchButton::A) == 2 && controls.buttonFinger(TouchButton::B) == 3 &&
                  controls.buttonFinger(TouchButton::N) == 4 && controls.stickFinger() == 1,
              "The finger bindings are not independent");
        const auto edges = controls.drainPressed();
        check(edges.size() == 4 && std::count(edges.begin(), edges.end(), KeyAction::East) == 1 &&
                  std::count(edges.begin(), edges.end(), KeyAction::Confirm) == 1 &&
                  std::count(edges.begin(), edges.end(), KeyAction::Cancel) == 1 &&
                  std::count(edges.begin(), edges.end(), KeyAction::WorldMap) == 1,
              "The published edges do not match the pressed keys");

        // A second finger on an occupied key is ignored.
        controls.fingerDown(5, a.x, a.y);
        check(controls.buttonFinger(TouchButton::A) == 2, "A second finger replaced the key binding");
        controls.fingerUp(5);
        check(controls.buttonDown(TouchButton::A), "An unbound finger released the key");

        // Sliding out past 1.5 visual radii releases the key and unbinds it.
        const float radius = layout.buttonRadius[buttonIndex(TouchButton::A)];
        controls.fingerMove(2, a.x + 1.4f * radius, a.y);
        check(controls.buttonDown(TouchButton::A), "The key released inside the slide out radius");
        controls.fingerMove(2, a.x + 1.6f * radius, a.y);
        check(!controls.buttonDown(TouchButton::A) && controls.buttonFinger(TouchButton::A) == tt::touchNoFinger,
              "The key stayed held after sliding out");
        check(!controls.held().has(InputAction::Confirm), "A slid out key still holds its action");
        controls.fingerMove(2, a.x, a.y);
        check(!controls.buttonDown(TouchButton::A), "A slid out finger re-pressed the key");
        controls.fingerUp(2);
        check(controls.direction() == TouchDirection::East && controls.buttonDown(TouchButton::B) &&
                  controls.buttonDown(TouchButton::N),
              "Releasing one finger disturbed the others");

        controls.fingerUp(1);
        check(!controls.stickActive() && controls.buttonDown(TouchButton::B), "The stick release dropped a key");
        controls.fingerUp(3);
        controls.fingerUp(4);
        check(controls.held().empty() && !controls.buttonDown(TouchButton::B) && !controls.buttonDown(TouchButton::N),
              "A key stayed stuck after every finger left");
        check(controls.drainPressed().empty(), "A released key published an edge");
    }

    // Press and release animation, opacity scale and the focus loss reset.
    {
        TouchControls controls;
        controls.setViewport(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& layout = controls.layout();
        const auto& a = layout.buttonCenter[buttonIndex(TouchButton::A)];
        const auto& n = layout.buttonCenter[buttonIndex(TouchButton::N)];
        check(near(controls.buttonAlpha(TouchButton::A), 0.42f) && near(controls.buttonAlpha(TouchButton::N), 0.32f),
              "The idle alpha is wrong");
        check(near(controls.stickAlpha(), 0.30f) && near(controls.buttonScale(TouchButton::A), 1.0f),
              "The idle stick alpha or scale is wrong");
        controls.fingerDown(1, a.x, a.y);
        check(near(controls.buttonAlpha(TouchButton::A), 0.92f), "A press did not raise the alpha at once");
        controls.advance(25.0);
        check(near(controls.buttonAlpha(TouchButton::A), 0.92f), "The pressed alpha drifted");
        controls.advance(25.0);
        check(near(controls.buttonScale(TouchButton::A), 0.90f), "The key did not reach 0.90 in 50ms");
        controls.fingerUp(1);
        controls.advance(40.0);
        check(near(controls.buttonScale(TouchButton::A), 0.95f), "The key did not rebound halfway in 40ms");
        check(near(controls.buttonAlpha(TouchButton::A), 0.92f - 0.5f * 40.0f / 150.0f, 0.02f),
              "The alpha did not fade linearly from the release");
        controls.advance(40.0);
        check(near(controls.buttonScale(TouchButton::A), 1.0f), "The key did not rebound in 80ms");
        controls.advance(70.0);
        check(near(controls.buttonAlpha(TouchButton::A), 0.42f), "The alpha did not return to idle in 150ms");

        controls.setOpacityScale(0.5f);
        check(near(controls.buttonAlpha(TouchButton::A), 0.21f) && near(controls.stickAlpha(), 0.15f),
              "The opacity scale was not applied");
        controls.setOpacityScale(1.0f);

        controls.fingerDown(2, n.x, n.y);
        controls.fingerDown(3, a.x, a.y);
        controls.releaseAll();
        check(controls.held().empty() && !controls.buttonDown(TouchButton::A) && !controls.buttonDown(TouchButton::N) &&
                  controls.buttonFinger(TouchButton::A) == tt::touchNoFinger && controls.drainPressed().empty(),
              "Focus loss left a key bound");
        check(near(controls.buttonScale(TouchButton::A), 1.0f) && near(controls.buttonAlpha(TouchButton::A), 0.42f),
              "Focus loss left the animation mid flight");
    }

    // A window change keeps the fingers bound but re-clamps the layout.
    {
        TouchControls controls;
        controls.setViewport(1920.0f, 1080.0f, { 0.0f, 0.0f, 1920.0f, 1080.0f });
        const auto& layout = controls.layout();
        const auto& a = layout.buttonCenter[buttonIndex(TouchButton::A)];
        controls.fingerDown(1, a.x, a.y);
        controls.setViewport(640.0f, 360.0f, { 0.0f, 0.0f, 640.0f, 360.0f });
        check(!controls.buttonDown(TouchButton::A), "A key stayed held across a window change that moved it away");
        check(controls.held().empty(), "A stale key still holds input after a window change");
    }

    std::cout << "PASS touch layout, dead zone, hysteresis, hot zones, slide out and multi finger isolation\n";
    return 0;
}

int main() {
    try {
        run();
    } catch(const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
    return 0;
}
