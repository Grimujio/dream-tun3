#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include "sdl_client_surface.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
void check(bool success) {
    if(!success) throw std::runtime_error(std::string("SDL presentation: ") + SDL_GetError());
}
// Sample at pixel centers. Exact ties go to the next texel, including on downscale.
int sample(int p, int src, int dst) { return int((2LL * p + 1) * src / (2LL * dst)); }
}

SDL_Rect FrameViewport::destination(int w, int h) const {
    if(w <= 0 || h <= 0 || cropWidth <= 0 || cropWidth > width || height <= 0 || stride < width) return {};
    if(!fit) return { 0, 0, w, h };
    const auto dw = int(std::min<int64_t>(w, int64_t(h) * cropWidth / height));
    const auto dh = int(std::min<int64_t>(h, int64_t(w) * height / cropWidth));
    return { (w - dw) / 2, (h - dh) / 2, dw, dh };
}
bool FrameViewport::mapInput(int& x, int& y, int w, int h) const {
    const auto r = destination(w, h);
    if(x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return false;
    x = (width - cropWidth) / 2 + int(int64_t(x - r.x) * cropWidth / r.w);
    y = int(int64_t(y - r.y) * height / r.h);
    return true;
}

void SdlClientSurface::dropTexture() {
    if(texture) SDL_DestroyTexture(texture);
    if(mapBgTexture) SDL_DestroyTexture(mapBgTexture);
    if(mapFgTexture) SDL_DestroyTexture(mapFgTexture);
    if(spriteAtlas) SDL_DestroyTexture(spriteAtlas);
    if(uiOverlayTexture) SDL_DestroyTexture(uiOverlayTexture);
    texture = nullptr;
    mapBgTexture = nullptr;
    mapFgTexture = nullptr;
    spriteAtlas = nullptr;
    uiOverlayTexture = nullptr;
    cachedSceneKey = nullptr;
    cachedMapPalette = {};
    mapOriginX = mapOriginY = 0;
    mapTexW = mapTexH = atlasW = atlasH = 0;
}
void SdlClientSurface::reset() {
    dropTexture();
    if(window) {
        if(renderer) SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    renderer = nullptr;
    window = nullptr;
    vsyncEnabled = false;
}
void SdlClientSurface::attach(SDL_Renderer* target) {
    reset();
    renderer = target;
}
void SdlClientSurface::createWindow(const char* title, int width, int height, int minWidth, int minHeight,
                                    bool hidden) {
    reset();
    SDL_SetMainReady();
    check(SDL_InitSubSystem(SDL_INIT_VIDEO));
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
#ifdef _WIN32
    flags |= SDL_WINDOW_OPENGL;
#elif defined(__ANDROID__)
    flags |= SDL_WINDOW_FULLSCREEN;
#endif
    if(hidden) flags |= SDL_WINDOW_HIDDEN;
    window = SDL_CreateWindow(title, width, height, flags);
#ifdef _WIN32
    if(!window) window = SDL_CreateWindow(title, width, height, flags & ~SDL_WINDOW_OPENGL);
#endif
    if(!window) {
        const std::string error = SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(error);
    }
    if(minWidth > 0 && minHeight > 0) SDL_SetWindowMinimumSize(window, minWidth, minHeight);
    recreateRenderer();
}
#ifdef _WIN32
HWND SdlClientSurface::nativeHandle() const {
    if(!window) return nullptr;
    return static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}
#endif
void SdlClientSurface::recreateRenderer() {
    dropTexture();
    if(renderer) {
        auto* previous = renderer;
        renderer = nullptr;
        SDL_DestroyRenderer(previous);
    }
#ifdef _WIN32
    // Prefer OpenGL on Windows desktop so VSync tracks the window's active DWM VBlank
    // without DXGI flip-model multi-refresh-rate frame drops; fall back to SDL default.
    renderer = SDL_CreateRenderer(window, "opengl");
    if(!renderer) renderer = SDL_CreateRenderer(window, nullptr);
#else
    renderer = SDL_CreateRenderer(window, nullptr);
#endif
    check(renderer != nullptr);
    vsyncEnabled = SDL_SetRenderVSync(renderer, 1);
}
void SdlClientSurface::handleEvent(const SDL_Event& event) {
    if(!window) return;
    if(event.type == SDL_EVENT_RENDER_DEVICE_LOST)
        recreateRenderer();
    else if(event.type == SDL_EVENT_RENDER_DEVICE_RESET)
        dropTexture();
}

void SdlClientSurface::upload(const std::vector<uint32_t>& pixels, FrameViewport view, SDL_Rect output) {
    const int left = (view.width - view.cropWidth) / 2;
    // Let SDL scale integer axes. Fractional axes need deterministic tie breaking
    // across software and hardware renderers, so expand only those axes on upload.
    const int w = output.w % view.cropWidth ? output.w : view.cropWidth;
    const int h = output.h % view.height ? output.h : view.height;
    if(!texture || tw != w || th != h) {
        dropTexture();
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        check(texture != nullptr);
        check(SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST));
        check(SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE));
        tw = w;
        th = h;
    }
    auto first = pixels.data() + left;
    if(w == view.cropWidth && h == view.height) {
        check(SDL_UpdateTexture(texture, nullptr, first, view.stride * 4));
        return;
    }
    if(int(columns.size()) != w || columnSource != view.cropWidth) {
        columns.resize(w);
        columnSource = view.cropWidth;
        for(int i = 0; i < w; ++i) columns[i] = sample(i, columnSource, w);
    }
    if(int(rows.size()) != h || rowSource != view.height) {
        rows.resize(h);
        rowSource = view.height;
        for(int i = 0; i < h; ++i) rows[i] = sample(i, rowSource, h);
    }
    void* base = nullptr;
    int pitch = 0;
    check(SDL_LockTexture(texture, nullptr, &base, &pitch));
    int previous = -1;
    for(int y = 0; y < h; ++y) {
        int row = rows[y];
        auto src = first + size_t(row) * view.stride;
        auto dst = static_cast<unsigned char*>(base) + size_t(y) * pitch;
        if(row == previous)
            std::memcpy(dst, dst - pitch, size_t(w) * 4);
        else if(w == view.cropWidth)
            std::memcpy(dst, src, size_t(w) * 4);
        else {
            auto out = reinterpret_cast<uint32_t*>(dst);
            for(int x = 0; x < w; ++x) out[x] = src[columns[x]];
        }
        previous = row;
    }
    SDL_UnlockTexture(texture);
}

bool SdlClientSurface::present(const std::vector<uint32_t>& pixels, FrameViewport view) {
    if(!renderer) return false;
    if(view.stride <= 0 || view.height <= 0 || view.stride > std::numeric_limits<int>::max() / 4 ||
       size_t(view.height) > pixels.size() / view.stride)
        throw std::invalid_argument("Invalid frame storage");
    for(int attempt = 0; attempt < 2; ++attempt) {
        try {
            int width = 0, height = 0;
            check(SDL_GetRenderOutputSize(renderer, &width, &height));
            const auto output = view.destination(width, height);
            if(!output.w || !output.h) return false;
            upload(pixels, view, output);
            const SDL_FRect dst{ float(output.x), float(output.y), float(output.w), float(output.h) };
            check(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));
            check(SDL_RenderClear(renderer));
            check(SDL_RenderTexture(renderer, texture, nullptr, &dst));
            if(overlayCallback) overlayCallback(renderer, width, height);
            check(SDL_FlushRenderer(renderer));
            check(SDL_RenderPresent(renderer));
            return true;
        } catch(const std::runtime_error&) {
            if(attempt || !window) throw;
            recreateRenderer();
        }
    }
    return false;
}

void SdlClientSurface::ensureMapTextures(const tt::WorldLayeredFrame& frame) {
    constexpr int localThreshold = 512;
    constexpr int localWidth = 512, localHeight = 416;
    constexpr int localMargin = 96;
    const bool useLocalWindow = frame.renderMapRegion && frame.waveRows.empty() &&
                                (frame.mapWidth > localThreshold || frame.mapHeight > localThreshold);
    const bool keyAndPaletteMatch =
        mapBgTexture && mapFgTexture && cachedSceneKey == frame.sceneKey && cachedMapPalette == frame.palette;
    int targetOriginX = 0, targetOriginY = 0;
    int targetW = frame.mapWidth, targetH = frame.mapHeight;
    if(useLocalWindow) {
        const int visX0 = std::clamp(int(std::floor(frame.cameraX)), 0, frame.mapWidth);
        const int visY0 = std::clamp(int(std::floor(frame.cameraY)), 0, frame.mapHeight);
        const int visX1 = std::clamp(int(std::ceil(frame.cameraX + 320.0)), visX0, frame.mapWidth);
        const int visY1 = std::clamp(int(std::ceil(frame.cameraY + 224.0)), visY0, frame.mapHeight);
        if(keyAndPaletteMatch && visX0 >= mapOriginX && visY0 >= mapOriginY && visX1 <= mapOriginX + mapTexW &&
           visY1 <= mapOriginY + mapTexH)
            return;
        targetW = std::min(frame.mapWidth, localWidth);
        targetH = std::min(frame.mapHeight, localHeight);
        const int maxOriginX = std::max(0, frame.mapWidth - targetW);
        const int maxOriginY = std::max(0, frame.mapHeight - targetH);
        const int rawX = std::max(0, visX0 - localMargin);
        const int rawY = std::max(0, visY0 - localMargin);
        targetOriginX = std::min(maxOriginX, (rawX / 32) * 32);
        targetOriginY = std::min(maxOriginY, (rawY / 32) * 32);
        if(targetOriginX > visX0) targetOriginX = std::max(0, (visX0 / 32) * 32);
        if(targetOriginY > visY0) targetOriginY = std::max(0, (visY0 / 32) * 32);
        if(targetOriginX + targetW < visX1) targetOriginX = std::min(maxOriginX, visX1 - targetW);
        if(targetOriginY + targetH < visY1) targetOriginY = std::min(maxOriginY, visY1 - targetH);
        frame.renderMapRegion(mapBgPixels, mapFgPixels, targetOriginX, targetOriginY, targetW, targetH);
    } else {
        if(keyAndPaletteMatch && mapOriginX == 0 && mapOriginY == 0 && mapTexW == frame.mapWidth &&
           mapTexH == frame.mapHeight)
            return;
        frame.renderMapLayers(mapBgPixels, mapFgPixels);
    }
    if(!mapBgTexture || mapTexW != targetW || mapTexH != targetH) {
        if(mapBgTexture) SDL_DestroyTexture(mapBgTexture);
        if(mapFgTexture) SDL_DestroyTexture(mapFgTexture);
        mapBgTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, targetW, targetH);
        check(mapBgTexture != nullptr);
        check(SDL_SetTextureScaleMode(mapBgTexture, SDL_SCALEMODE_NEAREST));
        check(SDL_SetTextureBlendMode(mapBgTexture, SDL_BLENDMODE_NONE));
        mapFgTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, targetW, targetH);
        check(mapFgTexture != nullptr);
        check(SDL_SetTextureScaleMode(mapFgTexture, SDL_SCALEMODE_NEAREST));
        check(SDL_SetTextureBlendMode(mapFgTexture, SDL_BLENDMODE_BLEND));
        mapTexW = targetW;
        mapTexH = targetH;
    }
    check(SDL_UpdateTexture(mapBgTexture, nullptr, mapBgPixels.data(), targetW * 4));
    check(SDL_UpdateTexture(mapFgTexture, nullptr, mapFgPixels.data(), targetW * 4));
    mapOriginX = targetOriginX;
    mapOriginY = targetOriginY;
    cachedSceneKey = frame.sceneKey;
    cachedMapPalette = frame.palette;
}

bool SdlClientSurface::presentLayered(const tt::WorldLayeredFrame& frame, bool fit) {
    if(!renderer || !frame.sceneKey || frame.mapWidth <= 0 || frame.mapHeight <= 0) return false;
    for(int attempt = 0; attempt < 2; ++attempt) {
        try {
            int outW = 0, outH = 0;
            check(SDL_GetRenderOutputSize(renderer, &outW, &outH));
            if(outW <= 0 || outH <= 0) return false;
            const auto output = FrameViewport{ 320, 224, 320, 320, fit }.destination(outW, outH);
            if(!output.w || !output.h) return false;
            const SDL_Rect gameArea{ output.x, output.y, output.w, output.h };
            const SDL_FRect gameRect{ float(output.x), float(output.y), float(output.w), float(output.h) };
            const uint32_t bgRgb = frame.palette.size() ? frame.palette[0] : 0u;
            check(SDL_SetRenderClipRect(renderer, nullptr));
            check(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));
            check(SDL_RenderClear(renderer));
            check(SDL_SetRenderDrawColor(renderer, uint8_t((bgRgb >> 16) & 255), uint8_t((bgRgb >> 8) & 255),
                                         uint8_t(bgRgb & 255), 255));
            check(SDL_RenderFillRect(renderer, &gameRect));
            if(frame.flash) {
                check(SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255));
                check(SDL_RenderFillRect(renderer, &gameRect));
                if(overlayCallback) overlayCallback(renderer, outW, outH);
                check(SDL_FlushRenderer(renderer));
                check(SDL_RenderPresent(renderer));
                return true;
            }
            check(SDL_SetRenderClipRect(renderer, &gameArea));
            ensureMapTextures(frame);
            constexpr int packSide = 512;
            if(!spriteAtlas || atlasW != packSide || atlasH != packSide) {
                if(spriteAtlas) SDL_DestroyTexture(spriteAtlas);
                spriteAtlas = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                                packSide, packSide);
                check(spriteAtlas != nullptr);
                check(SDL_SetTextureScaleMode(spriteAtlas, SDL_SCALEMODE_NEAREST));
                check(SDL_SetTextureBlendMode(spriteAtlas, SDL_BLENDMODE_BLEND));
                atlasW = atlasH = packSide;
            }
            struct PackedSprite {
                SDL_FRect src;
                SDL_FRect dst;
                bool overForeground;
            };
            const float scaleX = float(output.w) / 320.0f, scaleY = float(output.h) / 224.0f;
            const float originX = float(output.x), originY = float(output.y);
            std::vector<PackedSprite> packed;
            packed.reserve(frame.sprites.size());
            if(!frame.sprites.empty()) {
                int penX = 0, penY = 0, rowHeight = 0;
                struct Slot {
                    int x, y;
                    const tt::LayeredSprite* sprite;
                };
                std::vector<Slot> layout;
                layout.reserve(frame.sprites.size());
                for(const auto& sprite : frame.sprites) {
                    if(sprite.width <= 0 || sprite.height <= 0 || sprite.width > packSide || sprite.height > packSide)
                        continue;
                    if(penX + sprite.width > packSide) {
                        penX = 0;
                        penY += rowHeight;
                        rowHeight = 0;
                    }
                    if(penY + sprite.height > packSide) break;
                    layout.push_back({ penX, penY, &sprite });
                    penX += sprite.width;
                    rowHeight = std::max(rowHeight, sprite.height);
                }
                const int usedHeight = penY + rowHeight;
                if(usedHeight > 0) {
                    const SDL_Rect dirty{ 0, 0, packSide, usedHeight };
                    void* base = nullptr;
                    int pitch = 0;
                    check(SDL_LockTexture(spriteAtlas, &dirty, &base, &pitch));
                    for(const auto& slot : layout) {
                        const auto& sprite = *slot.sprite;
                        for(int y = 0; y < sprite.height; ++y) {
                            auto* dstRow = static_cast<unsigned char*>(base) + size_t(slot.y + y) * size_t(pitch) +
                                           size_t(slot.x) * 4;
                            std::memcpy(dstRow, sprite.pixels.data() + size_t(y) * size_t(sprite.width),
                                        size_t(sprite.width) * 4);
                        }
                        const double sx = sprite.screenSpace ? sprite.x : sprite.x - frame.cameraX;
                        const double sy = sprite.screenSpace ? sprite.y : sprite.y - frame.cameraY;
                        const SDL_FRect src{ float(slot.x), float(slot.y), float(sprite.width), float(sprite.height) };
                        const SDL_FRect dst{ originX + std::round(float(sx * scaleX)),
                                             originY + std::round(float(sy * scaleY)),
                                             std::round(float(sprite.width * scaleX)),
                                             std::round(float(sprite.height * scaleY)) };
                        packed.push_back({ src, dst, sprite.overForeground });
                    }
                    SDL_UnlockTexture(spriteAtlas);
                }
            }
            auto drawMapLayer = [&](SDL_Texture* layer) {
                if(frame.waveRows.size() == 224) {
                    for(int row = 0; row < 224; ++row) {
                        const float wy = float(frame.cameraY + row);
                        if(wy < 0.0f || wy >= float(frame.mapHeight)) continue;
                        const SDL_FRect src{ 0.0f, wy, float(frame.mapWidth), 1.0f };
                        const float y0 = originY + std::round(float(row) * scaleY);
                        const float y1 = originY + std::round(float(row + 1) * scaleY);
                        const SDL_FRect dst{ originX + std::round(float((frame.waveRows[size_t(row)] - frame.cameraX) *
                                                                        scaleX)),
                                             y0, std::round(float(frame.mapWidth * scaleX)), std::max(1.0f, y1 - y0) };
                        check(SDL_RenderTexture(renderer, layer, &src, &dst));
                    }
                    return;
                }
                // Only submit the visible viewport sub-rect instead of rasterizing the full overworld texture.
                const double visLeft = std::max(0.0, frame.cameraX);
                const double visTop = std::max(0.0, frame.cameraY);
                const double visRight = std::min(double(frame.mapWidth), frame.cameraX + 320.0);
                const double visBottom = std::min(double(frame.mapHeight), frame.cameraY + 224.0);
                if(visRight <= visLeft || visBottom <= visTop) return;
                const int srcX = int(std::floor(visLeft));
                const int srcY = int(std::floor(visTop));
                const int srcW = std::min(frame.mapWidth - srcX, int(std::ceil(visRight)) - srcX);
                const int srcH = std::min(frame.mapHeight - srcY, int(std::ceil(visBottom)) - srcY);
                if(srcW <= 0 || srcH <= 0) return;
                const SDL_FRect src{ float(srcX - mapOriginX), float(srcY - mapOriginY), float(srcW), float(srcH) };
                const SDL_FRect mapDst{ originX + std::round(float((double(srcX) - frame.cameraX) * scaleX)),
                                        originY + std::round(float((double(srcY) - frame.cameraY) * scaleY)),
                                        std::round(float(double(srcW) * scaleX)),
                                        std::round(float(double(srcH) * scaleY)) };
                check(SDL_RenderTexture(renderer, layer, &src, &mapDst));
            };
            drawMapLayer(mapBgTexture);
            for(const auto& item : packed)
                if(!item.overForeground) check(SDL_RenderTexture(renderer, spriteAtlas, &item.src, &item.dst));
            drawMapLayer(mapFgTexture);
            for(const auto& item : packed)
                if(item.overForeground) check(SDL_RenderTexture(renderer, spriteAtlas, &item.src, &item.dst));
            if(frame.uiOverlay.size() == 320u * 224u) {
                if(!uiOverlayTexture) {
                    uiOverlayTexture =
                        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 224);
                    check(uiOverlayTexture != nullptr);
                    check(SDL_SetTextureScaleMode(uiOverlayTexture, SDL_SCALEMODE_NEAREST));
                    check(SDL_SetTextureBlendMode(uiOverlayTexture, SDL_BLENDMODE_BLEND));
                }
                check(SDL_UpdateTexture(uiOverlayTexture, nullptr, frame.uiOverlay.data(), 320 * 4));
                check(SDL_RenderTexture(renderer, uiOverlayTexture, nullptr, &gameRect));
            }
            check(SDL_SetRenderClipRect(renderer, nullptr));
            if(overlayCallback) overlayCallback(renderer, outW, outH);
            check(SDL_FlushRenderer(renderer));
            check(SDL_RenderPresent(renderer));
            return true;
        } catch(const std::runtime_error&) {
            if(attempt || !window) throw;
            recreateRenderer();
        }
    }
    return false;
}
