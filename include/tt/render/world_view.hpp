#pragma once
#include "tt/render/scene.hpp"
#include "tt/render/viewport.hpp"
#include "tt/render/world_layered_frame.hpp"
#include "tt/scene/actors.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/core/palette.hpp"
#include <array>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>

namespace tt {
struct WorldViewOptions {
    int cameraX=0,cameraY=0;
    unsigned frame=0;
    int characterPaletteShift=0;
    Palette palette{};
    FrameSize viewport = gameFrame;
    // Borrow displacement rows for the duration of one composition.
    const int16_t* wave = nullptr;
    size_t waveRows = 0;
    void validate() const {
        if(viewport.width <= 0 || viewport.height <= 0 || (wave && waveRows < size_t(viewport.height)))
            throw std::invalid_argument("Invalid world viewport or displacement row count");
    }
};
// Map and scene-instance rendering. Does not own gameplay state or recruit actors.
class WorldView {
public:
    explicit WorldView(const Content& content);
    std::vector<uint32_t> render(const Scene& scene,const SceneActors& actors,const WorldViewOptions& options) const;
    void renderInto(std::vector<uint32_t>& out, const Scene& scene, const SceneActors& actors,
                    const WorldViewOptions& options) const;
    std::vector<uint32_t> renderBackground(const Scene& scene,const WorldViewOptions& options) const;
    void renderBackgroundInto(std::vector<uint32_t>& out, const Scene& scene, const WorldViewOptions& options) const;
    void drawActors(std::vector<uint32_t>& pixels,const Scene& scene,const SceneActors& actors,const WorldViewOptions& options,
                    std::vector<int>* actorDepth=nullptr) const;
    // Draw only the actors flagged in the presentation mask.
    void drawActors(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActors& actors,
                    const std::vector<uint8_t>& mask, const WorldViewOptions& options,
                    std::vector<int>* actorDepth = nullptr) const;
    // Emit independent world-space ARGB8888 sprites for native-resolution layered rendering.
    void collectActorSprites(std::vector<LayeredSprite>& out, const SceneActors& actors,
                             const std::vector<uint8_t>* mask, const WorldViewOptions& options,
                             const std::unordered_map<std::string, std::array<int, 2>>& previousPositions,
                             double renderAlpha) const;
    static Palette palette(const Scene& scene);

private:
    std::shared_ptr<const CharacterResources> resources;
    std::shared_ptr<const CharacterWorldAssets> worldAssets;
    // Loaded on demand while drawing; the view itself stays read-only.
    mutable std::map<std::string,SpriteBank> characterImages;
    mutable std::unordered_map<unsigned, const SpriteBank*> characterBanks, npcBanks;

    void drawActorList(std::vector<uint32_t>& pixels, const Scene& scene, const SceneActorSnapshot& snapshot,
                       const std::vector<uint8_t>* mask, const WorldViewOptions& options,
                       std::vector<int>* actorDepth) const;
    const SpriteBank& actorBank(const SceneActor& actor) const;
};
}
