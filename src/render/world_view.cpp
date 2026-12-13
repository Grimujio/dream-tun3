#include "tt/render/world_view.hpp"
#include "tt/render/pixel_ops.hpp"
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace tt {
namespace {
std::string hex(unsigned id) {
    std::ostringstream out;
    out << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << id;
    return out.str();
}
void blitActorSprites(std::vector<uint32_t>& pixels, const Scene& scene, const std::vector<LayeredSprite>& sprites,
                      const WorldViewOptions& options) {
    const auto viewport = options.viewport;
    for(const auto& sprite : sprites) {
        const int left = int(sprite.x) - options.cameraX;
        const int top = int(sprite.y) - options.cameraY;
        for(int y = 0; y < sprite.height; ++y) {
            const int py = top + y;
            if(py < 0 || py >= viewport.height) continue;
            for(int x = 0; x < sprite.width; ++x) {
                const int px = left + x;
                if(px < 0 || px >= viewport.width) continue;
                const uint32_t argb = sprite.pixels[size_t(y) * size_t(sprite.width) + size_t(x)];
                const unsigned alpha = argb >> 24;
                if(!alpha) continue;
                int wx = px + options.cameraX, wy = py + options.cameraY;
                if(options.wave) wx -= options.wave[py];
                if(!sprite.overForeground && scene.hasForegroundPixel(wx, wy)) continue;
                auto& target = pixels[viewport.offset(px, py)];
                target = blendRgb(target, argb & 0xffffffu, alpha);
            }
        }
    }
}
}
WorldView::WorldView(const Content& content)
    : resources(content.characterResources()), worldAssets(resources->worldAssets()) {}
Palette WorldView::palette(const Scene& scene) { return scene.body().palette; }
std::vector<uint32_t> WorldView::render(const Scene& source,const SceneActors& actors,const WorldViewOptions& options) const{
    std::vector<uint32_t> pixels;
    renderInto(pixels, source, actors, options);
    return pixels;
}
void WorldView::renderInto(std::vector<uint32_t>& out, const Scene& source, const SceneActors& actors,
                           const WorldViewOptions& options) const {
    renderBackgroundInto(out, source, options);
    drawActors(out, source, actors, options);
}
std::vector<uint32_t> WorldView::renderBackground(const Scene& source,const WorldViewOptions& options) const{
    std::vector<uint32_t> pixels;
    renderBackgroundInto(pixels, source, options);
    return pixels;
}
void WorldView::renderBackgroundInto(std::vector<uint32_t>& out, const Scene& source,
                                     const WorldViewOptions& options) const {
    options.validate();
    source.renderInto(out, options.cameraX, options.cameraY, options.viewport.width, options.viewport.height,
                      &options.palette, options.wave);
}
void WorldView::drawActors(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActors& actors,
                           const WorldViewOptions& options) const {
    options.validate();
    if(pixels.size() != options.viewport.pixels()) throw std::runtime_error("Invalid world composition surface");
    std::vector<LayeredSprite> sprites;
    const std::unordered_map<std::string, std::array<int, 2>> none;
    collectActorSprites(sprites, actors, nullptr, options, none, 1.0);
    blitActorSprites(pixels, scene, sprites, options);
}
void WorldView::drawActors(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActors& actors,
                           const std::vector<uint8_t>& mask, const WorldViewOptions& options) const {
    options.validate();
    if(pixels.size() != options.viewport.pixels()) throw std::runtime_error("Invalid world composition surface");
    std::vector<LayeredSprite> sprites;
    const std::unordered_map<std::string, std::array<int, 2>> none;
    collectActorSprites(sprites, actors, &mask, options, none, 1.0);
    blitActorSprites(pixels, scene, sprites, options);
}
const SpriteBank& WorldView::actorBank(const SceneActor& actor) const {
    const bool character = actor.reference.kind == SceneActorKind::Character;
    auto& banks = character ? characterBanks : npcBanks;
    const auto cached = banks.find(actor.reference.id);
    if(cached != banks.end()) return *cached->second;
    std::string file;
    if(character) {
        const auto found = worldAssets->characterFiles.find(actor.reference.id);
        if(found == worldAssets->characterFiles.end())
            throw std::runtime_error("Missing world character presentation: " + actor.name);
        file = found->second;
    } else {
        file = "npcs/" + hex(actor.reference.id) + "/world.json";
    }
    auto images = characterImages.find(file);
    if(images == characterImages.end()) images = characterImages.emplace(file, SpriteBank(*resources, file)).first;
    banks.emplace(actor.reference.id, &images->second);
    return images->second;
}
void WorldView::collectActorSprites(std::vector<LayeredSprite>& out, const SceneActors& actors,
                                    const std::vector<uint8_t>* mask, const WorldViewOptions& options,
                                    const std::unordered_map<std::string, std::array<int, 2>>& previousPositions,
                                    double renderAlpha) const {
    const auto& declared = actors.snapshot().actors;
    if(mask && mask->size() != declared.size()) throw std::runtime_error("Invalid actor presentation mask");
    const bool interpolate = renderAlpha >= 0.0 && renderAlpha < 1.0 && !previousPositions.empty();
    for(size_t index = declared.size(); index-- > 0;) {
        if(mask && !(*mask)[index]) continue;
        const auto& actor = declared[index];
        if(actor.visibility == SceneActorVisibility::Hidden ||
           (actor.visibility == SceneActorVisibility::Blink && !(options.frame & 1)))
            continue;
        const bool character = actor.reference.kind == SceneActorKind::Character;
        const auto& position = actor.position;
        double actorX = double(position.x), actorY = double(position.y);
        if(interpolate) {
            const auto found = previousPositions.find(actor.name);
            if(found != previousPositions.end()) {
                const int dx = position.x - found->second[0], dy = position.y - found->second[1];
                if(std::abs(dx) <= 8 && std::abs(dy) <= 8) {
                    actorX = found->second[0] + dx * renderAlpha;
                    actorY = found->second[1] + dy * renderAlpha;
                }
            }
        }
        const auto custom =
            character ? worldAssets->characterMotion.find(actor.reference.id) : worldAssets->characterMotion.end();
        const auto& motion = custom == worldAssets->characterMotion.end() ? worldAssets->defaultMotion : custom->second;
        const auto& walk = motion.walk.at(facingIndex(position.facing));
        const auto phase = position.gaitPhase.value_or(position.frame);
        const auto& frame = position.jump ? motion.jump : walk[phase % walk.size()];
        const auto& images = actorBank(actor);
        const NpcLayoutPose* layout = nullptr;
        if(!character) {
            const auto profile = actor.layout.empty() ? worldAssets->defaultNpcProfile : actor.layout;
            const auto profiles = worldAssets->npcProfiles.find(profile);
            if(profiles == worldAssets->npcProfiles.end())
                throw std::runtime_error("Unknown NPC layout profile: " + profile);
            layout = &profiles->second.at(std::stoul(frame));
        }
        const auto colors = SpriteColors::local(options.palette, layout ? layout->palette * 16 : 0,
                                                layout ? Palette::rowSize : Palette::standardSize);
        for(const auto& part : images.frame(frame).parts) {
            const unsigned width = part.width, height = part.height;
            if(!width || !height) continue;
            LayeredSprite sprite;
            sprite.x = actorX + double(part.x + (layout ? layout->x : 0));
            sprite.y = actorY + double(part.y + (layout ? layout->y : 0));
            sprite.width = int(width);
            sprite.height = int(height);
            sprite.overForeground = layout ? layout->priority : part.priority;
            sprite.pixels.resize(size_t(width) * size_t(height), 0u);
            bool anyVisible = false;
            for(unsigned y = 0; y < height; ++y) {
                for(unsigned x = 0; x < width; ++x) {
                    const unsigned sx = layout && layout->flipX ? width - 1 - x : x;
                    const unsigned sy = layout && layout->flipY ? height - 1 - y : y;
                    const unsigned alpha = images.rgba(part, sx, sy) >> 24;
                    if(!alpha) continue;
                    anyVisible = true;
                    const uint32_t rgb =
                        images.color(part, sx, sy, colors, character ? options.characterPaletteShift : 0) & 0xffffffu;
                    sprite.pixels[size_t(y) * width + x] = (uint32_t(alpha) << 24) | rgb;
                }
            }
            if(anyVisible) out.push_back(std::move(sprite));
        }
    }
}
}
