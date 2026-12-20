#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>

// Primitive-drawn overlay chrome shared by the Android settings gear and the
// layout editor bar. Everything is laid out in window coordinates and scaled
// to the output size at draw time, so it stays sharp at the native resolution.
namespace overlay {
struct Palette {
    SDL_FColor rim{ 0.88f, 0.72f, 0.42f, 0.95f };
    SDL_FColor fill{ 0.045f, 0.045f, 0.055f, 0.78f };
    SDL_FColor glyph{ 1.0f, 0.97f, 0.90f, 1.0f };
};

constexpr float tau = 6.28318530718f;

inline SDL_Vertex vertex(float x, float y, const SDL_FColor& color) {
    SDL_Vertex result{};
    result.position = { x, y };
    result.color = color;
    return result;
}

inline void quad(SDL_Renderer* renderer, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, const SDL_FColor& color) {
    const SDL_Vertex vertices[]{ vertex(a.x, a.y, color), vertex(b.x, b.y, color), vertex(c.x, c.y, color),
                                 vertex(a.x, a.y, color), vertex(c.x, c.y, color), vertex(d.x, d.y, color) };
    SDL_RenderGeometry(renderer, nullptr, vertices, 6, nullptr, 0);
}

// A filled circle.
inline void disc(SDL_Renderer* renderer, float cx, float cy, float radius, const SDL_FColor& color) {
    if(radius <= 0.0f) return;
    constexpr int segments = 32;
    std::array<SDL_Vertex, segments * 3> vertices{};
    for(int index = 0; index < segments; ++index) {
        const float first = tau * float(index) / float(segments);
        const float second = tau * float(index + 1) / float(segments);
        SDL_Vertex* triangle = vertices.data() + size_t(index) * 3;
        triangle[0] = vertex(cx, cy, color);
        triangle[1] = vertex(cx + std::cos(first) * radius, cy + std::sin(first) * radius, color);
        triangle[2] = vertex(cx + std::cos(second) * radius, cy + std::sin(second) * radius, color);
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), int(vertices.size()), nullptr, 0);
}

// The bordered square every overlay button is drawn on.
inline void frame(SDL_Renderer* renderer, float x, float y, float size, float windowWidth, float windowHeight,
                  int outputWidth, int outputHeight, const SDL_FColor& rim, const SDL_FColor& fill) {
    if(!renderer || size <= 0.0f || outputWidth <= 0 || outputHeight <= 0) return;
    const float scaleX = float(outputWidth) / windowWidth;
    const float scaleY = float(outputHeight) / windowHeight;
    const float left = x * scaleX, top = y * scaleY, width = size * scaleX, height = size * scaleY;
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
}

// Draws over the current blend mode and restores the default when done.
struct BlendScope {
    SDL_Renderer* renderer;
    explicit BlendScope(SDL_Renderer* value) : renderer(value) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }
    ~BlendScope() { SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE); }
};

} // namespace overlay
