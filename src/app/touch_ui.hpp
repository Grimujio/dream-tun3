#pragma once

#include "tt/app/touch_controls.hpp"
#include <SDL3/SDL.h>
#include <stb_image.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// Loads the touch textures and draws them on the final window stage. The
// overlay callback of SdlClientSurface runs after the low resolution frame is
// on screen, so the controls stay sharp at the native resolution.
class TouchUi {
public:
    enum class Image : uint8_t { ButtonA, ButtonB, ButtonC, ButtonN, DirectionPad };
    static constexpr std::array<const char*, 5> fileNames{ "a.png", "b.png", "c.png", "n.png", "dpad.png" };
    static constexpr int maxSide = 1024;
    static constexpr int alphaFloor = 16;

    TouchUi() = default;
    TouchUi(const TouchUi&) = delete;
    TouchUi& operator=(const TouchUi&) = delete;
    ~TouchUi() { release(); }

    static std::string readFile(const std::string& path) {
        SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
        if(!io) throw std::runtime_error("Cannot open " + path + " (" + SDL_GetError() + ")");
        std::string data;
        char chunk[8192];
        for(;;) {
            const size_t read = SDL_ReadIO(io, chunk, sizeof(chunk));
            if(read == 0) break;
            data.append(chunk, read);
        }
        SDL_CloseIO(io);
        if(data.empty()) throw std::runtime_error("Empty file: " + path);
        return data;
    }

    void load(SDL_Renderer* renderer, const std::string& directory) {
        release();
        if(!renderer) throw std::runtime_error("Touch UI needs a renderer");
        for(size_t index = 0; index < fileNames.size(); ++index) {
            const std::string path = directory + "/" + fileNames[index];
            textures_[index] = create(renderer, path, readFile(path));
        }
    }

    void release() {
        for(auto& texture : textures_) {
            if(texture) SDL_DestroyTexture(texture);
            texture = nullptr;
        }
    }

    bool loaded() const {
        return std::all_of(textures_.begin(), textures_.end(), [](SDL_Texture* texture) { return texture != nullptr; });
    }

    void render(SDL_Renderer* renderer, const tt::TouchControls& controls, int outputWidth, int outputHeight) const {
        if(!renderer || !loaded() || outputWidth <= 0 || outputHeight <= 0) return;
        const auto& layout = controls.layout();
        const float scaleX = layout.windowWidth > 0.0f ? float(outputWidth) / layout.windowWidth : 1.0f;
        const float scaleY = layout.windowHeight > 0.0f ? float(outputHeight) / layout.windowHeight : 1.0f;
        const auto draw = [&](Image image, tt::TouchRect bounds, float alpha, const SDL_FRect* source = nullptr) {
            if(alpha <= 0.0f || bounds.w <= 0.0f || bounds.h <= 0.0f) return;
            SDL_Texture* texture = textures_[size_t(image)];
            SDL_SetTextureAlphaModFloat(texture, alpha);
            const SDL_FRect destination{ bounds.x * scaleX, bounds.y * scaleY, bounds.w * scaleX, bounds.h * scaleY };
            SDL_RenderTexture(renderer, texture, source, &destination);
        };
        draw(Image::DirectionPad, layout.directionPad, tt::touchPadIdleAlpha);
        if(controls.directionHighlight() > 0.0f) {
            SDL_Texture* pad = textures_[size_t(Image::DirectionPad)];
            float width = 0.0f, height = 0.0f;
            SDL_GetTextureSize(pad, &width, &height);
            const auto direction = controls.highlightedDirection();
            const auto& arm = tt::touchPadRegions[unsigned(direction)];
            const SDL_FRect source{ arm.x * width, arm.y * height, arm.w * width, arm.h * height };
            SDL_SetTextureColorModFloat(pad, 1.0f, 0.85f, 0.48f);
            draw(Image::DirectionPad, layout.directionRegion(direction), controls.directionHighlight(), &source);
            SDL_SetTextureColorModFloat(pad, 1.0f, 1.0f, 1.0f);
        }
        static constexpr std::array<Image, tt::touchButtonCount> buttons{ Image::ButtonA, Image::ButtonB,
                                                                          Image::ButtonC, Image::ButtonN };
        for(unsigned index = 0; index < tt::touchButtonCount; ++index) {
            const auto button = tt::TouchButton(index);
            const auto center = layout.buttonCenter[index];
            const float radius = layout.buttonRadius[index] * controls.buttonScale(button);
            draw(buttons[index], { center.x - radius, center.y - radius, 2.0f * radius, 2.0f * radius },
                 controls.buttonAlpha(button));
        }
    }

private:
    struct StbiFree {
        void operator()(void* pointer) const {
            if(pointer) stbi_image_free(pointer);
        }
    };
    struct Pixels {
        int width = 0, height = 0;
        std::vector<unsigned char> rgba;
    };

    std::array<SDL_Texture*, fileNames.size()> textures_{};

    // Crops the visible disc, lifts a partly transparent disc to full opacity
    // and limits the side, so any transparent PNG the player drops in works.
    static Pixels prepare(const std::string& path, const std::string& bytes) {
        int width = 0, height = 0, channels = 0;
        std::unique_ptr<unsigned char, StbiFree> raw(stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(bytes.data()), int(bytes.size()), &width, &height, &channels, 4));
        if(!raw || width <= 0 || height <= 0) throw std::runtime_error("Cannot decode touch texture: " + path);
        const unsigned char* source = raw.get();
        int left = width, top = height, right = 0, bottom = 0;
        std::array<size_t, 256> histogram{};
        for(int y = 0; y < height; ++y) {
            for(int x = 0; x < width; ++x) {
                const int alpha = source[(size_t(y) * size_t(width) + size_t(x)) * 4 + 3];
                if(alpha < alphaFloor) continue;
                ++histogram[size_t(alpha)];
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }
        }
        if(right <= left || bottom <= top) throw std::runtime_error("Touch texture has no visible pixel: " + path);
        size_t modeCount = 0;
        int mode = 255;
        for(int value = alphaFloor; value < 256; ++value)
            if(histogram[size_t(value)] >= modeCount) {
                modeCount = histogram[size_t(value)];
                mode = value;
            }
        const float gain = (mode >= 128 && mode < 250) ? 255.0f / float(mode) : 1.0f;
        Pixels cropped;
        cropped.width = right - left;
        cropped.height = bottom - top;
        cropped.rgba.resize(size_t(cropped.width) * size_t(cropped.height) * 4);
        for(int y = 0; y < cropped.height; ++y) {
            const unsigned char* row = source + (size_t(top + y) * size_t(width) + size_t(left)) * 4;
            unsigned char* target = cropped.rgba.data() + size_t(y) * size_t(cropped.width) * 4;
            for(int x = 0; x < cropped.width * 4; x += 4) {
                target[x] = row[x];
                target[x + 1] = row[x + 1];
                target[x + 2] = row[x + 2];
                target[x + 3] = static_cast<unsigned char>(std::min(255.0f, float(row[x + 3]) * gain + 0.5f));
            }
        }
        const int side = std::max(cropped.width, cropped.height);
        if(side <= maxSide) return cropped;
        const float scale = float(maxSide) / float(side);
        Pixels scaled;
        scaled.width = std::max(1, int(float(cropped.width) * scale + 0.5f));
        scaled.height = std::max(1, int(float(cropped.height) * scale + 0.5f));
        scaled.rgba.assign(size_t(scaled.width) * size_t(scaled.height) * 4, 0);
        for(int y = 0; y < scaled.height; ++y) {
            const int y0 = int(int64_t(y) * cropped.height / scaled.height);
            const int y1 =
                std::min(cropped.height, std::max(y0 + 1, int(int64_t(y + 1) * cropped.height / scaled.height)));
            for(int x = 0; x < scaled.width; ++x) {
                const int x0 = int(int64_t(x) * cropped.width / scaled.width);
                const int x1 =
                    std::min(cropped.width, std::max(x0 + 1, int(int64_t(x + 1) * cropped.width / scaled.width)));
                unsigned red = 0, green = 0, blue = 0, alpha = 0;
                for(int sourceY = y0; sourceY < y1; ++sourceY)
                    for(int sourceX = x0; sourceX < x1; ++sourceX) {
                        const unsigned char* pixel =
                            cropped.rgba.data() + (size_t(sourceY) * size_t(cropped.width) + size_t(sourceX)) * 4;
                        red += unsigned(pixel[0]) * unsigned(pixel[3]);
                        green += unsigned(pixel[1]) * unsigned(pixel[3]);
                        blue += unsigned(pixel[2]) * unsigned(pixel[3]);
                        alpha += unsigned(pixel[3]);
                    }
                const unsigned count = unsigned((y1 - y0) * (x1 - x0));
                unsigned char* target = scaled.rgba.data() + (size_t(y) * size_t(scaled.width) + size_t(x)) * 4;
                target[3] = static_cast<unsigned char>(std::min(255u, alpha / count));
                if(alpha == 0) continue;
                target[0] = static_cast<unsigned char>(std::min(255u, red / alpha));
                target[1] = static_cast<unsigned char>(std::min(255u, green / alpha));
                target[2] = static_cast<unsigned char>(std::min(255u, blue / alpha));
            }
        }
        return scaled;
    }

    static SDL_Texture* create(SDL_Renderer* renderer, const std::string& path, const std::string& bytes) {
        const Pixels pixels = prepare(path, bytes);
        SDL_Surface* surface = SDL_CreateSurface(pixels.width, pixels.height, SDL_PIXELFORMAT_RGBA32);
        if(!surface) throw std::runtime_error(std::string("Touch texture surface failed: ") + SDL_GetError());
        for(int y = 0; y < pixels.height; ++y)
            std::memcpy(static_cast<unsigned char*>(surface->pixels) + size_t(y) * size_t(surface->pitch),
                        pixels.rgba.data() + size_t(y) * size_t(pixels.width) * 4, size_t(pixels.width) * 4);
        SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
        if(!texture) throw std::runtime_error(std::string("Touch texture upload failed: ") + SDL_GetError());
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        return texture;
    }
};
