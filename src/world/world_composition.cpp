#include "tt/render/viewport.hpp"
#include "tt/world/session.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
namespace tt {
namespace {
std::vector<uint32_t> rasterizeLayeredFrame(const Scene& scene, const WorldLayeredFrame& frame) {
    const auto viewport = gameFrame;
    if(frame.flash) return std::vector<uint32_t>(viewport.pixels(), 0xffffffu);
    const int camX = int(std::lround(frame.cameraX));
    const int camY = int(std::lround(frame.cameraY));
    const int16_t* wave = frame.waveRows.empty() ? nullptr : frame.waveRows.data();
    std::vector<uint32_t> pixels;
    scene.renderInto(pixels, camX, camY, viewport.width, viewport.height, &frame.palette, wave);
    auto priority = [&](int x, int y) {
        int wx = x + camX, wy = y + camY;
        if(wave && y >= 0 && y < viewport.height) wx -= wave[size_t(y)];
        return scene.hasForegroundPixel(wx, wy);
    };
    for(const auto& sprite : frame.sprites) {
        const int left = sprite.screenSpace ? int(std::lround(sprite.x)) : int(std::lround(sprite.x)) - camX;
        const int top = sprite.screenSpace ? int(std::lround(sprite.y)) : int(std::lround(sprite.y)) - camY;
        for(int y = 0; y < sprite.height; ++y) {
            const int py = top + y;
            if(py < 0 || py >= viewport.height) continue;
            for(int x = 0; x < sprite.width; ++x) {
                const int px = left + x;
                if(px < 0 || px >= viewport.width) continue;
                const uint32_t argb = sprite.pixels[size_t(y) * size_t(sprite.width) + size_t(x)];
                const unsigned alpha = argb >> 24;
                if(!alpha) continue;
                if(!sprite.overForeground && priority(px, py)) continue;
                auto& target = pixels[viewport.offset(px, py)];
                target = blendRgb(target, argb & 0xffffffu, alpha);
            }
        }
    }
    if(frame.uiOverlay.size() == pixels.size()) {
        for(size_t i = 0; i < pixels.size(); ++i) {
            const uint32_t argb = frame.uiOverlay[i];
            if(argb >> 24) pixels[i] = argb & 0xffffffu;
        }
    }
    return pixels;
}
} // namespace

std::vector<uint32_t> WorldSession::render(bool windowDetail, double renderAlpha) {
    if(viewingWorldMap()) return worldMapPixels;
    if(flow == Flow::Defeat) return std::vector<uint32_t>(tt::gameFrame.pixels(), 0);
    if(flow == Flow::Credits || flow == Flow::Ending) return credits.render();
    if(flow == Flow::Narration) return narration.render(content);
    if(interactions.current().kind == WorldInteractionKind::Menu) return interfaceView.menu(menuPresentation());
    if(interactions.current().kind == WorldInteractionKind::Shop) return interfaceView.shop(shopPresentation());
    if(battling()) {
        const auto& battle = combat.runtime();
        auto frame = battle.view.render(battle.state, windowDetail);
        return interfaceView.battle(buildBattleHud(battle, battleInput.state()), frame);
    }
    WorldLayeredFrame layered;
    buildLayeredFrame(layered, renderAlpha);
    return rasterizeLayeredFrame(scene, layered);
}

bool WorldSession::buildLayeredFrame(WorldLayeredFrame& out, double renderAlpha) const {
    if(viewingWorldMap() || flow == Flow::Defeat || flow == Flow::Credits || flow == Flow::Ending ||
       flow == Flow::Narration || battling() || interactions.current().kind == WorldInteractionKind::Menu ||
       interactions.current().kind == WorldInteractionKind::Shop)
        return false;
    out.sceneKey = &scene.body();
    out.mapWidth = scene.width * 32;
    out.mapHeight = scene.height * 32;
    out.palette = livePalette;
    out.sprites.clear();
    out.waveRows.clear();
    out.uiOverlay.clear();
    out.flash = effects.flashEffect().visible();
    if(out.flash) {
        out.cameraX = double(camera.x());
        out.cameraY = double(camera.y());
        out.renderMapLayers = nullptr;
        out.renderMapRegion = nullptr;
        return true;
    }
    const bool interpolate = renderAlpha >= 0.0 && renderAlpha < 1.0 && !previousActorPositions.empty();
    double exactCamX = double(camera.x()), exactCamY = double(camera.y());
    if(interpolate && std::abs(camera.x() - previousCameraX) <= 8 && std::abs(camera.y() - previousCameraY) <= 8) {
        exactCamX = previousCameraX + (camera.x() - previousCameraX) * renderAlpha;
        exactCamY = previousCameraY + (camera.y() - previousCameraY) * renderAlpha;
    }
    out.cameraX = exactCamX;
    out.cameraY = exactCamY;
    if(effects.wave().active()) {
        const auto waveLines = effects.wave().displacements(field.waveQuarter());
        // The layered presenter shifts exactly one screen row per entry.
        out.waveRows.assign(waveLines.begin(), waveLines.begin() + gameFrame.height);
    }
    out.renderMapLayers = [this](std::vector<uint32_t>& bg, std::vector<uint32_t>& fg) {
        scene.renderLayers(bg, fg, &livePalette);
    };
    out.renderMapRegion = [this](std::vector<uint32_t>& bg, std::vector<uint32_t>& fg, int x, int y, int w, int h) {
        scene.renderLayerRegion(bg, fg, x, y, w, h, &livePalette);
    };
    const auto colors = SpriteColors::sheet(livePalette, Palette::standardSize);
    auto emitPart = [&](const SpriteBank& images, const SpritePart& part, double originX, double originY,
                        bool screenSpace, bool overForeground) {
        const unsigned width = part.width, height = part.height;
        if(!width || !height) return;
        const double left = originX + double(part.x), top = originY + double(part.y);
        const double screenLeft = screenSpace ? left : left - exactCamX;
        const double screenTop = screenSpace ? top : top - exactCamY;
        if(screenLeft >= gameFrame.width || screenTop >= gameFrame.height || screenLeft + double(width) <= 0.0 ||
           screenTop + double(height) <= 0.0)
            return;
        LayeredSprite sprite;
        sprite.x = left;
        sprite.y = top;
        sprite.width = int(width);
        sprite.height = int(height);
        sprite.overForeground = overForeground;
        sprite.screenSpace = screenSpace;
        sprite.pixels.resize(size_t(width) * size_t(height), 0u);
        bool anyVisible = false;
        for(unsigned y = 0; y < height; ++y) {
            for(unsigned x = 0; x < width; ++x) {
                const unsigned alpha = images.rgba(part, x, y) >> 24;
                if(!alpha) continue;
                anyVisible = true;
                const uint32_t rgb = images.color(part, x, y, colors) & 0xffffffu;
                sprite.pixels[size_t(y) * width + x] = (uint32_t(alpha) << 24) | rgb;
            }
        }
        if(anyVisible) out.sprites.push_back(std::move(sprite));
    };
    auto emitImage = [&](const SpriteBank& images, const std::vector<SpritePart>& parts, double originX, double originY,
                         bool screenSpace) {
        for(auto part = parts.rbegin(); part != parts.rend(); ++part)
            emitPart(images, *part, originX, originY, screenSpace, part->priority);
    };
    if(overlay)
        emitImage(*overlayImages, overlayImages->frame(overlay->image()).parts, double(overlay->x()),
                  double(overlay->y()), false);
    const int baseCamX = camera.x(), baseCamY = camera.y();
    auto emitWorldScenery = [&](const std::array<int, 3>& command) {
        emitImage(decorations.images(), decorations.parts(mapId, unsigned(command[2])), double(command[0] + baseCamX),
                  double(command[1] + baseCamY), false);
    };
    const auto fixed = decorations.commands(mapId, baseCamX, baseCamY, visibleSceneObjects);
    for(auto command = fixed.rbegin(); command != fixed.rend(); ++command) emitWorldScenery(*command);
    const auto buildingScenery = buildings.sceneryCommands(mapId, visualId, baseCamX, baseCamY);
    for(auto command = buildingScenery.rbegin(); command != buildingScenery.rend(); ++command)
        emitWorldScenery(*command);
    const auto screen = decorations.screenCommands(uint16_t(frame), screenOverlay);
    for(auto command = screen.rbegin(); command != screen.rend(); ++command)
        emitImage(decorations.images(), decorations.parts(mapId, unsigned((*command)[2])), double((*command)[0]),
                  double((*command)[1]), true);
    const auto sequence = effects.sequence().commands(decorations.sequenceFrames().first);
    for(auto command = sequence.rbegin(); command != sequence.rend(); ++command)
        emitImage(decorations.images(), decorations.parts(mapId, unsigned((*command)[2])), double((*command)[0]),
                  double((*command)[1]), true);
    const auto treasures = inventory.worldTreasures(mapId);
    auto emitTreasure = [&](const auto& treasure) {
        const auto& container = *treasureImages;
        for(const auto& part : container.frame(treasure.collected ? "open" : "closed").parts)
            emitPart(container, part, double(treasure.position->first), double(treasure.position->second), false,
                     false);
    };
    for(const auto& treasure : treasures) {
        if(!treasure.position) continue;
        emitTreasure(treasure);
    }
    WorldViewOptions options;
    options.cameraX = baseCamX;
    options.cameraY = baseCamY;
    options.frame = frame;
    options.characterPaletteShift = effects.paletteShift();
    options.palette = livePalette;
    const auto& mask = presentationMask();
    view.collectActorSprites(out.sprites, instances, &mask, options, previousActorPositions, renderAlpha);
    const auto fieldCommands = field.drawCommands(baseCamX, baseCamY);
    for(auto it = fieldCommands.rbegin(); it != fieldCommands.rend(); ++it)
        emitImage(field.images(), field.parts(unsigned((*it)[3]), unsigned((*it)[2])), double((*it)[0] + baseCamX),
                  double((*it)[1] + baseCamY), false);
    const auto& declaredActors = instances.snapshot().actors;
    for(const auto& treasure : treasures) {
        if(!treasure.position) continue;
        const int tx = treasure.position->first, ty = treasure.position->second;
        bool behindActor = false, frontActor = false;
        for(size_t i = 0; i < declaredActors.size(); ++i) {
            if(!mask[i]) continue;
            const auto& actor = declaredActors[i];
            if(actor.visibility == SceneActorVisibility::Hidden) continue;
            if(std::abs(actor.position.x - tx) >= 32 || std::abs(actor.position.y - ty) >= 36) continue;
            if(actor.position.y < ty)
                behindActor = true;
            else
                frontActor = true;
        }
        if(behindActor && !frontActor) emitTreasure(treasure);
    }
    const auto reactionCommands = reaction.commands();
    for(auto it = reactionCommands.rbegin(); it != reactionCommands.rend(); ++it)
        emitImage(*reactionImages, reactionImages->frame(std::to_string(unsigned((*it)[2]))).parts, double((*it)[0]),
                  double((*it)[1]), true);
    const auto fallingCommands = effects.fallingEffect().commands(decorations.fallingFrames().first);
    for(auto command = fallingCommands.rbegin(); command != fallingCommands.rend(); ++command)
        emitImage(decorations.images(), decorations.parts(mapId, unsigned((*command)[2])), double((*command)[0]),
                  double((*command)[1]), true);
    const bool hasTreasureUi = interactions.current().kind == WorldInteractionKind::Treasure ||
                               interactions.current().kind == WorldInteractionKind::TacticRecipient;
    if(talking() || hasTreasureUi) {
        out.uiOverlay.assign(gameFrame.pixels(), 0u);
        auto putUi = [&](int x, int y, uint32_t rgb) {
            if(gameFrame.contains(x, y)) out.uiOverlay[gameFrame.offset(x, y)] = 0xff000000u | (rgb & 0xffffffu);
        };
        if(talking()) {
            int top = (dialogue.placement & 1) ? 1 : 19, height = DialogueLayout::frameRows - 1;
            if(dialogue.opening) {
                int stage = (dialogue.opening - 1) / 2;
                if(stage > 3) stage = 3;
                top += 3 - stage;
                height = 1 + stage * 2;
            }
            if(dialogue.closing && !dialogue.waiting) {
                int stage = dialogue.closeFrame / 2;
                if(stage > 2) stage = 2;
                top += stage + 1;
                height = 5 - stage * 2;
            }
            for(int y = 0; y <= height; ++y)
                for(int x = 0; x < DialogueLayout::frameColumns; ++x) {
                    bool edge = x == 0 || x == DialogueLayout::frameColumns - 1;
                    unsigned tile = (y == 0 || y == height) ? (edge ? 0 : 1) : (edge ? 2 : 3);
                    for(unsigned py = 0; py < 8; ++py)
                        for(unsigned px = 0; px < 8; ++px) {
                            unsigned sx = x == DialogueLayout::frameColumns - 1 ? 7 - px : px,
                                     sy = y == height ? 7 - py : py, value = frameArt.pixel(tile, sx, sy);
                            if(value)
                                putUi((x + 3) * 8 + int(px), (top + y) * 8 + int(py), livePalette[2 * 16 + value]);
                        }
                }
            if(!dialogue.opening && !(dialogue.closing && !dialogue.waiting)) {
                constexpr auto lineCells = DialogueLayout::lineCells, pageLines = DialogueLayout::pageLines;
                const size_t total = dialogue.glyphs.size();
                const size_t lines = (total + lineCells - 1) / lineCells;
                const size_t firstLine = lines > pageLines ? lines - pageLines : 0;
                for(size_t row = 0; row < pageLines; ++row)
                    for(size_t col = 0; col < lineCells; ++col) {
                        const size_t index = (firstLine + row) * lineCells + col;
                        if(index >= total || !dialogue.glyphs[index]) continue;
                        const auto& rows = content.dialogueGlyph(dialogue.glyphs[index]);
                        for(int y = 0; y < DialogueLayout::glyphPixels; ++y) {
                            const unsigned bits = rows[size_t(y)];
                            for(int x = 0; x < DialogueLayout::glyphPixels; ++x)
                                putUi(32 + int(col) * DialogueLayout::glyphPixels + x,
                                      (top + 1) * DialogueLayout::tilePixels + int(row) * DialogueLayout::glyphPixels +
                                          y,
                                      livePalette[2 * 16 +
                                                  (((bits & (1u << (15 - x))) ? unsigned(dialogue.ink[index]) : 9u) &
                                                   15)]);
                        }
                    }
            }
            if(dialogue.choice) {
                int cx = (frame & 15) > 7 ? 36 : 32, cy = 176 + (storyRuntime.choice == StoryChoice::No ? 16 : 0);
                if(dialogue.placement & 1) cy -= 144;
                for(unsigned y = 0; y < 16; ++y)
                    for(unsigned x = 0; x < 16; ++x) {
                        unsigned tile = (x / 8) * 2 + y / 8, value = choiceArt.pixel(tile, x % 8, y % 8);
                        if(value) putUi(cx + int(x), cy + int(y), livePalette[2 * 16 + value]);
                    }
            }
        }
        if(hasTreasureUi) {
            constexpr uint32_t untouched = 0x01000000u;
            std::vector<uint32_t> popup(gameFrame.pixels(), untouched);
            interfaceView.treasure(treasurePresentation(), popup, frameArt, choiceArt);
            for(size_t i = 0; i < popup.size(); ++i)
                if(popup[i] != untouched) out.uiOverlay[i] = 0xff000000u | (popup[i] & 0xffffffu);
        }
    }
    return true;
}
}
