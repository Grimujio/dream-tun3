#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <SDL3/SDL.h>
#include "tt/render/world_layered_frame.hpp"
#include <cstdint>
#include <functional>
#include <vector>

struct FrameViewport {
    int width, height, stride, cropWidth;
    bool fit;
    SDL_Rect destination(int w, int h) const;
    bool mapInput(int& x, int& y, int w, int h) const;
};

class SdlClientSurface {
public:
    SdlClientSurface() = default;
    ~SdlClientSurface() { reset(); }
    SdlClientSurface(const SdlClientSurface&) = delete;
    SdlClientSurface& operator=(const SdlClientSurface&) = delete;
    void createWindow(const char* title, int width, int height, int minWidth, int minHeight, bool hidden = false);
    void attach(SDL_Renderer* target);
    void reset();
    void handleEvent(const SDL_Event& event);
    bool present(const std::vector<uint32_t>& pixels, FrameViewport view);
    // fit=false stretches the 320x224 frame over the whole output; fit=true
    // keeps its aspect ratio, centres it and leaves black bars.
    bool presentLayered(const tt::WorldLayeredFrame& frame, bool fit = false);
    void setOverlayCallback(std::function<void(SDL_Renderer*, int, int)> callback) {
        overlayCallback = std::move(callback);
    }
    bool vsync() const { return vsyncEnabled; }
    SDL_Window* sdlWindow() const { return window; }
    SDL_Renderer* sdlRenderer() const { return renderer; }
#ifdef _WIN32
    HWND nativeHandle() const;
#endif

private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Texture* mapBgTexture = nullptr;
    SDL_Texture* mapFgTexture = nullptr;
    SDL_Texture* spriteAtlas = nullptr;
    SDL_Texture* uiOverlayTexture = nullptr;
    const void* cachedSceneKey = nullptr;
    tt::Palette cachedMapPalette{};
    int mapOriginX = 0, mapOriginY = 0;
    int mapTexW = 0, mapTexH = 0;
    int atlasW = 0, atlasH = 0;
    std::vector<uint32_t> mapBgPixels, mapFgPixels;
    int tw = 0, th = 0;
    std::vector<int> columns, rows;
    int columnSource = 0, rowSource = 0;
    bool vsyncEnabled = false;
    std::function<void(SDL_Renderer*, int, int)> overlayCallback;
    void recreateRenderer();
    void dropTexture();
    void ensureMapTextures(const tt::WorldLayeredFrame& frame);
    void upload(const std::vector<uint32_t>& pixels, FrameViewport view, SDL_Rect output);
};
