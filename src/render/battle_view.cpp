#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "tt/core/resource_bundle.hpp"
#include "battle_render_common.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <set>
#include <string_view>
namespace tt {
BattleView::BattleView(const Content& c)
    : content(c), art(c.battleArtCatalog()), characterResources(c.characterResources()), overlays(art->overlays()) {
    orbitSine = art->orbitSine();
    for(const auto& item : art->parties()) {
        const auto& character = item.second;
        characterBanks.emplace(character.library, SpriteBank(*characterResources, character.file));
        characterLibraries.emplace(character.id, character.library);
        characterHitKinds.emplace(character.id, character.hitKind);
        attackClipCompletion.emplace(character.id, character.finishAttackClip);
        characterLevelNames.emplace(character.id, character.levelName);
        std::vector<BattleTraitArt::WeaponRecolor> recolors;
        for(const auto& trait : character.traits) {
            if(trait.second.weaponRecolor) recolors.push_back(*trait.second.weaponRecolor);
            if(trait.second.comboClip) comboClipTraits.emplace(character.id, trait.first);
            if(trait.second.openingClip) openingClipTraits.emplace(character.id, trait.first);
            if(trait.second.retryClip) retryClipTraits.emplace(character.id, trait.first);
            if(trait.second.itemCast) itemCastTraits.emplace(character.id, trait.first);
            if(trait.second.followUpCast) followUpCastTraits.emplace(character.id, trait.first);
        }
        if(!recolors.empty()) weaponRecolors.emplace(character.id, std::move(recolors));
    }
    for(unsigned kind = 0; kind < art->hits().size(); ++kind)
        if(!art->hits()[kind].library.empty()) hitLibraries.emplace(kind, art->hits()[kind].library);
    banners = art->banners();
    partyBasePalette = art->partyPalette();
    enemyBasePalette = art->enemyPalette();
    defaultTargetShake = art->targetShake();
    enemyKoColors = art->enemyKoColors();
    uiTilesKey = art->uiTiles();
    digitTilesKey = art->digitTiles();
    for(const auto& item : art->enemies()) {
        const auto& e = item.second;
        enemyVisuals.emplace(item.first,
                             EnemyVisual{ e.width, e.height, e.sprite, e.authored, e.paletteOffset, e.palette });
        if(!characterBanks.count(e.sprite)) characterBanks.emplace(e.sprite, SpriteBank(*characterResources, e.sprite));
    }
    effectSpritesLibrary = art->effectSprites();
    characterBanks.emplace(effectSpritesLibrary, SpriteBank(*characterResources, effectSpritesLibrary));
    backgroundBank.emplace(*characterResources, art->backgroundSprites());
    foregroundBank.emplace(*characterResources, art->foregroundSprites());
    const auto iconsFile = art->statusIconsFile();
    if(!iconsFile.empty()) traitStatusBank.emplace(*characterResources, iconsFile);
}
unsigned BattleView::normalHitKind(const CombatSetup& setup, unsigned slot) const {
    const auto& unit = setup.units.at(slot);
    if(!unit.ally) return 8;
    return characterHitKinds.at(setup.party.at(slot).id);
}
bool BattleView::finishesAttackClip(const CombatSetup& setup, unsigned slot) const {
    const auto& unit = setup.units.at(slot);
    return unit.ally && attackClipCompletion.at(setup.party.at(slot).id);
}
void BattleView::loadBank(const std::string& key, unsigned tile) {
    const auto& bank = art->imageBank(key);
    if(!bankCache.count(key)) bankCache[key] = characterResources->bytes(bank.file);
    const auto& bytes = *bankCache.at(key);
    if(bytes.size() != bank.bytes) throw std::runtime_error("Invalid battle image bank " + key);
    const auto decoded = TileAtlas::load(std::vector<uint8_t>(bytes.begin(), bytes.end()), key);
    if(tile * tilePixelCount + decoded.pixels.size() > atlas.size())
        throw std::runtime_error("Invalid battle image bank " + key);
    std::copy(decoded.pixels.begin(), decoded.pixels.end(), atlas.begin() + tile * tilePixelCount);
}
const BattleClip& BattleView::animation(const CombatSetup& setup, unsigned slot) const {
    const auto& unit = setup.units.at(slot);
    if(!unit.ally) throw std::runtime_error("Enemy pose has no multi-frame animation");
    const auto* character = art->party(setup.party.at(slot).id);
    if(!character) throw std::runtime_error("Battle party art missing");
    return character->clips.at(modes.at(slot));
}
void BattleView::pose(const CombatSetup& setup, unsigned slot, const std::string& name) {
    const auto& unit = setup.units.at(slot);
    if(!unit.ally && name != "idle") return;
    if(name == "retreat" || name == "ko") {
        attackWeaponElement.at(slot) = 0;
        attackWeaponTier.at(slot) = 0;
    } else if(name == "attack" || name == "combo") {
        if(unit.ally && !attackWeaponElement.at(slot))
            if(const auto mem = setup.traitsFor(slot).storedTacticMemory()) attackWeaponElement.at(slot) = mem->element;
    }
    modes[slot] = name;
    standingTicks[slot] = name == "standing" ? 1 : 0;
    frameIndices[slot] = signalCounts[slot] = 0;
    stopped[slot] = false;
    if(!unit.ally) {
        frameLibraries[slot] = enemyVisuals.at(unit.enemyId).sprite;
        frameIds[slot] = unit.enemyId;
        ticks[slot] = 255;
        return;
    }
    frameLibraries[slot] = characterLibraries.at(setup.party.at(slot).id);
    const auto& frames = animation(setup, slot).frames;
    if(frames.empty()) throw std::runtime_error("Empty combat pose");
    frameIds[slot] = frames.at(0).frame;
    ticks[slot] = frames.at(0).ticks;
}
void BattleView::begin(const CombatSetup& setup) {
    end();
    overlays.begin();
    openingActive = false;
    motions = {};
    standingTicks = {};
    clearNonBlockingVfx();
    soundRequests.clear();
    std::fill(atlas.begin(), atlas.end(), 0);
    palette = {};
    frameIds = {};
    frameLibraries = {};
    frameIndices = {};
    ticks = {};
    stopped = {};
    signalCounts = {};
    partyBrightness = 0;
    bannerKind = -1;
    currentLoot.reset();
    offsetX = {};
    offsetY = {};
    flash = {};
    flashWhite = {};
    flipX = {};
    hurtTicks = {};
    koTicks = {};
    hurtPending = {};
    hurtLanded = {};
    koPending = {};
    recoil = {};
    effects = {};
    modes.fill("idle");
    animPauseTicks = {};
    activeAttackFollowThrough = {};
    activeDash = {};
    guardLeaps = {};
    guardCounterHit = {};
    attackWeaponElement = {};
    attackWeaponTier = {};
    if(!art->backgrounds().count(setup.kind)) throw std::runtime_error("Battle background unresolved");
    activeBackgroundKind = setup.kind;
    backgroundOverrideKey.clear();
    loadBank(uiTilesKey, 0x100);
    loadBank(digitTilesKey, 0x7c0);
    // Palette rows: party, background, then the enemy row (shared colors, then each enemy's colors).
    const auto& bgPal = art->backgrounds().at(setup.kind).palette;
    for(unsigned i = 0; i < 16; ++i) {
        palette[i] = partyBasePalette[i];
        palette[16 + i] = bgPal[i];
    }
    for(unsigned i = 0; i < 10; ++i) palette[32 + i] = enemyBasePalette[i];
    for(unsigned i = 0; i < setup.clock.enemyCount; ++i) {
        const auto& entry = enemyVisuals.at(setup.units[i + 4].enemyId);
        for(size_t j = 0; j < entry.palette.size(); ++j) palette.at(32 + entry.paletteOffset + j) = entry.palette[j];
    }
    for(unsigned slot = 0; slot < 8; ++slot)
        if(setup.units[slot].active) pose(setup, slot, "idle");
}
std::array<int, 4> BattleView::bounds(const CombatSetup& setup, unsigned slot) const {
    const auto& unit = setup.units.at(slot);
    const auto* enemy = unit.ally ? nullptr : &enemyVisuals.at(unit.enemyId);
    return { int(setup.x[slot]), int(setup.y[slot]), unit.ally ? 32 : int(enemy->width),
             unit.ally ? 40 : int(enemy->height) };
}
std::array<int, 2> BattleView::targetCursorPosition(const CombatSetup& setup, unsigned slot) const {
    const auto box = bounds(setup, slot);
    if(setup.units.at(slot).ally)
        return { box[0] + offsetX[slot] + recoil[slot] - 12, box[1] + offsetY[slot] + box[3] - 16 };
    return { box[0] + (box[2] >> 1) + 4, box[1] + (box[3] >> 1) - 8 };
}
void BattleView::hurt(const CombatSetup&, unsigned slot, bool landed) {
    hurtPending.at(slot) = true;
    hurtLanded.at(slot) = landed;
}
void BattleView::hit(const CombatSetup& setup, unsigned slot, unsigned kind) {
    if(!kind || kind >= art->hits().size()) throw std::runtime_error("Unknown hit effect");
    const auto& entry = art->hits().at(kind);
    for(unsigned i = 0; i < entry.palette.size(); ++i) palette.at(51 + i) = entry.palette.at(i);
    auto box = bounds(setup, slot);
    auto& effect = effects.at(slot);
    effect = {};
    effect.active = true;
    effect.kind = kind;
    effect.library = hitLibraries.count(kind) ? hitLibraries.at(kind) : effectSpritesLibrary;
    effect.x = box[0] + offsetX[slot] + byteSigned(unsigned(box[2] / 2 - entry.x));
    effect.y = box[1] + offsetY[slot] + byteSigned(unsigned(box[3] / 2 - entry.y));
    effect.depth = box[1] + offsetY[slot] + (box[3] + 1);
    const auto& frames = entry.animation.frames;
    effect.frame = frames.at(0).frame;
    effect.ticks = frames.at(0).ticks;
}
BattleView::~BattleView() = default;

void BattleView::end() noexcept {
    overlays.end();
    clearNonBlockingVfx();
    if(skillPlayback) {
        skillPlayback->cancel();
        skillPlayback.reset();
    }
    soundRequests.clear();
}

bool BattleView::summonPreludeActive() const { return skillPlayback && skillPlayback->summonActive(); }
bool BattleView::skillEffectActive() const { return skillPlayback && skillPlayback->skillActive(); }
unsigned BattleView::activeSkillEffect() const { return skillPlayback ? skillPlayback->skillId(false) : 0; }
unsigned BattleView::activeItemEffect() const { return skillPlayback ? skillPlayback->skillId(true) : 0; }
unsigned BattleView::windowPosition() const { return skillPlayback ? skillPlayback->windowFlash.position() : 144; }

void BattleView::popup(const CombatSetup& setup, unsigned slot, uint64_t amount, unsigned kind,
                       std::optional<uint32_t> color) {
    auto box = bounds(setup, slot);
    box[1] += offsetY.at(slot);
    overlays.showPopup(slot, amount, kind, effects.at(slot).active, box, palette, color);
}
void BattleView::hpCostPopup(const CombatSetup& setup, unsigned slot, uint64_t amount) {
    popup(setup, slot, amount, 1, 0xff2424);
}
void BattleView::staggeredPopup(const CombatSetup& setup, unsigned slot, uint64_t amount, unsigned kind,
                                unsigned delayFrames, int offsetX, int offsetY) {
    auto box = bounds(setup, slot);
    box[1] += this->offsetY.at(slot);
    overlays.showStaggeredPopup(slot, amount, kind, delayFrames, offsetX, offsetY, box, palette, true);
}
void BattleView::startAfterimage(unsigned slot, unsigned layers, unsigned lagFrames, std::vector<uint8_t> alphas,
                                 unsigned fadeFrames, std::array<uint8_t, 3> tintRgb) {
    auto& state = afterimages.at(slot);
    state = {};
    state.active = layers > 0 && lagFrames > 0;
    state.layers = layers;
    state.lagFrames = lagFrames;
    state.fadeFrames = std::max(1u, fadeFrames);
    state.alphas = std::move(alphas);
    state.tintRgb = tintRgb;
}
void BattleView::stopAfterimage(unsigned slot, bool immediate) {
    auto& state = afterimages.at(slot);
    if(immediate) {
        state = {};
        return;
    }
    if(state.active) {
        state.active = false;
        state.fading = true;
        state.fadeRemaining = state.fadeFrames;
    }
}
void BattleView::triggerBattleShake(unsigned amplitude, unsigned frames) {
    if(!amplitude || !frames) return;
    battleShake.amplitude = amplitude;
    battleShake.ticks = frames;
    battleShake.offsetY = int(amplitude);
}
void BattleView::triggerTargetFlash(unsigned slot, unsigned frames, uint32_t rgbColor, uint8_t alpha) {
    if(!frames) return;
    targetFlashes.at(slot) = { frames, rgbColor, alpha };
}
void BattleView::spawnTransientVfx(TransientVfxSpec spec) {
    if(spec.duration) transientVfx.push_back({ std::move(spec), 0 });
}
void BattleView::showEnemyTraitNotice(const std::vector<unsigned>& glyphIds, unsigned durationFrames) {
    if(!durationFrames) return;
    enemyTraitFlash.ticks = durationFrames;
    enemyTraitFlash.count = unsigned(std::min<size_t>(4, glyphIds.size()));
    enemyTraitFlash.label.clear();
    enemyTraitFlash.glyphs.fill(0x3000);
    for(size_t i = 0; i < enemyTraitFlash.count; ++i) enemyTraitFlash.glyphs[i] = glyphIds[i] ? glyphIds[i] : 0x3000;
}
void BattleView::showEnemyTraitNotice(const std::string& utf8Name, unsigned durationFrames) {
    if(!durationFrames) return;
    std::vector<unsigned> glyphs;
    for(size_t i = 0; i < utf8Name.size() && glyphs.size() < 4;) {
        const uint8_t b0 = uint8_t(utf8Name[i]);
        uint32_t cp = 0x3000;
        if((b0 & 0x80u) == 0) {
            cp = b0;
            i += 1;
        } else if((b0 & 0xe0u) == 0xc0u && i + 1 < utf8Name.size()) {
            cp = ((b0 & 0x1fu) << 6) | (uint8_t(utf8Name[i + 1]) & 0x3fu);
            i += 2;
        } else if((b0 & 0xf0u) == 0xe0u && i + 2 < utf8Name.size()) {
            cp = ((b0 & 0x0fu) << 12) | ((uint8_t(utf8Name[i + 1]) & 0x3fu) << 6) | (uint8_t(utf8Name[i + 2]) & 0x3fu);
            i += 3;
        } else if((b0 & 0xf8u) == 0xf0u && i + 3 < utf8Name.size()) {
            cp = ((b0 & 0x07u) << 18) | ((uint8_t(utf8Name[i + 1]) & 0x3fu) << 12) |
                 ((uint8_t(utf8Name[i + 2]) & 0x3fu) << 6) | (uint8_t(utf8Name[i + 3]) & 0x3fu);
            i += 4;
        } else {
            ++i;
            continue;
        }
        glyphs.push_back(cp);
    }
    showEnemyTraitNotice(glyphs, durationFrames);
    enemyTraitFlash.label = utf8Name;
}
void BattleView::clearNonBlockingVfx() noexcept {
    afterimages = {};
    battleShake = {};
    targetFlashes = {};
    transientVfx.clear();
    enemyTraitFlash = {};
    lastInspectTraits.clear();
    weaponBreathTicks = 0;
    animPauseTicks = {};
    activeAttackFollowThrough = {};
    activeDash = {};
    guardLeaps = {};
    guardCounterHit = {};
    attackWeaponElement = {};
    attackWeaponTier = {};
}
void BattleView::stepNonBlockingVfx(const CombatSetup& setup) {
    ++weaponBreathTicks;
    if(battleShake.ticks) {
        --battleShake.ticks;
        if(!battleShake.ticks)
            battleShake.offsetY = 0;
        else {
            const int sign = (battleShake.ticks & 1) ? -1 : 1;
            const int decay = int((battleShake.amplitude * battleShake.ticks + battleShake.amplitude) /
                                  std::max(1u, battleShake.ticks + 1));
            battleShake.offsetY = sign * std::clamp(decay, 1, int(battleShake.amplitude));
        }
    }
    for(unsigned slot = 0; slot < 8; ++slot) {
        if(targetFlashes[slot].ticks) --targetFlashes[slot].ticks;
        auto& ai = afterimages[slot];
        if(ai.active) {
            const auto& unit = setup.units[slot];
            const unsigned height = unit.ally ? 40u : enemyVisuals.at(unit.enemyId).height;
            const int x = int(setup.x[slot]) + offsetX[slot] + recoil[slot];
            const int y = int(setup.y[slot]) + offsetY[slot];
            const int depth = y + height;
            ai.history.push_back({ frameIds[slot], x, y, depth, frameLibraries[slot] });
            const size_t cap = size_t(ai.layers * ai.lagFrames) + 4;
            if(ai.history.size() > cap)
                ai.history.erase(ai.history.begin(), ai.history.begin() + ptrdiff_t(ai.history.size() - cap));
        } else if(ai.fading) {
            if(ai.fadeRemaining) --ai.fadeRemaining;
            if(!ai.fadeRemaining) {
                ai.fading = false;
                ai.history.clear();
            }
        }
    }
    for(auto it = transientVfx.begin(); it != transientVfx.end();) {
        if(it->spec.delay) {
            --it->spec.delay;
            ++it;
            continue;
        }
        if(++it->age >= it->spec.duration)
            it = transientVfx.erase(it);
        else
            ++it;
    }
    if(enemyTraitFlash.ticks) --enemyTraitFlash.ticks;
}
void BattleView::castNotice(unsigned identity, bool item, bool enemy) {
    actionNotice(item ? art->itemNameGlyphs(identity) : art->skillNameGlyphs(identity), enemy);
}
void BattleView::criticalNotice(bool enemy) { actionNotice(art->criticalNotice(enemy), enemy); }
void BattleView::actionNotice(const std::vector<uint32_t>& glyphs, bool enemy) {
    bannerKind = enemy ? 1 : 0;
    for(unsigned i = 0; i < 4; ++i) loadNameGlyph(glyphs.at(i), 0x41b + i * 4, 2, 11);
}
void BattleView::loadNameGlyph(unsigned glyph, unsigned tile, unsigned ink, unsigned paper) {
    const auto& rows = content.dialogueGlyph(glyph ? glyph : 0x3000);
    for(unsigned t = 0; t < 4; ++t)
        for(unsigned y = 0; y < 8; ++y) {
            unsigned bits = rows[(t / 2) * 8 + y];
            for(unsigned x = 0; x < 8; ++x) {
                unsigned shift = 15 - ((t % 2) * 8 + x);
                atlas.at((tile + t) * tilePixelCount + y * 8 + x) = uint8_t((bits & (1u << shift)) ? ink : paper);
            }
        }
}
SoundCommand BattleView::attackSound(const CombatSetup& setup, unsigned slot) const {
    if(!setup.units.at(slot).ally) return content.soundCommand(SoundSignal::EnemyAttack);
    const auto* character = art->party(setup.party.at(slot).id);
    if(!character) throw std::runtime_error("Battle party art missing");
    return SoundCommand{ uint16_t(character->attackSound) };
}
bool BattleView::busy() const {
    if((skillPlayback && skillPlayback->active()) || overlays.hasPopups()) return true;
    for(unsigned i = 0; i < 8; ++i) {
        if(effects[i].active || hurtPending[i] || hurtTicks[i] || koPending[i] || koTicks[i]) return true;
        if(guardLeaps[i].phase != GuardLeapState::Phase::Inactive &&
           (guardLeaps[i].pendingCounter || guardLeaps[i].phase == GuardLeapState::Phase::Counter))
            return true;
    }
    return false;
}
BattleFeedback BattleView::feedback(BattleCue cue, const CombatSetup& setup, unsigned actor) const {
    bool reached = false;
    switch(cue) {
    case BattleCue::AttackSound: reached = signalCounts.at(actor) > 0; break;
    case BattleCue::AttackContact:
        if(signalCounts.at(actor) && (finishesAttackClip(setup, actor) || activeAttackFollowThrough.at(actor)))
            return BattleFeedback::FollowThrough;
        reached = signalCounts.at(actor) > 0;
        break;
    case BattleCue::AttackClipComplete:
        // A hit reaction can replace the attack pose before its last frame.
        if(modes.at(actor) != "attack" && modes.at(actor) != "combo") return BattleFeedback::Interrupted;
        reached = stopped.at(actor);
        break;
    case BattleCue::RecoilComplete: reached = !hurtPending.at(actor) && !hurtTicks.at(actor); break;
    case BattleCue::SkillImpact: reached = !skillEffectActive(); break;
    case BattleCue::EffectsComplete: reached = !busy(); break;
    }
    return reached ? BattleFeedback::Reached : BattleFeedback::Pending;
}
BattleMotionProgress BattleView::advanceMotion(BattleMotion motion, const CombatSetup& setup, unsigned actor) {
    auto& state = motions.at(actor);
    if(state.kind != motion) state = { motion, 0 };
    auto complete = [&] {
        state = {};
        return BattleMotionProgress::Complete;
    };
    switch(motion) {
    case BattleMotion::Leap: {
        if(activeDash[actor].active) {
            if(state.elapsed >= activeDash[actor].frames) {
                activeDash[actor].active = false;
                stopAfterimage(actor, false);
                return complete();
            }
            offsetX[actor] += activeDash[actor].stepX;
            ++state.elapsed;
            break;
        }
        const auto& leap = art->partyLeapY();
        if(state.elapsed == leap.size()) return complete();
        offsetX[actor] -= 2;
        offsetY[actor] += leap.at(state.elapsed++);
        break;
    }
    case BattleMotion::EnemyStrike:
        if(++state.elapsed % 4 == 0) flash[actor] = !flash[actor];
        if(state.elapsed == 32) {
            flash[actor] = false;
            return complete();
        }
        break;
    case BattleMotion::CastApproach:
        if(guardLeaps[actor].phase != GuardLeapState::Phase::Inactive) {
            guardLeaps[actor] = {};
            offsetX[actor] = offsetY[actor] = 0;
        }
        --offsetX[actor];
        if(++state.elapsed == 28) return complete();
        break;
    case BattleMotion::EnemyCast:
        if(state.elapsed == 29) {
            flash[actor] = flashWhite[actor] = flipX[actor] = false;
            return complete();
        }
        if(state.elapsed++ % 4 == 0) flash[actor] = !flash[actor];
        break;
    case BattleMotion::Retreat:
        ++offsetX[actor];
        if(++state.elapsed == 28) {
            offsetX[actor] = offsetY[actor] = 0;
            return complete();
        }
        break;
    case BattleMotion::EnemyDeparture:
        if(state.elapsed++ % 5 == 0) offsetX[actor] -= 3;
        if(state.elapsed == 21) return complete();
        break;
    case BattleMotion::EscapeRecoil:
        offsetX[actor] += (setup.units[actor].ally ? 3 : -3) * (state.elapsed < 4 ? 1 : -1);
        if(++state.elapsed == 8) return complete();
        break;
    case BattleMotion::SwitchOut: {
        const auto& leap = art->partyLeapY();
        if(state.elapsed == leap.size()) {
            flipX[actor] = false;
            return complete();
        }
        flipX[actor] = true;
        const int offscreenDelta = std::max(56, battleAreaWidth - int(setup.x.at(actor)));
        ++state.elapsed;
        offsetX[actor] = offscreenDelta * int(state.elapsed) / int(leap.size());
        offsetY[actor] += leap.at(state.elapsed - 1);
        break;
    }
    case BattleMotion::SwitchIn: {
        const auto& leap = art->partyLeapY();
        if(state.elapsed == leap.size()) {
            offsetX[actor] = offsetY[actor] = 0;
            return complete();
        }
        const int offscreenDelta = std::max(56, battleAreaWidth - int(setup.x.at(actor)));
        ++state.elapsed;
        offsetX[actor] = offscreenDelta * int(leap.size() - state.elapsed) / int(leap.size());
        offsetY[actor] += leap.at(state.elapsed - 1);
        break;
    }
    }
    return BattleMotionProgress::Moving;
}
void BattleView::cancelMotion(unsigned actor, bool returnToStart) {
    motions.at(actor) = {};
    if(returnToStart) offsetX[actor] = offsetY[actor] = 0;
    flash[actor] = flashWhite[actor] = flipX[actor] = false;
    animPauseTicks.at(actor) = 0;
    activeAttackFollowThrough.at(actor) = false;
    activeDash.at(actor) = {};
    guardLeaps.at(actor) = {};
    guardCounterHit.at(actor) = false;
    attackWeaponElement.at(actor) = 0;
}
void BattleView::resetCastPosition(unsigned actor) {
    motions.at(actor) = {};
    offsetX[actor] = 0;
}
void BattleView::prepareSwitchIn(const CombatSetup& setup, unsigned actor) {
    cancelMotion(actor, true);
    stopAfterimage(actor, true);
    hurtTicks.at(actor) = 0;
    hurtPending.at(actor) = false;
    hurtLanded.at(actor) = false;
    koPending.at(actor) = false;
    koTicks.at(actor) = 0;
    recoil.at(actor) = 0;
    attackWeaponTier.at(actor) = 0;
    attackWeaponElement.at(actor) = 0;
    pose(setup, actor, "idle");
    offsetX[actor] = std::max(56, battleAreaWidth - int(setup.x.at(actor)));
    offsetY[actor] = 0;
}
void BattleView::walkOff(const CombatSetup& setup) {
    for(unsigned i = 0; i < setup.clock.allyCount; ++i)
        if(!setup.units[i].outOfFight()) offsetX[i] += 3;
}
} // namespace tt
