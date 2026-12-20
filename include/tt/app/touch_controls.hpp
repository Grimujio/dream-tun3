#pragma once

#include "tt/app/keyboard.hpp"
#include "tt/core/input.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Virtual buttons and a fixed direction pad, independent of SDL.
namespace tt {

struct TouchPoint {
    float x = 0.0f, y = 0.0f;
};

struct TouchRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool contains(TouchPoint point) const { return point.x >= x && point.y >= y && point.x < x + w && point.y < y + h; }
};

enum class TouchButton : uint8_t { A, B, C, N };
inline constexpr unsigned touchButtonCount = 4;
inline constexpr unsigned touchMainButtonCount = 3;
inline constexpr int touchNoButton = -1;
inline constexpr int64_t touchNoFinger = -1;

// The four action buttons retain the existing confirm/cancel/menu/map bindings.
inline constexpr std::array<KeyAction, touchButtonCount> touchButtonKeys{ KeyAction::Confirm, KeyAction::Cancel,
                                                                          KeyAction::Menu, KeyAction::WorldMap };
inline constexpr std::array<InputAction, touchButtonCount> touchButtonActions{ InputAction::Confirm,
                                                                               InputAction::Cancel, InputAction::Menu,
                                                                               InputAction::WorldMap };

enum class TouchDirection : uint8_t { None, North, South, West, East };
inline constexpr float touchPadThird = 1.0f / 3.0f;
// Normalized source rectangles on the cross. The first is the neutral center.
inline constexpr std::array<TouchRect, 5> touchPadRegions{
    TouchRect{ touchPadThird, touchPadThird, touchPadThird, touchPadThird },
    TouchRect{ touchPadThird, 0.0f, touchPadThird, touchPadThird },
    TouchRect{ touchPadThird, 2.0f * touchPadThird, touchPadThird, touchPadThird },
    TouchRect{ 0.0f, touchPadThird, touchPadThird, touchPadThird },
    TouchRect{ 2.0f * touchPadThird, touchPadThird, touchPadThird, touchPadThird },
};

// Layout sizes are relative to the safe area or to the main button diameter.
inline constexpr float touchSafeInset = 0.04f;    // extra margin around the safe area
inline constexpr float touchButtonScale = 0.145f; // A/B/C visual diameter
inline constexpr float touchAuxScale = 0.68f;     // N visual diameter
inline constexpr float touchPadScale = 2.4f;
inline constexpr float touchArcChord = 1.32f;     // centre distance of neighbouring keys
inline constexpr float touchMainHitScale = 1.15f; // A/B/C hot zone
inline constexpr float touchAuxHitScale = 1.25f;  // N hot zone
inline constexpr float touchSlideOutScale = 1.5f; // drag-out release
inline constexpr float touchIdleAlpha = 0.42f;
inline constexpr float touchAuxIdleAlpha = 0.32f;
inline constexpr float touchPadIdleAlpha = 0.58f;
inline constexpr float touchPressedAlpha = 1.0f;
inline constexpr float touchPressedScale = 0.90f;
inline constexpr float touchReleaseScaleMilliseconds = 80.0f;
inline constexpr float touchReleaseAlphaMilliseconds = 150.0f;

inline float touchDistance(TouchPoint left, TouchPoint right) {
    return std::sqrt((left.x - right.x) * (left.x - right.x) + (left.y - right.y) * (left.y - right.y));
}

inline float touchIdleAlphaFor(unsigned index) {
    return index == unsigned(TouchButton::N) ? touchAuxIdleAlpha : touchIdleAlpha;
}

// Player-adjustable control sizes, in percent of the default layout.
inline constexpr unsigned touchSizeMinimum = 60;
inline constexpr unsigned touchSizeMaximum = 150;
inline constexpr unsigned touchSizeDefault = 100;
inline constexpr unsigned touchSizeStep = 5;
struct TouchSizes {
    unsigned buttons = touchSizeDefault;
    unsigned pad = touchSizeDefault;
};
inline unsigned clampTouchSize(unsigned percent) { return std::clamp(percent, touchSizeMinimum, touchSizeMaximum); }
// Snap an arbitrary value onto the step grid inside the allowed range.
inline unsigned snapTouchSize(long percent) {
    const long low = long(touchSizeMinimum), high = long(touchSizeMaximum), step = long(touchSizeStep);
    return unsigned(
        std::clamp(low + (std::max(low, std::min(high, percent)) - low + step / 2) / step * step, low, high));
}

// Where the player dragged each control to: an offset from its default place,
// measured in layout widths (x) and heights (y), so it survives size changes.
inline constexpr unsigned touchPadControl = touchButtonCount; // the direction pad's handle in the layout editor
struct TouchPositions {
    std::array<TouchPoint, touchButtonCount> buttons{};
    TouchPoint pad{};
};

struct TouchLayout {
    TouchRect layout{}; // the safe area shrunk by touchSafeInset * safe height
    TouchSizes sizes{};
    TouchPositions positions{};
    float windowWidth = 0.0f, windowHeight = 0.0f;
    std::array<TouchPoint, touchButtonCount> buttonCenter{};
    std::array<float, touchButtonCount> buttonRadius{};
    TouchRect directionPad{};

    static TouchLayout compute(float windowWidth, float windowHeight, TouchRect safeArea, TouchSizes sizes = {},
                               TouchPositions positions = {}) {
        TouchLayout result;
        result.windowWidth = windowWidth;
        result.windowHeight = windowHeight;
        result.sizes = sizes;
        const float buttonScale = float(sizes.buttons) / 100.0f;
        const float padScale = float(sizes.pad) / 100.0f;
        const float inset = touchSafeInset * safeArea.h;
        result.layout = { safeArea.x + inset, safeArea.y + inset, std::max(0.0f, safeArea.w - 2.0f * inset),
                          std::max(0.0f, safeArea.h - 2.0f * inset) };
        // Each control scales the default layout on its own: the keys by the key
        // size, the pad by the pad size. Neither size influences the other; when
        // large controls crowd each other the player drags them apart.
        const float defaultDiameter = std::min(touchButtonScale * result.layout.h, result.layout.w / 7.0f);
        const float diameter = buttonScale * defaultDiameter;
        const float mainRadius = 0.5f * diameter;
        result.buttonRadius = { mainRadius, mainRadius, mainRadius, 0.5f * touchAuxScale * diameter };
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
        const float padSide = touchPadScale * defaultDiameter * padScale;
        result.directionPad = { result.layout.x, result.layout.y + result.layout.h - padSide, padSide, padSide };
        // The player's offsets move every control; each stays whole inside the layout.
        const auto inside = [](float value, float low, float high) {
            return std::clamp(value, low, std::max(low, high));
        };
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            const float radius = result.buttonRadius[index];
            const TouchPoint centre = result.buttonCenter[index];
            result.buttonCenter[index] = { inside(centre.x + positions.buttons[index].x * result.layout.w,
                                                  result.layout.x + radius, result.layout.x + result.layout.w - radius),
                                           inside(centre.y + positions.buttons[index].y * result.layout.h,
                                                  result.layout.y + radius,
                                                  result.layout.y + result.layout.h - radius) };
        }
        result.directionPad.x = inside(result.directionPad.x + positions.pad.x * result.layout.w, result.layout.x,
                                       result.layout.x + result.layout.w - padSide);
        result.directionPad.y = inside(result.directionPad.y + positions.pad.y * result.layout.h, result.layout.y,
                                       result.layout.y + result.layout.h - padSide);
        result.positions = positions;
        return result;
    }

    TouchRect directionRegion(TouchDirection direction) const {
        const auto& region = touchPadRegions[unsigned(direction)];
        return { directionPad.x + region.x * directionPad.w, directionPad.y + region.y * directionPad.h,
                 region.w * directionPad.w, region.h * directionPad.h };
    }

    TouchDirection directionAt(TouchPoint point) const {
        for(unsigned index = 1; index < touchPadRegions.size(); ++index)
            if(directionRegion(TouchDirection(index)).contains(point)) return TouchDirection(index);
        return TouchDirection::None;
    }

    // A/B/C win by the nearest centre; N only answers when no main key is hit.
    int hitTest(TouchPoint point) const {
        if(buttonRadius[0] <= 0.0f) return touchNoButton;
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
    struct Viewport {
        float width = 0.0f, height = 0.0f;
        TouchRect safe{};
    } viewport_;
    TouchSizes sizes_{};
    TouchPositions positions_{};
    std::array<Button, touchButtonCount> buttons_{};
    int64_t padFinger_ = touchNoFinger;
    TouchPoint padFingerPosition_{};
    TouchDirection direction_ = TouchDirection::None;
    TouchDirection highlightedDirection_ = TouchDirection::None;
    float directionHighlight_ = 0.0f;
    InputActions held_{};
    std::vector<KeyAction> pressed_;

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

    bool outsideSlideOut(unsigned index, TouchPoint point) const {
        return touchDistance(point, layout_.buttonCenter[index]) > touchSlideOutScale * layout_.buttonRadius[index];
    }

    bool isBound(int64_t fingerId) const {
        if(padFinger_ == fingerId) return true;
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
        button.scale = touchPressedScale;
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
        if(direction != TouchDirection::None) {
            highlightedDirection_ = direction;
            directionHighlight_ = 1.0f;
            pressed_.push_back(directionKey(direction));
        }
        refreshHeld();
    }

public:
    TouchControls() {
        for(unsigned index = 0; index < touchButtonCount; ++index) buttons_[index].alpha = touchIdleAlphaFor(index);
    }

    void setViewport(float windowWidth, float windowHeight, TouchRect safeArea, TouchSizes sizes = {}) {
        sizes_ = { clampTouchSize(sizes.buttons), clampTouchSize(sizes.pad) };
        viewport_ = { windowWidth, windowHeight, safeArea };
        layout_ = TouchLayout::compute(windowWidth, windowHeight, safeArea, sizes_, positions_);
        for(unsigned index = 0; index < touchButtonCount; ++index)
            if(buttons_[index].finger != touchNoFinger &&
               outsideSlideOut(index, { buttons_[index].x, buttons_[index].y }))
                releaseButton(index);
        if(padFinger_ != touchNoFinger && layout_.directionAt(padFingerPosition_) != direction_) fingerUp(padFinger_);
    }

    // Re-lays out the controls with new sizes on the current viewport.
    void setSizes(TouchSizes sizes) { setViewport(viewport_.width, viewport_.height, viewport_.safe, sizes); }

    // Moves the controls; the returned layout holds the offsets clamped to the layout.
    const TouchLayout& setPositions(TouchPositions positions) {
        positions_ = positions;
        setViewport(viewport_.width, viewport_.height, viewport_.safe, sizes_);
        positions_ = layout_.positions;
        return layout_;
    }

    TouchSizes sizes() const { return sizes_; }
    TouchPositions positions() const { return positions_; }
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
        if(padFinger_ != touchNoFinger) return;
        const auto direction = layout_.directionAt({ x, y });
        if(direction == TouchDirection::None && !layout_.directionRegion(TouchDirection::None).contains({ x, y }))
            return;
        padFinger_ = fingerId;
        padFingerPosition_ = { x, y };
        setDirection(direction);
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
        if(padFinger_ != fingerId) return;
        padFingerPosition_ = { x, y };
        setDirection(layout_.directionAt(padFingerPosition_));
    }

    void fingerUp(int64_t fingerId) {
        for(unsigned index = 0; index < touchButtonCount; ++index)
            if(buttons_[index].finger == fingerId) {
                releaseButton(index);
                return;
            }
        if(padFinger_ != fingerId) return;
        padFinger_ = touchNoFinger;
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
        padFinger_ = touchNoFinger;
        direction_ = TouchDirection::None;
        highlightedDirection_ = TouchDirection::None;
        directionHighlight_ = 0.0f;
        pressed_.clear();
        refreshHeld();
    }

    InputActions held() const { return held_; }

    // Discrete edges since the previous drain, for the title menu and hotkeys.
    std::vector<KeyAction> drainPressed() {
        std::vector<KeyAction> result;
        result.swap(pressed_);
        return result;
    }

    void advance(double milliseconds) {
        if(milliseconds <= 0.0) return;
        const float elapsed = float(milliseconds);
        if(direction_ == TouchDirection::None)
            directionHighlight_ = std::max(0.0f, directionHighlight_ - elapsed / touchReleaseAlphaMilliseconds);
        for(unsigned index = 0; index < touchButtonCount; ++index) {
            auto& button = buttons_[index];
            if(button.down) continue;
            const float idle = touchIdleAlphaFor(index);
            button.scale =
                std::min(1.0f, button.scale + (1.0f - touchPressedScale) * elapsed / touchReleaseScaleMilliseconds);
            button.alpha =
                std::max(idle, button.alpha - (touchPressedAlpha - idle) * elapsed / touchReleaseAlphaMilliseconds);
        }
    }

    float buttonScale(TouchButton button) const { return buttons_[unsigned(button)].scale; }
    float buttonAlpha(TouchButton button) const { return buttons_[unsigned(button)].alpha; }
    TouchDirection highlightedDirection() const { return highlightedDirection_; }
    float directionHighlight() const { return directionHighlight_; }
};

} // namespace tt
