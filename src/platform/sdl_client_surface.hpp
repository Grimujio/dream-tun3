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
    float subpixelX = 0.0f, subpixelY = 0.0f;
    int cropHeight = 0;
    SDL_Rect destination(int w, int h) const;
    bool mapInput(int& x, int& y, int w, int h) const;
};

class SdlClientSurface {
public:
    SdlClientSurface() = default;
    ~SdlClientSurface() { reset(); }
    SdlClientSurface(const SdlClientSurface&) = delete;
    SdlClientSurface& operator=(const SdlClientSurface&) = delete;
    void attach(HWND handle);
    void attach(SDL_Renderer* target);
    void reset();
    bool present(const std::vector<uint32_t>& pixels, FrameViewport view);
    bool vsync() const { return vsyncEnabled; }

private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int tw = 0, th = 0;
    std::vector<int> columns, rows;
    int columnSource = 0, rowSource = 0;
    bool vsyncEnabled = false;
    bool recover();
    void recreateRenderer();
    void dropTexture();
    void upload(const std::vector<uint32_t>& pixels, FrameViewport view, SDL_Rect output);
};
