#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include "sdl_client_surface.hpp"
#include <algorithm>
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
    texture = nullptr;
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
    if(hidden) flags |= SDL_WINDOW_HIDDEN;
    window = SDL_CreateWindow(title, width, height, flags);
    if(!window) {
        const std::string error = SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(error);
    }
    if(minWidth > 0 && minHeight > 0) SDL_SetWindowMinimumSize(window, minWidth, minHeight);
    recreateRenderer();
}
HWND SdlClientSurface::nativeHandle() const {
    if(!window) return nullptr;
    return static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}
void SdlClientSurface::recreateRenderer() {
    dropTexture();
    if(renderer) {
        auto* previous = renderer;
        renderer = nullptr;
        SDL_DestroyRenderer(previous);
    }
    renderer = SDL_CreateRenderer(window, nullptr);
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
