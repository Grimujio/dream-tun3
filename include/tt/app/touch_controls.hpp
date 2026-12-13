#pragma once

#include "tt/app/keyboard.hpp"
#include "tt/core/input.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Honour-of-Kings style virtual controls: adaptive layout, per-finger state
// machine and press animation. No SDL type appears here, so the behaviour is
// unit-tested without a window and src/app/touch_ui.hpp only binds it to SDL3.
namespace tt {

struct TouchPoint {
    float x = 0.0f, y = 0.0f;
};

struct TouchRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

enum class TouchButton : uint8_t { A, B, C, N };
inline constexpr unsigned touchButtonCount = 4;
inline constexpr unsigned touchMainButtonCount = 3;
inline constexpr int touchNoButton = -1;
inline constexpr int64_t touchNoFinger = -1;

// The four keys drive the existing confirm/cancel/menu/map actions; the stick
// drives the four directions.
inline constexpr std::array<KeyAction, touchButtonCount> touchButtonKeys{ KeyAction::Confirm, KeyAction::Cancel,
                                                                          KeyAction::Menu, KeyAction::WorldMap };
inline constexpr std::array<InputAction, touchButtonCount> touchButtonActions{ InputAction::Confirm,
                                                                               InputAction::Cancel, InputAction::Menu,
                                                                               InputAction::WorldMap };

enum class TouchDirection : uint8_t { None, North, South, West, East };

// Layout rules, all relative to H = layout_rect.h or to D = 0.145 * H.
inline constexpr float touchSafeInset = 0.04f;      // extra margin around the safe area
inline constexpr float touchButtonScale = 0.145f;   // A/B/C visual diameter
inline constexpr float touchAuxScale = 0.68f;       // N visual diameter
inline constexpr float touchStickBaseScale = 2.10f; // stick base visual diameter
inline constexpr float touchStickKnobScale = 0.82f; // stick knob visual diameter
inline constexpr float touchArcChord = 1.32f;       // centre distance of neighbouring keys
inline constexpr float touchMainHitScale = 1.15f;   // A/B/C hot zone
inline constexpr float touchAuxHitScale = 1.25f;    // N hot zone
inline constexpr float touchSlideOutScale = 1.5f;   // drag-out release
inline constexpr float touchStickZone = 0.45f;      // window share that owns the stick
inline constexpr float touchStickReach = 0.78f;     // knob travel, in base radii
inline constexpr float touchStickDeadzone = 0.18f;  // no direction below this, in base radii
inline constexpr float touchStickHysteresis = 5.0f; // degrees kept around every 45 degree boundary
inline constexpr float touchIdleAlpha = 0.42f;
inline constexpr float touchAuxIdleAlpha = 0.32f;
inline constexpr float touchStickIdleAlpha = 0.30f;
inline constexpr float touchPressedAlpha = 0.92f;
inline constexpr float touchStickActiveAlpha = 0.85f;
inline constexpr float touchPressedScale = 0.90f;
inline constexpr float touchPressMilliseconds = 50.0f;
inline constexpr float touchReleaseScaleMilliseconds = 80.0f;
inline constexpr float touchReleaseAlphaMilliseconds = 150.0f;

inline float touchDistance(TouchPoint left, TouchPoint right) {
    return std::sqrt((left.x - right.x) * (left.x - right.x) + (left.y - right.y) * (left.y - right.y));
}

inline float touchIdleAlphaFor(unsigned index) {
    return index == unsigned(TouchButton::N) ? touchAuxIdleAlpha : touchIdleAlpha;
}

struct TouchLayout {
    TouchRect layout{}; // the safe area shrunk by touchSafeInset * safe height
    float windowWidth = 0.0f, windowHeight = 0.0f;
    float diameter = 0.0f; // D
    std::array<TouchPoint, touchButtonCount> buttonCenter{};
    std::array<float, touchButtonCount> buttonRadius{};
    TouchPoint stickDock{};
    float stickBaseRadius = 0.0f;
    float stickKnobRadius = 0.0f;

    static TouchLayout compute(float windowWidth, float windowHeight, TouchRect safeArea) {
        TouchLayout result;
        result.windowWidth = windowWidth;
        result.windowHeight = windowHeight;
        const float inset = touchSafeInset * safeArea.h;
        result.layout = { safeArea.x + inset, safeArea.y + inset, std::max(0.0f, safeArea.w - 2.0f * inset),
                          std::max(0.0f, safeArea.h - 2.0f * inset) };
        const float diameter = touchButtonScale * result.layout.h;
        result.diameter = diameter;
        const float mainRadius = 0.5f * diameter;
        result.buttonRadius = { mainRadius, mainRadius, mainRadius, 0.5f * touchAuxScale * diameter };
        result.stickBaseRadius = 0.5f * touchStickBaseScale * diameter;
        result.stickKnobRadius = 0.5f * touchStickKnobScale * diameter;
        // A/B/C sit on a quarter circle around the bottom right corner at 180,
        // 135 and 90 degrees with 1.32 D between neighbours. The arc centre sits
        // one key radius inside the corner so the outer edges of A and C touch
        // the layout corner instead of hanging over the safe area margin.
        const float arcRadius = touchArcChord * diameter / (2.0f * std::sin(3.14159265358979323846f / 8.0f));
        const float cornerX = result.layout.x + result.layout.w - mainRadius;
        const float cornerY = result.layout.y + result.layout.h - mainRadius;
        const float diagonal = arcRadius * std::sqrt(0.5f);
        result.buttonCenter[unsigned(TouchButton::A)] = { cornerX - arcRadius, cornerY };
        result.buttonCenter[unsigned(TouchButton::B)] = { cornerX - diagonal, cornerY - diagonal };
        result.buttonCenter[unsigned(TouchButton::C)] = { cornerX, cornerY - arcRadius };
        // N stays left of A, clear of the high frequency cluster.
        result.buttonCenter[unsigned(TouchButton::N)] = {
            result.buttonCenter[unsigned(TouchButton::A)].x - touchArcChord * diameter, cornerY
        };
        result.stickDock = { result.layout.x + result.stickBaseRadius,
                             result.layout.y + result.layout.h - result.stickBaseRadius };
        return result;
    }

    // A/B/C win by the nearest centre; N only answers when no main key is hit.
    int hitTest(TouchPoint point) const {
        int best = touchNoButton;
        float bestDistance = 0.0f;
        for(unsigned index = 0; index < touchMainButtonCount; ++index) {
            const float distance = touchDistance(point, buttonCenter[index]);
            if(distance > touchMainHitScale * buttonRadius[index]) continue;
            if(best == touchNoButton || distance < bestDistance) {
                best = int(index);
                bestDistance = distance;
            }
        }
        if(best != touchNoButton) return best;
        const float distance = touchDistance(point, buttonCenter[unsigned(TouchButton::N)]);
        return distance <= touchAuxHitScale * buttonRadius[unsigned(TouchButton::N)] ? int(TouchButton::N)
                                                                                     : touchNoButton;
    }
};

class TouchControls {
    struct Button {
        int64_t finger = touchNoFinger;
        float x = 0.0f, y = 0.0f;
        bool down = false;
        float scale = 1.0f;
        float alpha = 0.0f;
    };

    TouchLayout layout_ = TouchLayout::compute(0.0f, 0.0f, {});
    std::array<Button, touchButtonCount> buttons_{};
    int64_t stickFinger_ = touchNoFinger;
    TouchPoint stickBase_{}, stickFingerPosition_{}, stickOffset_{};
    TouchDirection direction_ = TouchDirection::None;
    InputActions held_{};
    std::vector<KeyAction> pressed_;
    float opacityScale_ = 1.0f;

    static bool keepsDirection(TouchDirection direction, float dx, float dy) {
        // tan(45 degrees + hysteresis): the quadrant of the held direction,
        // widened by the hysteresis band.
        const float limit = std::tan(0.78539816339744830962f + touchStickHysteresis * 0.017453292519943295f);
        const float ax = std::fabs(dx), ay = std::fabs(dy);
        switch(direction) {
        case TouchDirection::East: return dx > 0.0f && ay <= ax * limit;
        case TouchDirection::West: return dx < 0.0f && ay <= ax * limit;
        case TouchDirection::South: return dy > 0.0f && ax <= ay * limit;
        case TouchDirection::North: return dy < 0.0f && ax <= ay * limit;
        default: return false;
        }
    }

    static TouchDirection quadrantDirection(float dx, float dy) {
        if(std::fabs(dx) >= std::fabs(dy)) return dx >= 0.0f ? TouchDirection::East : TouchDirection::West;
        return dy >= 0.0f ? TouchDirection::South : TouchDirection::North;
    }

    static KeyAction directionKey(TouchDirection direction) {
        switch(direction) {
        case TouchDirection::North: return KeyAction::North;
        case TouchDirection::South: return KeyAction::South;
        case TouchDirection::West: return KeyAction::West;
        case TouchDirection::East: return KeyAction::East;
        default: return KeyAction::Count;
        }
    }

    static InputAction directionAction(TouchDirection direction) {
        switch(direction) {
        case TouchDirection::North: return InputAction::North;
        case TouchDirection::South: return InputAction::South;
        case TouchDirection::West: return InputAction::West;
        case TouchDirection::East: return InputAction::East;
        default: return InputAction::North;
        }
    }

    static float clampUnit(float value) { return std::clamp(value, 0.0f, 1.0f); }

    static float clampAxis(float value, float low, float high) {
        return low > high ? 0.5f * (low + high) : std::clamp(value, low, high);
    }

    TouchPoint clampBase(TouchPoint point) const {
        const float radius = layout_.stickBaseRadius;
        return { clampAxis(point.x, layout_.layout.x + radius, layout_.layout.x + layout_.layout.w - radius),
                 clampAxis(point.y, layout_.layout.y + radius, layout_.layout.y + layout_.layout.h - radius) };
    }

    bool outsideSlideOut(unsigned index, TouchPoint point) const {
        return touchDistance(point, layout_.buttonCenter[index]) > touchSlideOutScale * layout_.buttonRadius[index];
    }

    bool isBound(int64_t fingerId) const {
        if(stickFinger_ == fingerId) return true;
        for(const auto& button : buttons_)
            if(button.finger == fingerId) return true;
        return false;
    }

    void refreshHeld() {
        held_ = {};
        for(unsigned index = 0; index < touchButtonCount; ++index)
            if(buttons_[index].down) held_ |= touchButtonActions[index];
        if(direction_ != TouchDirection::None) held_ |= directionAction(direction_);
    }

    void pressButton(unsigned index) {
        auto& button = buttons_[index];
        if(button.down) return;
        button.down = true;
        button.alpha = touchPressedAlpha;
        pressed_.push_back(touchButtonKeys[index]);
        refreshHeld();
    }

    void releaseButton(unsigned index) {
        auto& button = buttons_[index];
        button.finger = touchNoFinger;
        if(!button.down) return;
        button.down = false;
        refreshHeld();
    }

    void setDirection(TouchDirection direction) {
        if(direction == direction_) return;
        direction_ = direction;
        if(direction != TouchDirection::None) pressed_.push_back(directionKey(direction));
        refreshHeld();
    }

    void updateStick() {
        float dx = stickFingerPosition_.x - stickBase_.x;
        float dy = stickFingerPosition_.y - stickBase_.y;
        const float reach = touchStickReach * layout_.stickBaseRadius;
        float length = std::sqrt(dx * dx + dy * dy);
        if(length > reach) {
            dx *= reach / length;
            dy *= reach / length;
            length = reach;
        }
        stickOffset_ = { dx, dy };
        if(length < touchStickDeadzone * layout_.stickBaseRadius) {
            setDirection(TouchDirection::None);
            return;
        }
        setDirection(direction_ != TouchDirection::None && keepsDirection(direction_, dx, dy)
                         ? direction_
                         : quadrantDirection(dx, dy));
    }

public:
    TouchControls() {
        for(unsigned index = 0; index < touchButtonCount; ++index) buttons_[index].alpha = touchIdleAlphaFor(index);
    }

    void setViewport(float windowWidth, float windowHeight, TouchRect safeArea) {
        layout_ = TouchLayout::compute(windowWidth, windowHeight, safeArea);
        for(unsigned index = 0; index < touchButtonCount; ++index)
            if(buttons_[index].finger != touchNoFinger &&
               outsideSlideOut(index, { buttons_[index].x, buttons_[index].y }))
                releaseButton(index);
        if(stickFinger_ == touchNoFinger) {
            stickBase_ = layout_.stickDock;
            stickFingerPosition_ = stickBase_;
        } else {
            stickBase_ = clampBase(stickBase_);
            updateStick();
        }
        refreshHeld();
    }

    const TouchLayout& layout() const { return layout_; }

    void fingerDown(int64_t fingerId, float x, float y) {
        if(isBound(fingerId)) return;
        const int hit = layout_.hitTest({ x, y });
        if(hit != touchNoButton) {
            auto& button = buttons_[size_t(hit)];
            if(button.finger != touchNoFinger) return;
            button.finger = fingerId;
            button.x = x;
            button.y = y;
            pressButton(size_t(hit));
            return;
        }
        if(stickFinger_ != touchNoFinger || x >= layout_.windowWidth * touchStickZone) return;
        stickFinger_ = fingerId;
        stickBase_ = clampBase({ x, y });
        stickFingerPosition_ = { x, y };
        updateStick();
    }

    void fingerMove(int64_t fingerId, float x, float y) {
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            auto& button = buttons_[index];
            if(button.finger != fingerId) continue;
            button.x = x;
            button.y = y;
            if(outsideSlideOut(index, { x, y })) releaseButton(index);
            return;
        }
        if(stickFinger_ != fingerId) return;
        stickFingerPosition_ = { x, y };
        updateStick();
    }

    void fingerUp(int64_t fingerId) {
        for(unsigned index = 0; index < touchButtonCount; ++index)
            if(buttons_[index].finger == fingerId) {
                releaseButton(index);
                return;
            }
        if(stickFinger_ != fingerId) return;
        stickFinger_ = touchNoFinger;
        stickBase_ = layout_.stickDock;
        stickFingerPosition_ = stickBase_;
        stickOffset_ = {};
        setDirection(TouchDirection::None);
    }

    // Focus loss and window changes drop every binding so no key stays held.
    void releaseAll() {
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            buttons_[index].finger = touchNoFinger;
            buttons_[index].down = false;
            buttons_[index].scale = 1.0f;
            buttons_[index].alpha = touchIdleAlphaFor(index);
        }
        stickFinger_ = touchNoFinger;
        stickBase_ = layout_.stickDock;
        stickFingerPosition_ = stickBase_;
        stickOffset_ = {};
        direction_ = TouchDirection::None;
        pressed_.clear();
        refreshHeld();
    }

    InputActions held() const { return held_; }
    TouchDirection direction() const { return direction_; }

    // Discrete edges since the previous drain, for the title menu and hotkeys.
    std::vector<KeyAction> drainPressed() {
        std::vector<KeyAction> result;
        result.swap(pressed_);
        return result;
    }

    void advance(double milliseconds) {
        if(milliseconds <= 0.0) return;
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            auto& button = buttons_[index];
            const float idle = touchIdleAlphaFor(index);
            if(button.down) {
                button.alpha = touchPressedAlpha;
                button.scale =
                    std::max(touchPressedScale,
                             button.scale - (1.0f - touchPressedScale) * float(milliseconds) / touchPressMilliseconds);
                continue;
            }
            button.scale = std::min(1.0f, button.scale + (1.0f - touchPressedScale) * float(milliseconds) /
                                                             touchReleaseScaleMilliseconds);
            button.alpha = std::max(idle, button.alpha - (touchPressedAlpha - idle) * float(milliseconds) /
                                                             touchReleaseAlphaMilliseconds);
        }
    }

    bool buttonDown(TouchButton button) const { return buttons_[unsigned(button)].down; }
    int64_t buttonFinger(TouchButton button) const { return buttons_[unsigned(button)].finger; }
    float buttonScale(TouchButton button) const { return buttons_[unsigned(button)].scale; }
    float buttonAlpha(TouchButton button) const { return clampUnit(buttons_[unsigned(button)].alpha * opacityScale_); }
    bool stickActive() const { return stickFinger_ != touchNoFinger; }
    int64_t stickFinger() const { return stickFinger_; }
    TouchPoint stickBase() const { return stickBase_; }
    TouchPoint stickKnob() const { return { stickBase_.x + stickOffset_.x, stickBase_.y + stickOffset_.y }; }
    float stickAlpha() const {
        return clampUnit((stickActive() ? touchStickActiveAlpha : touchStickIdleAlpha) * opacityScale_);
    }
    float opacityScale() const { return opacityScale_; }
    void setOpacityScale(float scale) { opacityScale_ = std::max(0.0f, scale); }
};

} // namespace tt
