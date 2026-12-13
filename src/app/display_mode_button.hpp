#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>

// Small title-screen button in the top-right safe-area corner. Android uses it
// to switch between height-fitted letterboxing and full-screen stretching; the
// desktop client keeps its stretch behaviour and never shows the button.
class DisplayModeButton {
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

    void render(SDL_Renderer* renderer, int outputWidth, int outputHeight, bool stretch) const {
        if(!renderer || size_ <= 0.0f || outputWidth <= 0 || outputHeight <= 0) return;
        const float scaleX = float(outputWidth) / windowWidth_;
        const float scaleY = float(outputHeight) / windowHeight_;
        const float left = x_ * scaleX;
        const float top = y_ * scaleY;
        const float width = size_ * scaleX;
        const float height = size_ * scaleY;
        const SDL_FColor rim =
            stretch ? SDL_FColor{ 1.0f, 0.84f, 0.45f, 1.0f } : SDL_FColor{ 0.88f, 0.72f, 0.42f, 0.95f };
        const SDL_FColor fill =
            stretch ? SDL_FColor{ 0.20f, 0.15f, 0.05f, 0.88f } : SDL_FColor{ 0.045f, 0.045f, 0.055f, 0.78f };
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const SDL_FRect background{ left, top, width, height };
        SDL_SetRenderDrawColorFloat(renderer, fill.r, fill.g, fill.b, fill.a);
        SDL_RenderFillRect(renderer, &background);
        SDL_SetRenderDrawColorFloat(renderer, rim.r, rim.g, rim.b, rim.a);
        SDL_RenderRect(renderer, &background);
        const float border = std::max(1.0f, 0.02f * (width + height));
        const SDL_FRect inner{ left + border, top + border, std::max(0.0f, width - 2.0f * border),
                               std::max(0.0f, height - 2.0f * border) };
        SDL_RenderRect(renderer, &inner);
        const float cx = left + 0.5f * width;
        const float cy = top + 0.5f * height;
        const float radius = 0.5f * std::min(width, height);
        const float inset = radius * 0.34f;
        const float length = radius * 0.30f;
        const float thick = std::max(2.0f, radius * 0.095f);
        const float glyphLeft = cx - inset, glyphRight = cx + inset, glyphTop = cy - inset, glyphBottom = cy + inset;
        SDL_SetRenderDrawColorFloat(renderer, 1.0f, 0.97f, 0.90f, 1.0f);
        const std::array<SDL_FRect, 8> bars{
            SDL_FRect{ glyphLeft, glyphTop, length, thick },
            SDL_FRect{ glyphLeft, glyphTop, thick, length },
            SDL_FRect{ glyphRight - length, glyphTop, length, thick },
            SDL_FRect{ glyphRight - thick, glyphTop, thick, length },
            SDL_FRect{ glyphLeft, glyphBottom - thick, length, thick },
            SDL_FRect{ glyphLeft, glyphBottom - length, thick, length },
            SDL_FRect{ glyphRight - length, glyphBottom - thick, length, thick },
            SDL_FRect{ glyphRight - thick, glyphBottom - length, thick, length },
        };
        for(const auto& bar : bars) SDL_RenderFillRect(renderer, &bar);
        if(stretch) {
            const float dot = std::max(2.0f, radius * 0.18f);
            const SDL_FRect centre{ cx - 0.5f * dot, cy - 0.5f * dot, dot, dot };
            SDL_SetRenderDrawColorFloat(renderer, rim.r, rim.g, rim.b, rim.a);
            SDL_RenderFillRect(renderer, &centre);
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    }

private:
    float windowWidth_ = 1.0f, windowHeight_ = 1.0f;
    float x_ = 0.0f, y_ = 0.0f, size_ = 0.0f;
};
