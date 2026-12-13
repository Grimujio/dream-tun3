#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#include <cstdint>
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
    bool vsync() const { return vsyncEnabled; }
    SDL_Window* sdlWindow() const { return window; }
    SDL_Renderer* sdlRenderer() const { return renderer; }
    HWND nativeHandle() const;

private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int tw = 0, th = 0;
    std::vector<int> columns, rows;
    int columnSource = 0, rowSource = 0;
    bool vsyncEnabled = false;
    void recreateRenderer();
    void dropTexture();
    void upload(const std::vector<uint32_t>& pixels, FrameViewport view, SDL_Rect output);
};
