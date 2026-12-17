#pragma once
#include "tt/render/viewport.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <stb_image.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <memory>
#include <stdexcept>
#include <variant>
#include <vector>

// Images and menu timing come from the declared presentation package.
class TitleScreen {
    static constexpr unsigned menuIdleFrames = 600;
    struct StbiFree {
        void operator()(void* ptr) const {
            if(ptr) stbi_image_free(ptr);
        }
    };
    std::vector<uint32_t> background, start, continuation, notice;
    std::vector<std::vector<uint32_t>> movieFrames;
    std::vector<uint32_t> frameEnds;
    struct Attract {
        unsigned ticks;
    };
    struct Transition {
        unsigned frame, attractTicks;
    };
    struct Menu {
        unsigned idleFrames;
    };
    std::variant<Attract, Transition, Menu> state = Attract{ 0 };
    std::array<unsigned, 8> levels{};
    std::array<unsigned, 7> fadeOut{}, fadeIn{};

    static std::vector<uint32_t> loadRgba(const tt::ResourceBundle& resources, const std::string& name) {
        const auto& bytes = resources.bytes(name);
        if(bytes.size() > size_t(std::numeric_limits<int>::max()))
            throw std::runtime_error("Title image too large: " + name);
        int width = 0, height = 0, channels = 0;
        std::unique_ptr<unsigned char, StbiFree> raw(stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(bytes.data()), int(bytes.size()), &width, &height, &channels, 4));
        if(!raw || width != tt::gameFrame.width || height != tt::gameFrame.height)
            throw std::runtime_error("Cannot load title image: " + name);
        std::vector<uint32_t> pixels(tt::gameFrame.pixels());
        const unsigned char* src = raw.get();
        for(size_t i = 0; i < pixels.size(); ++i) {
            const uint32_t r = src[i * 4 + 0];
            const uint32_t g = src[i * 4 + 1];
            const uint32_t b = src[i * 4 + 2];
            const uint32_t a = src[i * 4 + 3];
            pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
        return pixels;
    }

    void loadAttract(const tt::ResourceBundle& resources, const std::string& name) {
        const auto& bytes = resources.bytes(name);
        if(bytes.size() > size_t(std::numeric_limits<int>::max()))
            throw std::runtime_error("Title animation too large: " + name);
        int width = 0, height = 0, frameCount = 0, channels = 0;
        int* rawDelays = nullptr;
        std::unique_ptr<unsigned char, StbiFree> raw(
            stbi_load_gif_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), int(bytes.size()), &rawDelays,
                                      &width, &height, &frameCount, &channels, 4));
        std::unique_ptr<int, StbiFree> delays(rawDelays);
        if(!raw || !delays || frameCount <= 0 || width != tt::gameFrame.width || height != tt::gameFrame.height)
            throw std::runtime_error("Cannot load title animation: " + name);
        movieFrames.clear();
        movieFrames.reserve(size_t(frameCount));
        frameEnds.clear();
        frameEnds.reserve(size_t(frameCount));
        const size_t pixelCount = tt::gameFrame.pixels();
        uint32_t end = 0;
        for(int f = 0; f < frameCount; ++f) {
            const unsigned char* src = raw.get() + size_t(f) * pixelCount * 4;
            std::vector<uint32_t> frame(pixelCount);
            for(size_t i = 0; i < pixelCount; ++i) {
                const uint32_t r = src[i * 4 + 0];
                const uint32_t g = src[i * 4 + 1];
                const uint32_t b = src[i * 4 + 2];
                frame[i] = (r << 16) | (g << 8) | b;
            }
            movieFrames.push_back(std::move(frame));
            const unsigned centiseconds = delays.get()[f] > 0 ? unsigned(delays.get()[f] / 10) : 0u;
            end += std::max(1u, centiseconds);
            frameEnds.push_back(end);
        }
    }

public:
    unsigned choice = 0;
    bool menuReady() const { return std::holds_alternative<Menu>(state); }
    bool attracting() const { return std::holds_alternative<Attract>(state); }
    bool transitioning() const { return std::holds_alternative<Transition>(state); }
    void activateMenu() {
        if(const auto* attract = std::get_if<Attract>(&state)) state = Transition{ 0, attract->ticks };
    }
    void showMenu(unsigned selection) {
        if(selection > 1) throw std::runtime_error("Invalid title selection");
        choice = selection;
        state = Menu{ 0 };
    }
    void resetAttract() {
        state = Attract{ 0 };
        choice = 0;
    }
    void noteMenuInput() {
        if(auto* menu = std::get_if<Menu>(&state)) menu->idleFrames = 0;
    }
    void advance() {
        if(auto* attract = std::get_if<Attract>(&state))
            ++attract->ticks;
        else if(auto* transition = std::get_if<Transition>(&state)) {
            if(++transition->frame >= fadeIn.back()) state = Menu{ 0 };
        } else if(auto* menu = std::get_if<Menu>(&state)) {
            if(++menu->idleFrames >= menuIdleFrames) resetAttract();
        }
    }
    explicit TitleScreen(const tt::ResourceBundle& resources) {
        const auto& definition = resources.json("opening.json");
        tt::json_checks::fields(definition, { "schema", "images", "channel_levels", "menu_transition" });
        if(tt::json_checks::bounded(definition.at("schema"), 2) != 2)
            throw std::runtime_error("Unsupported title presentation schema");
        const auto ordered = [&](const tt::Json& values, auto& target, unsigned maximum) {
            if(!values.is_array() || values.size() != target.size())
                throw std::runtime_error("Invalid title sequence table");
            for(size_t i = 0; i < target.size(); ++i)
                target[i] = unsigned(tt::json_checks::bounded(values.at(i), maximum));
            if(!std::is_sorted(target.begin(), target.end()) ||
               std::adjacent_find(target.begin(), target.end()) != target.end())
                throw std::runtime_error("Unordered title sequence table");
        };
        ordered(definition.at("channel_levels"), levels, 255);
        if(levels.front() != 0 || levels.back() != 255)
            throw std::runtime_error("Title channel levels need black and white endpoints");
        const auto& transition = definition.at("menu_transition");
        tt::json_checks::fields(transition, { "fade_out_frames", "fade_in_frames" });
        ordered(transition.at("fade_out_frames"), fadeOut, 3600);
        ordered(transition.at("fade_in_frames"), fadeIn, 3600);
        if(!fadeOut.front() || fadeOut.back() >= fadeIn.front())
            throw std::runtime_error("Invalid title black interval");
        const auto& images = definition.at("images");
        tt::json_checks::fields(images, { "background", "start", "continue", "attract", "notice" });
        background = loadRgba(resources, images.at("background"));
        start = loadRgba(resources, images.at("start"));
        continuation = loadRgba(resources, images.at("continue"));
        notice = loadRgba(resources, images.at("notice"));
        loadAttract(resources, images.at("attract"));
    }
    TitleScreen(const TitleScreen&) = delete;
    TitleScreen& operator=(const TitleScreen&) = delete;
    ~TitleScreen() = default;
    std::vector<uint32_t> render() {
        const auto* transition = std::get_if<Transition>(&state);
        if(transition && transition->frame >= fadeOut.back() && transition->frame < fadeIn.front())
            return std::vector<uint32_t>(tt::gameFrame.pixels(), 0);
        std::vector<uint32_t> pixels(tt::gameFrame.pixels(), 0);
        if(menuReady() || (transition && transition->frame >= fadeIn.front())) {
            const auto& overlay = choice ? continuation : start;
            for(size_t i = 0; i < pixels.size(); ++i) {
                uint32_t dst = tt::blendRgb(0u, background[i] & 0xffffffu, background[i] >> 24);
                pixels[i] = tt::blendRgb(dst, overlay[i] & 0xffffffu, overlay[i] >> 24);
            }
        } else {
            const auto ticks = transition ? transition->attractTicks : std::get<Attract>(state).ticks;
            const auto time = uint32_t((uint64_t(ticks) * 100 / 60) % frameEnds.back());
            const unsigned index =
                unsigned(std::upper_bound(frameEnds.begin(), frameEnds.end(), time) - frameEnds.begin());
            pixels = movieFrames[index < movieFrames.size() ? index : movieFrames.size() - 1];
        }
        unsigned noticeOpacity = 255;
        if(transition) {
            const bool entering = transition->frame >= fadeIn.front();
            const auto& times = entering ? fadeIn : fadeOut;
            const unsigned steps =
                unsigned(std::upper_bound(times.begin(), times.end(), transition->frame) - times.begin());
            noticeOpacity = levels[entering ? steps : levels.size() - 1 - steps];
            for(auto& pixel : pixels) {
                uint32_t graded = 0;
                for(unsigned shift : { 0u, 8u, 16u }) {
                    const unsigned channel = (pixel >> shift) & 255;
                    const auto found = std::lower_bound(levels.begin(), levels.end(), channel);
                    if(found == levels.end() || *found != channel)
                        throw std::runtime_error("Undeclared title image channel");
                    const unsigned level = unsigned(found - levels.begin());
                    const auto next = entering ? std::min(level, steps) : (level > steps ? level - steps : 0);
                    graded |= levels[next] << shift;
                }
                pixel = graded;
            }
        }
        for(size_t i = 0; i < pixels.size(); ++i) {
            const unsigned alpha = (notice[i] >> 24) * noticeOpacity / 255;
            if(alpha) pixels[i] = tt::blendRgb(pixels[i], notice[i] & 0xffffffu, alpha);
        }
        return pixels;
    }
};
