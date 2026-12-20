#pragma once

#include "overlay_shapes.hpp"

// Settings gear drawn with primitives in the top-right safe-area corner. It is
// shown on the title screen and during play; Android opens its settings panel
// from it, the desktop client never shows it.
class SettingsButton {
public:
    void layout(float windowWidth, float windowHeight, const SDL_Rect& safeArea) {
        windowWidth_ = std::max(1.0f, windowWidth);
        windowHeight_ = std::max(1.0f, windowHeight);
        const float safeX = float(safeArea.x);
        const float safeY = float(safeArea.y);
        const float safeWidth = float(safeArea.w > 0 ? safeArea.w : int(windowWidth));
        const float safeHeight = float(safeArea.h > 0 ? safeArea.h : int(windowHeight));
        const float side = std::clamp(0.085f * safeHeight, 40.0f, 96.0f);
        const float margin = 0.022f * safeHeight;
        x_ = std::max(safeX, safeX + safeWidth - margin - side);
        y_ = std::max(safeY, safeY + margin);
        size_ = side;
    }

    bool hitTest(float x, float y) const {
        if(size_ <= 0.0f) return false;
        const float pad = 0.35f * size_;
        return x >= x_ - pad && x <= x_ + size_ + pad && y >= y_ - pad && y <= y_ + size_ + pad;
    }

    void render(SDL_Renderer* renderer, int outputWidth, int outputHeight) const {
        if(!renderer || size_ <= 0.0f || outputWidth <= 0 || outputHeight <= 0) return;
        overlay::Palette colours;
        overlay::BlendScope blend(renderer);
        overlay::frame(renderer, x_, y_, size_, windowWidth_, windowHeight_, outputWidth, outputHeight, colours.rim,
                       colours.fill);
        const float scaleX = float(outputWidth) / windowWidth_;
        const float scaleY = float(outputHeight) / windowHeight_;
        const float cx = x_ * scaleX + 0.5f * size_ * scaleX;
        const float cy = y_ * scaleY + 0.5f * size_ * scaleY;
        const float radius = 0.30f * std::min(size_ * scaleX, size_ * scaleY);
        // Eight teeth, a disc and a punched-out hub make the gear.
        constexpr int teeth = 8;
        for(int index = 0; index < teeth; ++index) {
            const float angle = overlay::tau * float(index) / float(teeth);
            const float cosine = std::cos(angle), sine = std::sin(angle);
            const float halfWidth = radius * 0.15f;
            const float inner = radius * 0.62f, outer = radius;
            overlay::quad(renderer,
                          { cx + cosine * inner - sine * halfWidth, cy + sine * inner + cosine * halfWidth },
                          { cx + cosine * inner + sine * halfWidth, cy + sine * inner - cosine * halfWidth },
                          { cx + cosine * outer + sine * halfWidth, cy + sine * outer - cosine * halfWidth },
                          { cx + cosine * outer - sine * halfWidth, cy + sine * outer + cosine * halfWidth },
                          colours.glyph);
        }
        overlay::disc(renderer, cx, cy, radius * 0.76f, colours.glyph);
        overlay::disc(renderer, cx, cy, radius * 0.30f, colours.fill);
    }

private:
    float windowWidth_ = 1.0f, windowHeight_ = 1.0f;
    float x_ = 0.0f, y_ = 0.0f, size_ = 0.0f;
};
