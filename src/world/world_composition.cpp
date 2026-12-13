#include "tt/render/viewport.hpp"
#include "tt/world/session.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
namespace tt {
std::vector<uint32_t> WorldSession::render(bool windowDetail, double renderAlpha) {
    if(viewingWorldMap())return worldMapPixels;
    if(flow == Flow::Defeat) return std::vector<uint32_t>(tt::gameFrame.pixels(), 0);
    if(flow==Flow::Credits||flow==Flow::Ending)return credits.render();
    if(flow==Flow::Narration)return narration.render(content);
    if(interactions.current().kind==WorldInteractionKind::Menu)return interfaceView.menu(menuPresentation());
    if(interactions.current().kind==WorldInteractionKind::Shop)return interfaceView.shop(shopPresentation());
    if(battling()) {
        const auto& battle = combat.runtime();
        auto frame = battle.view.render(battle.state, windowDetail);
        return interfaceView.battle(buildBattleHud(battle, battleInput.state()), frame);
    }
    const bool interpolate = renderAlpha >= 0.0 && renderAlpha < 1.0 && !previousActorPositions.empty();
    int camX = camera.x(), camY = camera.y();
    if(interpolate && std::abs(camX - previousCameraX) <= 8 && std::abs(camY - previousCameraY) <= 8) {
        camX = int(std::lround(previousCameraX + (camX - previousCameraX) * renderAlpha));
        camY = int(std::lround(previousCameraY + (camY - previousCameraY) * renderAlpha));
    }
    WorldViewOptions options;
    options.cameraX = camX;
    options.cameraY = camY;
    options.frame = frame;
    options.characterPaletteShift = effects.paletteShift();
    options.palette = livePalette;
    const auto waveLines = effects.wave().displacements(field.waveQuarter());
    const auto viewport = options.viewport;
    if(effects.wave().active()) {
        options.wave = waveLines.data();
        options.waveRows = waveLines.size();
    }
    auto pixels=view.renderBackground(scene,options);
    if(effects.flashEffect().visible()) {
        std::fill(pixels.begin(), pixels.end(), 0xffffff);
        return pixels;
    }
    const auto colors = SpriteColors::sheet(livePalette, Palette::standardSize);
    auto put = [&](int x, int y, uint32_t value) {
        if(viewport.contains(x, y)) pixels[viewport.offset(x, y)] = value;
    };
    auto priority = [&](int x, int y) {
        int wx = x + camX, wy = y + camY;
        if(options.wave && y >= 0 && y < viewport.height) wx -= waveLines[size_t(y)];
        return scene.hasForegroundPixel(wx, wy);
    };
    // A sprite image at a screen origin. Its parts publish last first, so where parts overlap the
    // earlier part covers the later; a part without the over-sprite flag yields to foreground map cells.
    auto drawImage=[&](const SpriteBank& images,const std::vector<SpritePart>& parts,int originX,int originY){
        for(auto part=parts.rbegin();part!=parts.rend();++part){
            const int left=originX+part->x,top=originY+part->y;
            const unsigned width=part->width,height=part->height;
            const bool over=part->priority;
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                    const int px = left + int(x), py = top + int(y);
                    if(!viewport.contains(px, py)) continue;
                    if(!(images.rgba(*part, x, y) >> 24)) continue;
                    if(!priority(px, py) || over) put(px, py, images.color(*part, x, y, colors));
            }
        }
    };
    if(overlay)
        drawImage(*overlayImages, overlayImages->frame(overlay->image()).parts, overlay->x() - camX,
                  overlay->y() - camY);
    const auto fixed = decorations.commands(mapId, camX, camY, visibleSceneObjects);
    auto drawScenery = [&](const std::array<int, 3>& command) {
        drawImage(decorations.images(), decorations.parts(mapId, unsigned(command[2])), command[0], command[1]);
    };
    for(auto command=fixed.rbegin();command!=fixed.rend();++command)drawScenery(*command);
    const auto buildingScenery = buildings.sceneryCommands(mapId, visualId, camX, camY);
    for(auto command = buildingScenery.rbegin(); command != buildingScenery.rend(); ++command) drawScenery(*command);
    const auto screen=decorations.screenCommands(uint16_t(frame),screenOverlay);
    for(auto command=screen.rbegin();command!=screen.rend();++command)drawScenery(*command);
    const auto sequence = effects.sequence().commands(decorations.sequenceFrames().first);
    for(auto command=sequence.rbegin();command!=sequence.rend();++command)drawScenery(*command);
    const auto treasures=inventory.worldTreasures(mapId);
    const bool hasTreasures =
        std::any_of(treasures.begin(), treasures.end(), [](const auto& t) { return t.position.has_value(); });
    auto drawTreasures=[&](const std::vector<int>* actorDepth){
        // The container's top edge sits four pixels above the cell it occupies.
        for(const auto& treasure:treasures){
            if(!treasure.position) continue;
            const int left = treasure.position->first - camX, top = treasure.position->second - camY;
            // The image's top edge sits four pixels above the cell it occupies.
            if(left >= viewport.width || top - 4 >= viewport.height || left + 32 <= 0 || top - 4 + 32 <= 0) continue;
            const auto& container=*treasureImages;
            for(const auto& part:container.frame(treasure.collected?"open":"closed").parts){
                for(unsigned y=0;y<part.height;++y)for(unsigned x=0;x<part.width;++x){
                    const int px=left+part.x+int(x),py=top+part.y+int(y);
                    if(!viewport.contains(px, py)) continue;
                    if(actorDepth){
                        const int depth = (*actorDepth)[viewport.offset(px, py)];
                        if(depth == std::numeric_limits<int>::min() || treasure.position->second <= depth) continue;
                    }
                    if((container.rgba(part,x,y)>>24)&&!priority(px,py))put(px,py,container.color(part,x,y,colors));
                }
            }
        }
    };
    if(hasTreasures)drawTreasures(nullptr);
    std::vector<int>& actorDepth=actorDepthBuffer;
    if(hasTreasures) actorDepth.assign(viewport.pixels(), std::numeric_limits<int>::min());
    if(interpolate) {
        std::vector<std::pair<std::string, ScenePosition>> shifted;
        for(const auto& actor : instances.snapshot().actors) {
            const auto found = previousActorPositions.find(actor.name);
            if(found == previousActorPositions.end()) continue;
            const int dx = actor.position.x - found->second[0], dy = actor.position.y - found->second[1];
            if((!dx && !dy) || std::abs(dx) > 8 || std::abs(dy) > 8) continue;
            auto position = actor.position;
            position.x = int(std::lround(found->second[0] + dx * renderAlpha));
            position.y = int(std::lround(found->second[1] + dy * renderAlpha));
            shifted.emplace_back(actor.name, std::move(position));
        }
        if(!shifted.empty()) {
            auto interpolatedActors = instances;
            interpolatedActors.applyPositions(shifted);
            view.drawActors(pixels, scene, interpolatedActors, presentationMask(), options,
                            hasTreasures ? &actorDepth : nullptr);
        } else {
            view.drawActors(pixels, scene, instances, presentationMask(), options,
                            hasTreasures ? &actorDepth : nullptr);
        }
    } else {
        view.drawActors(pixels, scene, instances, presentationMask(), options, hasTreasures ? &actorDepth : nullptr);
    }
    const auto fieldCommands = field.drawCommands(camX, camY);
    for(auto it=fieldCommands.rbegin();it!=fieldCommands.rend();++it)
        drawImage(field.images(), field.parts(unsigned((*it)[3]), unsigned((*it)[2])), (*it)[0], (*it)[1]);
    if(hasTreasures)drawTreasures(&actorDepth);
    const auto reactionCommands=reaction.commands();
    for(auto it=reactionCommands.rbegin();it!=reactionCommands.rend();++it)
        drawImage(*reactionImages,reactionImages->frame(std::to_string(unsigned((*it)[2]))).parts,(*it)[0],(*it)[1]);
    const auto fallingCommands = effects.fallingEffect().commands(decorations.fallingFrames().first);
    for(auto command=fallingCommands.rbegin();command!=fallingCommands.rend();++command)drawScenery(*command);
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
                        if(value) put((x + 3) * 8 + int(px), (top + y) * 8 + int(py), livePalette[2 * 16 + value]);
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
                            put(32 + int(col) * DialogueLayout::glyphPixels + x,
                                (top + 1) * DialogueLayout::tilePixels + int(row) * DialogueLayout::glyphPixels + y,
                                livePalette[2 * 16 +
                                            (((bits & (1u << (15 - x))) ? unsigned(dialogue.ink[index]) : 9u) & 15)]);
                    }
                }
        }
        if(dialogue.choice) {
            int cx = (frame & 15) > 7 ? 36 : 32, cy = 176 + (storyRuntime.choice == StoryChoice::No ? 16 : 0);
            if(dialogue.placement & 1) cy -= 144;
            for(unsigned y = 0; y < 16; ++y)
                for(unsigned x = 0; x < 16; ++x) {
                    unsigned tile = (x / 8) * 2 + y / 8, value = choiceArt.pixel(tile, x % 8, y % 8);
                    if(value) put(cx + int(x), cy + int(y), livePalette[2 * 16 + value]);
                }
        }
    }
    if(interactions.current().kind==WorldInteractionKind::Treasure || interactions.current().kind==WorldInteractionKind::TacticRecipient)
        interfaceView.treasure(treasurePresentation(),pixels,frameArt,choiceArt);
    return pixels;
}
bool WorldSession::buildLayeredFrame(WorldLayeredFrame& out, double renderAlpha) const {
    if(viewingWorldMap() || flow != Flow::Field || interactions.current().kind != WorldInteractionKind::None ||
       effects.wave().active() || effects.flashEffect().visible() || ending())
        return false;
    const bool interpolate = renderAlpha >= 0.0 && renderAlpha < 1.0 && !previousActorPositions.empty();
    double exactCamX = double(camera.x()), exactCamY = double(camera.y());
    if(interpolate && std::abs(camera.x() - previousCameraX) <= 8 && std::abs(camera.y() - previousCameraY) <= 8) {
        exactCamX = previousCameraX + (camera.x() - previousCameraX) * renderAlpha;
        exactCamY = previousCameraY + (camera.y() - previousCameraY) * renderAlpha;
    }
    out.sceneKey = &scene.body();
    out.mapWidth = scene.width * 32;
    out.mapHeight = scene.height * 32;
    out.cameraX = exactCamX;
    out.cameraY = exactCamY;
    out.palette = livePalette;
    out.renderMapLayers = [this](std::vector<uint32_t>& bg, std::vector<uint32_t>& fg) {
        scene.renderLayers(bg, fg, &livePalette);
    };
    out.sprites.clear();
    const auto colors = SpriteColors::sheet(livePalette, Palette::standardSize);
    auto emitImage = [&](const SpriteBank& images, const std::vector<SpritePart>& parts, double originX, double originY,
                         bool screenSpace) {
        for(auto part = parts.rbegin(); part != parts.rend(); ++part) {
            const unsigned width = part->width, height = part->height;
            if(!width || !height) continue;
            const double left = originX + double(part->x), top = originY + double(part->y);
            const double screenLeft = screenSpace ? left : left - exactCamX;
            const double screenTop = screenSpace ? top : top - exactCamY;
            if(screenLeft >= gameFrame.width || screenTop >= gameFrame.height || screenLeft + double(width) <= 0.0 ||
               screenTop + double(height) <= 0.0)
                continue;
            LayeredSprite sprite;
            sprite.x = left;
            sprite.y = top;
            sprite.width = int(width);
            sprite.height = int(height);
            sprite.overForeground = part->priority;
            sprite.screenSpace = screenSpace;
            sprite.pixels.resize(size_t(width) * size_t(height), 0u);
            bool anyVisible = false;
            for(unsigned y = 0; y < height; ++y) {
                for(unsigned x = 0; x < width; ++x) {
                    const unsigned alpha = images.rgba(*part, x, y) >> 24;
                    if(!alpha) continue;
                    anyVisible = true;
                    const uint32_t rgb = images.color(*part, x, y, colors) & 0xffffffu;
                    sprite.pixels[size_t(y) * width + x] = (uint32_t(alpha) << 24) | rgb;
                }
            }
            if(anyVisible) out.sprites.push_back(std::move(sprite));
        }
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
    for(const auto& treasure : treasures) {
        if(!treasure.position) continue;
        const auto& container = *treasureImages;
        emitImage(container, container.frame(treasure.collected ? "open" : "closed").parts,
                  double(treasure.position->first), double(treasure.position->second), false);
    }
    WorldViewOptions options;
    options.cameraX = baseCamX;
    options.cameraY = baseCamY;
    options.frame = frame;
    options.characterPaletteShift = effects.paletteShift();
    options.palette = livePalette;
    view.collectActorSprites(out.sprites, instances, &presentationMask(), options, previousActorPositions, renderAlpha);
    const auto fieldCommands = field.drawCommands(baseCamX, baseCamY);
    for(auto it = fieldCommands.rbegin(); it != fieldCommands.rend(); ++it)
        emitImage(field.images(), field.parts(unsigned((*it)[3]), unsigned((*it)[2])), double((*it)[0] + baseCamX),
                  double((*it)[1] + baseCamY), false);
    const auto reactionCommands = reaction.commands();
    for(auto it = reactionCommands.rbegin(); it != reactionCommands.rend(); ++it)
        emitImage(*reactionImages, reactionImages->frame(std::to_string(unsigned((*it)[2]))).parts, double((*it)[0]),
                  double((*it)[1]), true);
    const auto fallingCommands = effects.fallingEffect().commands(decorations.fallingFrames().first);
    for(auto command = fallingCommands.rbegin(); command != fallingCommands.rend(); ++command)
        emitImage(decorations.images(), decorations.parts(mapId, unsigned((*command)[2])), double((*command)[0]),
                  double((*command)[1]), true);
    return true;
}
}
