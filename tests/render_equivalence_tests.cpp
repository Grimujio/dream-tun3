#include "../src/platform/sdl_client_surface.hpp"
#include "fixtures/render/battle.hpp"
#include "fixtures/render/menu.hpp"
#include "fixtures/render/world.hpp"
#include <chrono>
#include <fcntl.h>
#include <io.h>
#include <iostream>
#include <set>
#include <psapi.h>

namespace {
void writeFrame(const std::string& name, const std::string& state, int width, int height, const uint32_t* pixels) {
    std::cout << tt::Json::array({ name, state, width, height }).dump() << '\n';
    std::cout.write(reinterpret_cast<const char*>(pixels), width * height * 4);
    if(!std::cout) throw std::runtime_error("Cannot stream frame");
}
void windowFrame(const std::string& name, const std::vector<uint32_t>& pixels, int source, int w, int h) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> target(
        SDL_CreateSurface(w, h, SDL_PIXELFORMAT_XRGB8888), SDL_DestroySurface);
    if(!target) throw std::runtime_error(SDL_GetError());
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(target.get()),
                                                                           SDL_DestroyRenderer);
    if(!renderer) throw std::runtime_error(SDL_GetError());
    SdlClientSurface surface;
    surface.attach(renderer.get());
    auto draw = [&]() {
        if(!surface.present(pixels, { 320, 224, 320, source, false })) throw std::runtime_error("No SDL output");
    };
    draw();
    if(name == "sampling") {
        auto start = std::chrono::steady_clock::now();
        for(int i = 0; i < 100; ++i) draw();
        std::cerr << w << "x" << h << " us/present "
                  << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 100
                  << '\n';
    }
    if(target->pitch != w * 4) throw std::runtime_error("Unexpected target pitch");
    writeFrame("window-" + name, std::to_string(source), w, h, static_cast<uint32_t*>(target->pixels));
}
}
int main(int argc, char** argv) {
    try {
        if(argc != 2) throw std::runtime_error("Expected content directory");
        _setmode(_fileno(stdout), _O_BINARY);
        std::ios::sync_with_stdio(false);
        tt::Content content(tt::fs::u8path(argv[1]));
        std::set<std::string> sampled;
        auto emit = [&](const std::string& name, const std::vector<uint32_t>& pixels, const std::string& state) {
            if(pixels.size() != 320 * 224) throw std::runtime_error("Invalid native frame: " + name);
            writeFrame(name, state, 320, 224, pixels.data());
            if(sampled.count(name) ||
               std::all_of(pixels.begin(), pixels.end(), [&](auto p) { return p == pixels.front(); }))
                return;
            sampled.insert(name);
            const int source = name.rfind("menu-", 0) == 0 ? 256 : 320;
            windowFrame(name, pixels, source, source * 2, 448);
            windowFrame(name, pixels, source, 641, 479);
        };
        render_capture::world(content, emit);
        render_capture::battle(content, emit);
        render_capture::menu(content, emit);
        std::vector<uint32_t> pattern(320 * 224);
        for(unsigned i = 0; i < pattern.size(); ++i) pattern[i] = i;
        for(auto size : { std::pair{ 1280, 896 }, std::pair{ 1305, 881 }, std::pair{ 200, 100 } }) {
            windowFrame("sampling", pattern, 320, size.first, size.second);
            windowFrame("menu-sampling", pattern, 256, size.first, size.second);
        }
        PROCESS_MEMORY_COUNTERS usage{};
        if(GetProcessMemoryInfo(GetCurrentProcess(), &usage, sizeof usage))
            std::cerr << "peak KiB " << usage.PeakWorkingSetSize / 1024 << '\n';
    } catch(const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
