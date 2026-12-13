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
    const int viewHeight = cropHeight > 0 ? cropHeight : height;
    if(w <= 0 || h <= 0 || cropWidth <= 0 || cropWidth > width || viewHeight <= 0 || viewHeight > height ||
       stride < width)
        return {};
    if(!fit) return { 0, 0, w, h };
    const auto dw = int(std::min<int64_t>(w, int64_t(h) * cropWidth / viewHeight));
    const auto dh = int(std::min<int64_t>(h, int64_t(w) * viewHeight / cropWidth));
    return { (w - dw) / 2, (h - dh) / 2, dw, dh };
}
bool FrameViewport::mapInput(int& x, int& y, int w, int h) const {
    const auto r = destination(w, h);
    if(x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return false;
    const int viewHeight = cropHeight > 0 ? cropHeight : height;
    x = (width - cropWidth) / 2 + int(int64_t(x - r.x) * cropWidth / r.w);
    y = int(int64_t(y - r.y) * viewHeight / r.h);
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
void SdlClientSurface::attach(HWND handle) {
    reset();
    SDL_SetMainReady();
    check(SDL_SetHintWithPriority(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0", SDL_HINT_OVERRIDE));
    check(SDL_InitSubSystem(SDL_INIT_VIDEO));
    const auto props = SDL_CreateProperties();
    if(props && SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, handle))
        window = SDL_CreateWindowWithProperties(props);
    if(props) SDL_DestroyProperties(props);
    if(!window) {
        const std::string error = SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(error);
    }
    recreateRenderer();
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

bool SdlClientSurface::recover() {
    if(!window) return false;
    // WM_PAINT already runs inside the game's message loop. Pumping here could
    // dispatch a nested paint or consume WM_QUIT before the outer loop sees it.
    SDL_Event events[32];
    bool lost = false, resetNeeded = false;
    for(;;) {
        const int count = SDL_PeepEvents(events, 32, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
        check(count >= 0);
        for(int i = 0; i < count; ++i) {
            lost |= events[i].type == SDL_EVENT_RENDER_DEVICE_LOST;
            resetNeeded |= events[i].type == SDL_EVENT_RENDER_DEVICE_RESET;
        }
        if(count < 32) break;
    }
    if(lost)
        recreateRenderer();
    else if(resetNeeded)
        dropTexture();
    return lost || resetNeeded;
}

void SdlClientSurface::upload(const std::vector<uint32_t>& pixels, FrameViewport view, SDL_Rect output) {
    const bool subpixel = view.subpixelX > 0.0f || view.subpixelY > 0.0f;
    const int left = subpixel ? 0 : (view.width - view.cropWidth) / 2;
    // Sub-pixel scrolling uploads the overscanned source directly and lets the GPU
    // sample the fractional viewport smoothly at native output resolution.
    const int w = subpixel ? view.width : (output.w % view.cropWidth ? output.w : view.cropWidth);
    const int h = subpixel ? view.height : (output.h % view.height ? output.h : view.height);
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
    if(subpixel || (w == view.cropWidth && h == view.height)) {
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
    recover();
    for(int attempt = 0; attempt < 2; ++attempt) {
        try {
            int width = 0, height = 0;
            check(SDL_GetRenderOutputSize(renderer, &width, &height));
            const auto output = view.destination(width, height);
            if(!output.w || !output.h) return false;
            upload(pixels, view, output);
            const SDL_FRect dst{ float(output.x), float(output.y), float(output.w), float(output.h) };
            const bool subpixel = view.subpixelX > 0.0f || view.subpixelY > 0.0f;
            const int viewHeight = view.cropHeight > 0 ? view.cropHeight : view.height;
            const SDL_FRect src{ view.subpixelX, view.subpixelY, float(view.cropWidth), float(viewHeight) };
            check(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));
            check(SDL_RenderClear(renderer));
            check(SDL_RenderTexture(renderer, texture, subpixel ? &src : nullptr, &dst));
            check(SDL_FlushRenderer(renderer));
            check(SDL_RenderPresent(renderer));
        } catch(const std::runtime_error&) {
            if(attempt || !window) throw;
            // A failed upload can precede the driver's first reset event.
            if(!recover()) recreateRenderer();
            continue;
        }
        if(!recover()) return true;
    }
    return false;
}
