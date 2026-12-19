#include "battle_effect_instance.hpp"
#include "battle_render_common.hpp"
#include "tt/render/battle_view.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/render/palette.hpp"
#include "tt/render/viewport.hpp"
#include <algorithm>
#include <numeric>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
void paintCell(std::vector<uint32_t>& pixels, unsigned scale, unsigned x, unsigned y, uint32_t color,
               unsigned alpha = 255) {
    const auto stride = gameFrame.width * scale;
    const auto start = (y * stride + x + 32) * scale;
    for(unsigned row = 0; row < scale; ++row)
        for(unsigned col = 0; col < scale; ++col) {
            auto& pixel = pixels[start + row * stride + col];
            pixel = alpha >= 255 ? color : blendRgb(pixel, color, alpha);
        }
}
}
std::vector<uint32_t> BattleView::render(const CombatSetup& setup, bool windowDetail) const {
    const auto* layer=skillPlayback.get();
    const auto shake=layer?layer->targetShake.displacement():std::array<int,2>{};
    const bool windowOpen=windowPosition()!=0;
    std::vector<uint32_t> pixels(320*224,0);
    priorityBuffer.assign(256 * 224, false);
    unsigned scale = 1;
    auto& priority=priorityBuffer;auto& occupied=occupiedBuffer;
    const auto dynamicColors = SpriteColors::sheet(palette, 16);
    const uint32_t backdropRgb = palette[0];
    const uint32_t openingRgb = palette[1];
    auto sample = [&](unsigned tile, unsigned x, unsigned y) {
        if(tile >= interfaceTileCapacity) throw std::runtime_error("Battle tile outside atlas");
        return atlas.at(size_t(tile) * tilePixelCount + y * 8 + x);
    };
    const bool bgOverride=!backgroundOverrideKey.empty();
    const SpriteBank& bgBank=bgOverride?*foregroundBank:*backgroundBank;
    const std::vector<SpritePart>* bgParts=&bgBank.frame(bgOverride?backgroundOverrideKey:std::to_string(activeBackgroundKind)).parts;
    const std::vector<SpritePart>* fgParts=nullptr;
    const std::vector<SpritePart>* fgRightParts=nullptr;
    unsigned fgImgW=0,fgImgH=0;
    if(layer&&layer->fg.mode==EffectInstance::ForegroundLayer::Mode::Image&&!layer->fg.frameKey.empty()){
        const auto& image=foregroundBank->frame(layer->fg.frameKey);
        if(!image.width||!image.height)throw std::runtime_error("Battle foreground image has no size");
        fgParts=&image.parts;
        fgImgW=image.width;fgImgH=image.height;
        if(layer->fg.fillRightSolid&&!layer->fg.rightSolidKey.empty())
            fgRightParts=&foregroundBank->frame(layer->fg.rightSolidKey).parts;
    }
    // A full-screen image is stored as cropped parts at their anchors; cells that draw over sprites
    // come first and decide, per pixel, whether the image covers sprites or yields to them.
    uint32_t layerColor=0;
    auto layerPixel=[&](const SpriteBank& bank,const std::vector<SpritePart>& parts,int x,int y,bool& over)->bool{
        for(const auto& part:parts){
            const int lx=x-part.x,ly=y-part.y;
            if(lx<0||ly<0||lx>=int(part.width)||ly>=int(part.height))continue;
            if(bank.rgba(part,lx,ly)>>24){
                over=part.priority;
                layerColor=bank.color(part,lx,ly,dynamicColors);
                return true;
            }
        }
        return false;
    };
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
        uint32_t outRgb=backdropRgb;
        if(y<144&&windowOpen){
            int horizontal=layer&&layer->backgroundScroll.active()&&!(y==0&&layer->targetShake.active())?int(layer->backgroundScroll.values()[y]):shake[0];
            // The compiled backgrounds are one 256-pixel plane; the unwrapped viewport
            // spans its mirrored 512-pixel window and vertical scroll stays inside the plane.
            constexpr unsigned backgroundSpan = 256;
            unsigned bx = unsigned(int(x) - horizontal) % (backgroundSpan * 2),
                     by = unsigned(int(y) + shake[1] +
                                   (layer && layer->columnScrollActive ? layer->backgroundColumns[x / 16] : 0)) %
                          backgroundSpan;
            if(layer && layer->backgroundRepeat) bx %= backgroundSpan;
            bool over=false;
            if(bx<256&&by<144&&layerPixel(bgBank,*bgParts,bx,by,over)){
                outRgb=layerColor;
                priority[y*256+x]=over;
            }
            if(layer&&layer->fg.active()){
                const auto& fg=layer->fg;
                unsigned ax=unsigned(int(x)-layer->foregroundScroll.values()[y]-layer->foregroundWipe[y])&511;
                unsigned ay = unsigned(int(y) + layer->foregroundVertical) % backgroundSpan;
                if(fg.mode==EffectInstance::ForegroundLayer::Mode::Image){
                    bool shown=false;
                    if(fgRightParts&&ax>=256&&ay<144)shown=layerPixel(*foregroundBank,*fgRightParts,ax&7,ay&7,over);
                    else if(fgParts&&(fg.invertClip?(ax<256&&(ax<fg.clipLeft||ax>=fg.clipRight)):(ax>=fg.clipLeft&&ax<fg.clipRight))){
                        if(fg.tileRepeat)shown=ay<144&&layerPixel(*foregroundBank,*fgParts,ax%fgImgW,ay%fgImgH,over);
                        else shown=layerPixel(*foregroundBank,*fgParts,int(ax),int(ay),over);
                    }
                    if(shown&&(!priority[y*256+x]||over)){
                        outRgb=layerColor;
                        priority[y*256+x]=over;
                    }
                }else if(fg.mode==EffectInstance::ForegroundLayer::Mode::SkyRows){
                    const unsigned row=ay/8;
                    if(ax<256&&row<32&&!fg.rowKeys[row].empty()
                       &&layerPixel(*foregroundBank,foregroundBank->frame(fg.rowKeys[row]).parts,int(ax&7),int(ay&7),over)){
                        outRgb=layerColor;
                        priority[y*256+x]=true;
                    }
                }else if(fg.mode==EffectInstance::ForegroundLayer::Mode::Inspection){
                    const auto& front = fg.inspectTextTiles.at((ay / 8) * 64 + ax / 8);
                    if(front.tile != emptyTile) {
                        unsigned px = front.flipX ? 7 - (ax & 7) : (ax & 7), py = front.flipY ? 7 - (ay & 7) : (ay & 7);
                        unsigned value = sample(front.tile, px, py);
                        if(value) {
                            outRgb = palette[front.paletteBank * 16 + value];
                            priority[y * 256 + x] = true;
                        }
                    }
                    if(ay >= inspectionNumberTop && ay < inspectionNumberTop + inspectionNumberHeight) {
                        for(const auto& g:fg.inspectGlyphs){
                            if(ax>=g.x&&ax<g.x+8){
                                if(layerPixel(*foregroundBank,foregroundBank->frame(g.key).parts,int(ax-g.x),int(ay-8),over)){
                                    outRgb=layerColor;
                                    priority[y*256+x]=true;
                                }
                                break;
                            }
                        }
                        for(size_t field = 0; field < inspectionNumberLeft.size(); ++field) {
                            const auto left = inspectionNumberLeft[field];
                            if(ax < left || ax >= left + inspectionNumberWidth) continue;
                            const auto row = fg.inspectNumberRows[field][ay - inspectionNumberTop];
                            if(row & (uint32_t(1) << (inspectionNumberWidth - 1 - (ax - left)))) {
                                outRgb = palette[2];
                                priority[y * 256 + x] = true;
                            }
                            break;
                        }
                    }
                }
            }
        }
        if(openingActive&&y<144){unsigned scroll=openingLines[y/2],source=(x+(y&1?scroll:0-scroll))&511;if(source<256){outRgb=openingRgb;priority[y*256+x]=true;}}
        pixels[y*320+x+32]=outRgb;
    }
    if(bannerKind>=0){const auto& banner=banners.at(unsigned(bannerKind));
        unsigned bx=banner.x*8,by=banner.y*8,w=banner.width,h=banner.height;
        for(unsigned y=0;y<h*8;++y)for(unsigned x=0;x<w*8;++x){unsigned dx=bx+x,dy=by+y;if(dx>=256||dy>=224)continue;
                const auto& cell = banner.cells.at((y / 8) * w + x / 8);
                const unsigned sx = cell.flipX ? 7 - (x & 7) : (x & 7), sy = cell.flipY ? 7 - (y & 7) : (y & 7);
                unsigned color = cell.tile == emptyTile ? 0 : sample(cell.tile, sx, sy), at = dy * 256 + dx;
                if(color && (!priority[at] || cell.foreground)) {
                    pixels[dy * 320 + dx + 32] = palette[cell.paletteBank * 16 + color];
                    priority[at] = cell.foreground;
                }
            }
    }
    struct Sprite{
        unsigned frame=0,delta=0;int x=0,y=0,depth=0;
        bool silhouette=false,dying=false;unsigned age=0;
        std::optional<BattlePopup> popup;
        bool white=false,recolor=false;
        int slotIndex=-1;
        bool isAfterimage=false;uint8_t afterimageAlpha=255;std::array<uint8_t,3> afterimageTint{140,190,235};
        std::string library{},frameKey{};
        std::vector<uint32_t> tintPalette{};
        bool flipX = false;
    };
    std::vector<Sprite> sprites;
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];bool ghost=koPending[slot]||koTicks[slot];if((!unit.active&&!ghost)||!frameIds[slot]||(layer&&(layer->partyHidden[slot]||(layer->effectCasterHidden&&slot==layer->effectCaster))))continue;unsigned age=koTicks[slot]?49-koTicks[slot]:0;if(koTicks[slot]&&(age>=48||(age>=28&&((((age-28)/2)&1)==0))))continue;
        const unsigned height=unit.ally?40u:enemyVisuals.at(unit.enemyId).height;
        const int x=int(setup.x[slot])+offsetX[slot]+recoil[slot];
        int y=int(setup.y[slot])+offsetY[slot];
        if(!unit.ally&&enemyVisuals.at(unit.enemyId).authored){
            const auto& sprite=characterBanks.at(frameLibraries[slot]).frame(std::to_string(frameIds[slot]));
            const int top=sprite.parts.at(0).y;
            if(windowDetail && sprite.parts.front().displayHeight) scale = battleDetailScale;
            y = std::max(y, -top);
        }
        int depth = layer && layer->effectDepth[slot] ? layer->effectDepth[slot] : y + height;
        if(guardLeaps[slot].phase!=GuardLeapState::Phase::Inactive)depth=std::max(depth,280);
        sprites.push_back({ frameIds[slot],
                            0,
                            x,
                            y,
                            depth,
                            flash[slot] || bool(koTicks[slot]),
                            bool(koTicks[slot]),
                            age,
                            std::nullopt,
                            flashWhite[slot],
                            bool(layer && layer->effectTint[slot]),
                            int(slot),
                            false,
                            255,
                            {},
                            frameLibraries[slot],
                            {},
                            {},
                            flipX[slot] });
        const auto& ai=afterimages[slot];
        if((ai.active||ai.fading)&&!ai.history.empty()){
            const unsigned fadeNum=ai.fading?ai.fadeRemaining:ai.fadeFrames;
            const unsigned fadeDen=std::max(1u,ai.fadeFrames);
            for(unsigned k=0;k<ai.layers;++k){
                const size_t offset=size_t((k+1)*ai.lagFrames);
                if(offset>=ai.history.size())continue;
                const auto& sampleSample=ai.history[ai.history.size()-1-offset];
                if(sampleSample.library.empty())continue;
                const unsigned rawAlpha=k<ai.alphas.size()?ai.alphas[k]:80u;
                const uint8_t alpha=uint8_t(std::clamp((rawAlpha*fadeNum)/fadeDen,0u,255u));
                if(alpha<8)continue;
                sprites.push_back({sampleSample.frame,0,sampleSample.x,sampleSample.y,depth-int(k+1),false,false,0,std::nullopt,false,false,-1,true,alpha,ai.tintRgb,sampleSample.library});
            }
        }
    }
    for(unsigned slot=0;slot<8;++slot)for(const auto& popup:overlays.slotPopups(slot)){
        const int popDepth=guardLeaps[slot].phase!=GuardLeapState::Phase::Inactive?std::max(popup.depth,282):popup.depth;
        const int baseX=int(setup.x[slot])+offsetX[slot]+recoil[slot]+popup.xOffset;
        if(popup.kind==5){
            sprites.push_back({101u,0,baseX,popup.y,popDepth,false,false,0,popup,false,false,-1,false,255,{},effectSpritesLibrary,"presentation/101"});
        }else{
            const auto digits=std::to_string(popup.amount);
            const int startX =
                digits.size() > 3 ? std::clamp(baseX, 0, battleAreaWidth - int(digits.size() * 8)) : baseX;
            for(unsigned i=0;i<digits.size();++i)
                sprites.push_back({0u,0,startX+int(i*8),popup.y,popDepth,false,false,0,popup,false,false,-1,false,255,{},effectSpritesLibrary,"presentation/digit_"+std::string(1,digits[i])});
        }
    }
    for(unsigned slot=0;slot<8;++slot){
        const auto& unit=setup.units[slot];
        if(!unit.active||unit.outOfFight())continue;
        struct StatusIconEntry{unsigned frame=0;std::string key;};
        std::vector<StatusIconEntry> slotIcons;
        if(const unsigned icon=overlays.iconFrame(slot,unit.ailment.icon()))
            slotIcons.push_back({icon,{}});
        if(traitStatusBank){
            if(setup.traitsFor(slot).sealed())slotIcons.push_back({0,"feng"});
            bool marked=false;
            for(unsigned other=0;other<8&&!marked;++other){
                if(!setup.units[other].active)continue;
                if(const auto mark=setup.traitsFor(other).tacticMark();mark&&mark->target==slot)marked=true;
            }
            if(marked)slotIcons.push_back({0,"po"});
            if(const uint8_t stacks = setup.traitsFor(slot).intimidate(); stacks >= 1 && stacks <= 3)
                slotIcons.push_back({ 0, "she" + std::to_string(stacks) });
        }
        if(slotIcons.empty())continue;
        const auto box=bounds(setup,slot);
        const int center=int(setup.x[slot])+box[2]/2;
        const int startX=center-int(slotIcons.size()-1)*9;
        const int iconY=int(setup.y[slot])-16;
        const int iconDepth = int(setup.y[slot]) + (box[3] + 1);
        for(size_t idx=0;idx<slotIcons.size();++idx){
            const auto& entry=slotIcons[idx];
            if(entry.key.empty())
                sprites.push_back({entry.frame,0,startX+int(idx)*18,iconY,iconDepth,false,false,0,std::nullopt,false,false,-1,false,255,{},effectSpritesLibrary,"presentation/"+std::to_string(entry.frame)});
            else
                sprites.push_back({0,0,startX+int(idx)*18,iconY,iconDepth,false,false,0,std::nullopt,false,false,-1,false,255,{},"__trait_status_icons__",entry.key});
        }
    }
    for(unsigned slot = 0; slot < 8; ++slot) {
        const auto& effect = effects[slot];
        if(effect.active) {
            const int effDepth =
                guardLeaps[slot].phase != GuardLeapState::Phase::Inactive ? std::max(effect.depth, 281) : effect.depth;
            const std::string fkey = effect.library == effectSpritesLibrary
                                         ? "hit_" + std::to_string(effect.kind) + "/" + std::to_string(effect.frame)
                                         : std::string{};
            sprites.push_back({ effect.frame,
                                0,
                                effect.x,
                                effect.y,
                                effDepth,
                                false,
                                false,
                                0,
                                std::nullopt,
                                false,
                                false,
                                -1,
                                false,
                                255,
                                {},
                                effect.library,
                                fkey,
                                effect.tintPalette });
        }
    }
    if(layer){
        const std::string group=layer->effectSpriteGroup();
        for(const auto& particle:layer->particles)if(particle.frame&&!particle.delay&&!particle.hidden){
            const bool external=!particle.library.empty();
            sprites.push_back({particle.frame,0,particle.x,particle.y,particle.depth,false,false,0,std::nullopt,false,particle.recolor,-1,false,255,{},external?particle.library:effectSpritesLibrary,external?std::string{}:group+"/"+std::to_string(particle.frame)});
        }
    }
    std::stable_sort(sprites.begin(),sprites.end(),[](const Sprite& a,const Sprite& b){return a.depth>b.depth;});
    auto applyTargetFlash=[&](uint32_t value,int slotIndex)->uint32_t{
        if(slotIndex<0||slotIndex>=8||!targetFlashes[size_t(slotIndex)].ticks)return value;
        const auto& tf=targetFlashes[size_t(slotIndex)];
        return tintRgb(value,tf.color,tf.alpha);
    };
    // Keep the background on its original grid. Sample the sprites directly at
    // presentation resolution so a smaller on-screen drawing keeps its details.
    const int fieldWidth = int(256 * scale), fieldHeight = int(144 * scale);
    const unsigned stride = gameFrame.width * scale;
    occupied.assign(size_t(fieldWidth) * fieldHeight, false);
    if(scale > 1) {
        std::vector<uint32_t> expanded(gameFrame.pixels() * scale * scale);
        for(unsigned y = 0; y < 144; ++y)
            for(unsigned x = 0; x < 256; ++x) paintCell(expanded, scale, x, y, pixels[y * 320 + x + 32]);
        pixels.swap(expanded);
    }
    auto popupPalette = palette;
    for(const auto& sprite : sprites) {
        const auto& images=(sprite.library=="__trait_status_icons__"&&traitStatusBank)?*traitStatusBank:characterBanks.at(sprite.library);
            const std::string fkey=sprite.frameKey.empty()?std::to_string(sprite.frame):sprite.frameKey;
            auto colors = dynamicColors;
            if(sprite.popup && sprite.popup->color) {
                popupPalette[49] = 0;
                popupPalette[50] = *sprite.popup->color;
                colors = SpriteColors::sheet(popupPalette, 16);
            }
            const std::vector<uint32_t>* weaponPalette = nullptr;
            const std::array<int, 4>* weaponRect = nullptr;
            if(!sprite.isAfterimage && sprite.slotIndex >= 0 && sprite.slotIndex < 8 &&
               setup.units[size_t(sprite.slotIndex)].ally) {
                const unsigned sidx = unsigned(sprite.slotIndex);
                unsigned elem = attackWeaponElement[sidx];
                if(!elem)
                    if(const auto mem = setup.traitsFor(sidx).storedTacticMemory()) elem = mem->element;
                const unsigned tier =
                    attackWeaponTier[sidx] ? attackWeaponTier[sidx] : unsigned(setup.traitsFor(sidx).sharpArrows());
                const auto found = weaponRecolors.find(setup.party[sidx].id);
                if(found != weaponRecolors.end()) {
                    for(const auto& spec : found->second) {
                        const std::vector<uint32_t>* candidatePal = nullptr;
                        if(elem && elem < 6 && spec.elementPresent[elem])
                            candidatePal = &spec.elementPalettes[elem];
                        else if(tier >= 1 && tier < 4 && spec.tierPresent[tier])
                            candidatePal = &spec.tierPalettes[tier];
                        if(!candidatePal || candidatePal->empty()) continue;
                        const auto rect = spec.frameRects.find(fkey);
                        if(rect != spec.frameRects.end()) {
                            weaponPalette = candidatePal;
                            weaponRect = &rect->second;
                            break;
                        } else if(modes[sidx] == "idle") {
                            weaponPalette = candidatePal;
                            weaponRect = &spec.cropRect;
                            break;
                        }
                    }
                }
            }
            for(const auto& part : images.frame(fkey).parts) {
                const unsigned height = (part.displayHeight ? part.displayHeight : part.height) * scale;
                const unsigned width = std::max(1u, (part.width * height + part.height / 2u) / part.height);
                const int left = (sprite.x + part.x) * int(scale) + int((part.width * scale - width + 1) / 2);
                const int top = (sprite.y + part.y) * int(scale) + int(part.height * scale - height);
                for(unsigned row = 0; row < height; ++row)
                    for(unsigned col = 0; col < width; ++col) {
                        const int dx = left + int(col), dy = top + int(row);
                        if(dx < 0 || dx >= fieldWidth || dy < 0 || dy >= fieldHeight) continue;
                        const unsigned rawX = (2 * col + 1) * part.width / (2 * width);
                        const unsigned x = sprite.flipX ? (part.width - 1 - rawX) : rawX;
                        const unsigned y = (2 * row + 1) * part.height / (2 * height);
                        const uint32_t rawRgba = images.rgba(part, x, y);
                        const unsigned alpha = rawRgba >> 24;
                        if(!alpha) continue;
                        const unsigned at = unsigned(dy * fieldWidth + dx);
                        if(occupied[at]) continue;
                        if(!sprite.isAfterimage) occupied[at] = true;
                        if(priority[unsigned(dy) / scale * 256 + unsigned(dx) / scale] && !part.priority) continue;
                        uint32_t value = images.color(part, x, y, colors, images.isPureRgba() ? partyBrightness : 0);
                        if(weaponPalette && weaponRect && value != 0) {
                            const auto& rect = *weaponRect;
                            const int rx = rect[0], ry = rect[1], rw = rect[2], rh = rect[3];
                            if(int(x) >= rx && int(x) < rx + rw && int(y) >= ry && int(y) < ry + rh) {
                                const auto& epal = *weaponPalette;
                                const unsigned lum =
                                    (unsigned(uint8_t(value >> 16)) * 77 + unsigned(uint8_t(value >> 8)) * 150 +
                                     unsigned(uint8_t(value)) * 29) >>
                                    8;
                                const size_t idx = std::min<size_t>(epal.size() - 1, lum * epal.size() / 256);
                                uint32_t word = epal.at(idx);
                                if((weaponBreathTicks >> 4) & 1) { word = approachColor(word, opaqueWhite); }
                                value = word;
                            }
                        }
                        if(!sprite.tintPalette.empty() && value != 0) {
                            const auto& tpal = sprite.tintPalette;
                            const unsigned lum =
                                (unsigned(uint8_t(value >> 16)) * 77 + unsigned(uint8_t(value >> 8)) * 150 +
                                 unsigned(uint8_t(value)) * 29) >>
                                8;
                            const size_t idx = std::min<size_t>(tpal.size() - 1, lum * tpal.size() / 256);
                            value = tpal.at(idx);
                        }
                        if(sprite.recolor) {
                            // Baked frames carry their palette place as the role; a pure colour picture
                            // takes one shared tint instead of a nearest-colour search.
                            const unsigned binding = images.binding(part, x, y);
                            if(colors.find(binding))
                                value = palette[48 + (binding & 15)];
                            else
                                value = tintRgb(value, palette[48 + 14], 140);
                        }
                        if(sprite.silhouette)
                            value = sprite.dying
                                        ? (sprite.age == 47 ? 0 : enemyKoColors[(2 - ((sprite.age + 1) / 2)) & 3])
                                    : sprite.white ? 0xffffff
                                                   : 0;
                        if(sprite.isAfterimage) {
                            const unsigned lum =
                                (unsigned(uint8_t(value >> 16)) * 77 + unsigned(uint8_t(value >> 8)) * 150 +
                                 unsigned(uint8_t(value)) * 29) >>
                                8;
                            const uint32_t nr = std::min<uint32_t>(255, lum * sprite.afterimageTint[0] / 200 + 40);
                            const uint32_t ng = std::min<uint32_t>(255, lum * sprite.afterimageTint[1] / 200 + 65);
                            const uint32_t nb = std::min<uint32_t>(255, lum * sprite.afterimageTint[2] / 200 + 95);
                            value = (nr << 16) | (ng << 8) | nb;
                        } else if(!sprite.silhouette) {
                            value = applyTargetFlash(value, sprite.slotIndex);
                        }
                        auto& target = pixels[unsigned(dy) * stride + unsigned(dx) + 32 * scale];
                        const unsigned effAlpha = sprite.isAfterimage ? (alpha * sprite.afterimageAlpha) / 255u : alpha;
                        target = blendRgb(target, value, effAlpha);
                    }
            }
    }
    renderTransientVfx(pixels, scale);
    if(!windowOpen) {
        // The original battle interrupt fills the closed half of the window flash
        // with a white field. It covers the background, actors and the scene layer.
        for(unsigned y = 0; y < 144; ++y)
            for(unsigned x = 0; x < 256; ++x) paintCell(pixels, scale, x, y, 0xffffff);
    }
    if(enemyTraitFlash.ticks&&bannerKind!=1)
        renderTextBanner(pixels, 1, enemyTraitFlash.glyphs.data(), enemyTraitFlash.count, scale);
    if(battleShake.offsetY!=0){
        const int dy = battleShake.offsetY * int(scale);
        shakeBuffer.assign(stride * fieldHeight, 0);
        auto& shifted = shakeBuffer;
        for(int y = 0; y < fieldHeight; ++y) {
            const int srcY=y-dy;
            if(srcY < 0 || srcY >= fieldHeight) continue;
            std::copy_n(pixels.begin() + srcY * stride, stride, shifted.begin() + y * stride);
        }
        std::copy(shifted.begin(),shifted.end(),pixels.begin());
    }
    return pixels;
}
void BattleView::renderTransientVfx(std::vector<uint32_t>& pixels, unsigned scale) const {
    auto plot=[&](int dx,int dy,uint32_t color,unsigned alpha=255){
        if(dx<0||dx>=256||dy<0||dy>=144)return;
        paintCell(pixels, scale, unsigned(dx), unsigned(dy), color, alpha);
    };
    auto drawLine=[&](int x0,int y0,int x1,int y1,uint32_t color,int thickness=1,unsigned alpha=255){
        const int steps=std::max(1,std::max(std::abs(x1-x0),std::abs(y1-y0)));
        for(int s=0;s<=steps;++s){
            const int px=x0+(x1-x0)*s/steps,py=y0+(y1-y0)*s/steps;
            for(int oy=-thickness/2;oy<=thickness/2;++oy)
                for(int ox=-thickness/2;ox<=thickness/2;++ox)
                    plot(px+ox,py+oy,color,alpha);
        }
    };
    for(const auto& item:transientVfx){
        if(item.spec.delay)continue;
        const auto& s=item.spec;
        const int cx = s.x, cy = s.y;
        const uint32_t c1=s.colorPrimary,c2=s.colorSecondary;
        const unsigned dur=std::max(1u,s.duration);
        switch(s.kind){
        case TransientVfxSpec::Kind::ChargeRing:{
            const int r=std::max(1,s.radiusStart+(s.radiusEnd-s.radiusStart)*int(item.age)/int(dur));
            for(int y=-r-1;y<=r+1;++y)for(int x=-r-1;x<=r+1;++x){
                const int d2=x*x+y*y;
                if(d2>=(r-1)*(r-1)&&d2<=(r+1)*(r+1))plot(cx+x,cy+y,c1,210);
            }
            break;
        }
        case TransientVfxSpec::Kind::SparkBurst:{
            static constexpr std::array<std::array<int,2>,7> rays{{{-18,-10},{16,-14},{-14,14},{20,8},{0,-20},{-22,0},{12,18}}};
            const int num=int(std::max<unsigned>(1,dur-item.age));
            const int scalePct=item.age<dur/2?35+int(item.age)*80/std::max(1u,dur/2):115*num/int(std::max<unsigned>(1,dur-dur/2));
            for(const auto& ray:rays){
                const int x1=cx+ray[0]*scalePct*35/10000,y1=cy+ray[1]*scalePct*35/10000;
                const int x2=cx+ray[0]*scalePct/100,y2=cy+ray[1]*scalePct/100;
                drawLine(x1,y1,x2,y2,c1,item.age<dur/2?3:2,240);
                drawLine(x1,y1,x2,y2,c2,1,255);
            }
            break;
        }
        case TransientVfxSpec::Kind::PierceBeam:{
            const int halfW=14+int(item.age)*3;
            const int thick=item.age<dur/2?3:2;
            drawLine(cx-halfW,cy,cx+halfW,cy,c1,thick,230);
            drawLine(cx-halfW,cy,cx+halfW,cy,c2,1,255);
            drawLine(cx,cy-8,cx,cy+8,c2,1,220);
            break;
        }
        case TransientVfxSpec::Kind::StarSpark:{
            const int arm=6+int((dur-item.age)*6/dur);
            drawLine(cx-arm,cy,cx+arm,cy,c1,2,235);
            drawLine(cx,cy-arm,cx,cy+arm,c1,2,235);
            drawLine(cx-arm/2,cy-arm/2,cx+arm/2,cy+arm/2,c2,1,220);
            drawLine(cx-arm/2,cy+arm/2,cx+arm/2,cy-arm/2,c2,1,220);
            break;
        }
        case TransientVfxSpec::Kind::SwordQi:{
            const int span=12+int(item.age)*2;
            drawLine(cx-span,cy+span/2,cx+span,cy-span/2,c1,3,235);
            drawLine(cx-span,cy+span/2,cx+span,cy-span/2,c2,1,255);
            break;
        }
        case TransientVfxSpec::Kind::ImpactTint:{
            if(!s.library.empty()&&!s.frames.empty()&&characterBanks.count(s.library)){
                const auto& images=characterBanks.at(s.library);
                const unsigned fid=s.frames.at(std::min<size_t>(s.frames.size()-1,item.age*s.frames.size()/dur));
                for(const auto& part:images.frame(std::to_string(fid)).parts){
                    const int left=cx+part.x,top=cy+part.y;
                    for(unsigned y=0;y<part.height;++y)
                        for(unsigned x=0;x<part.width;++x){
                            const unsigned a=images.rgba(part,x,y)>>24;
                            if(!a)continue;
                            plot(left+int(x),top+int(y),c1,a);
                        }
                }
            }
            break;
        }
        case TransientVfxSpec::Kind::ImpactTintBw: {
            if(!s.library.empty() && !s.frames.empty() && characterBanks.count(s.library)) {
                const auto& images = characterBanks.at(s.library);
                const unsigned fid =
                    s.frames.at(std::min<size_t>(s.frames.size() - 1, item.age * s.frames.size() / dur));
                for(const auto& part : images.frame(std::to_string(fid)).parts) {
                    const int left = cx - int(part.width) / 2, top = cy - int(part.height) / 2;
                    for(unsigned y = 0; y < part.height; ++y)
                        for(unsigned x = 0; x < part.width; ++x) {
                            const uint32_t rgba = images.rgba(part, x, y);
                            const unsigned a = rgba >> 24;
                            if(!a) continue;
                            const unsigned r = (rgba >> 16) & 255u, g = (rgba >> 8) & 255u, b = rgba & 255u;
                            const unsigned lum = (r * 77u + g * 150u + b * 29u) >> 8;
                            const uint32_t bw = lum < 95u ? 0x181818u : (lum < 175u ? 0xb8b8b8u : 0xffffffu);
                            plot(left + int(x), top + int(y), bw, a);
                        }
                }
            }
            break;
        }
        }
    }
}
void BattleView::renderTextBanner(std::vector<uint32_t>& pixels, unsigned bannerIndex, const unsigned* glyphs,
                                  unsigned count, unsigned scale) const {
    if(!count)return;
    const auto& banner=banners.at(bannerIndex);
    const unsigned bx=banner.x*8,by=banner.y*8;
    const unsigned srcW=banner.width,h=banner.height;
    const unsigned clamped=std::clamp(count,1u,std::max(1u,(srcW-2)/2));
    const unsigned w=2+clamped*2;
    auto sampleTile = [&](unsigned tile, unsigned sx, unsigned sy) {
        if(tile >= interfaceTileCapacity) return 0u;
        return unsigned(atlas.at(size_t(tile) * tilePixelCount + sy * 8 + sx));
    };
    for(unsigned ty=0;ty<h;++ty)for(unsigned tx=0;tx<w;++tx){
        const unsigned srcTx=(tx==0)?0:(tx==w-1)?(srcW-1):1;
        const auto& attr = banner.cells.at(ty * srcW + srcTx);
        if(attr.tile >= 0x41b && attr.tile <= 0x42a) continue;
        for(unsigned py=0;py<8;++py)for(unsigned px=0;px<8;++px){
            const unsigned dx=bx+tx*8+px,dy=by+ty*8+py;
            if(dx>=256||dy>=144)continue;
            const unsigned sx = attr.flipX ? 7 - px : px, sy = attr.flipY ? 7 - py : py;
            const unsigned c = attr.tile == emptyTile ? 0 : sampleTile(attr.tile, sx, sy);
            if(c) paintCell(pixels, scale, dx, dy, palette[attr.paletteBank * 16 + c]);
        }
    }
    const uint32_t ink = palette[2], paper = palette[11];
    for(unsigned g=0;g<clamped;++g){
        const auto& rows=content.dialogueGlyph(glyphs[g]);
        const unsigned gx=bx+8+g*16,gy=by+8;
        for(unsigned y=0;y<16;++y){
            const unsigned bits=rows[y];
            for(unsigned x=0;x<16;++x){
                const unsigned dx=gx+x,dy=gy+y;
                if(dx < 256 && dy < 144) paintCell(pixels, scale, dx, dy, (bits & (1u << (15 - x))) ? ink : paper);
            }
        }
    }
}
}
