#include "battle_effect_common.hpp"
#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "battle_render_common.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
using battle_effect::effectSound;
using battle_effect::paletteWords;
using battle_effect::requiredClip;
using battle_effect::requiredParty;
using battle_effect::requiredTrajectory;
void BattleView::EffectInstance::startSupportEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                                                    const std::vector<unsigned>& selected, unsigned caster) {
    const unsigned target = selected.front();
    auto box = view.bounds(setup, target);
    const int x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + box[2] / 2;
    const int middle = int(setup.y[target]) + view.offsetY[target] + box[3] / 2;
    const int bottom = int(setup.y[target]) + view.offsetY[target] + (box[3] + 1);
    (void)target;
    (void)box;
    (void)x;
    (void)middle;
    (void)bottom;
    (void)caster;
    if(family == Family::Inspection) {
        if(caster >= setup.clock.allyCount) throw std::runtime_error("Inspection requires an explicit party caster");
        effectCaster = caster;
        effectCasterId = setup.units[caster].ally ? setup.party.at(caster).id : 0;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used];
            p.x = x + place.at(0);
            p.y = bottom + 1 + place.at(1);
            p.library = view.characterLibraries.at(effectCasterId);
            p.frame = requiredParty(*view.art, effectCasterId).inspectionFrames.at(place.at(2));
            p.depth = bottom + 1 + place.at(3);
            p.delay = 1 + 6 * used++;
            p.countdown = 10;
            p.hidden = true;
        }
        skillStage = SkillStage::InspectDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 4);
        return;
    }
    if(family == Family::StatOrbits) {
        effectAnchorX = x;
        effectAnchorY = middle;
        particles[0].depth = particles[1].depth = particles[2].depth = particles[3].depth =
            int(setup.y[target]) + view.offsetY[target] + (box[3] + 2);
        skillStage = SkillStage::UtilityDarken;
        paletteFade.begin(17, effect.blackBackground, 2, 2);
        return;
    }
    if(family == Family::GroupHealing) {
        const unsigned first = setup.units[target].ally ? 0 : 4,
                       count = first ? setup.clock.enemyCount : setup.clock.allyCount;
        effectTargets.clear();
        unsigned used = 0;
        for(unsigned slot = first; slot < first + count; ++slot)
            if(setup.units[slot].active && view.frameIds[slot]) {
                effectTargets.push_back(slot);
                auto b = view.bounds(setup, slot);
                auto& p = particles[used++];
                p.frame = effect.frame;
                p.recolor = true;
                p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2;
                p.y = int(setup.y[slot]) + view.offsetY[slot] + b[3];
                p.depth = int(setup.y[slot]) + view.offsetY[slot] + (b[3] - 1);
            }
        skillStage = SkillStage::GroupFade;
        paletteFade.begin(48, std::vector<uint32_t>(view.partyBasePalette.begin(), view.partyBasePalette.end()), 12, 8);
        return;
    }
    if(family == Family::Revival) {
        skillStage = SkillStage::ReviveDarken;
        effectAnchorX = x;
        effectAnchorY = int(setup.y[target]) + view.offsetY[target] + (box[3] + 2);
        paletteFade.begin(17, effect.blackBackground, 5, 4);
        return;
    }
    const bool healing = family == Family::HealingMotes;
    const auto& frames = effect.animation.frames;
    for(unsigned i = 0; i < effect.placements.size(); ++i) {
        const auto& placement = effect.placements.at(i);
        auto& particle = particles[i];
        particle.active = true;
        particle.delay = placement.at(0);
        if(healing) {
            particle.x = x;
            particle.y = int(setup.y[target]) + view.offsetY[target] - 16;
            particle.depth = bottom + placement.at(2);
            particle.period = particle.countdown = placement.at(1);
        } else {
            particle.x = x + placement.at(1);
            particle.y = middle + placement.at(2);
            particle.depth = bottom;
        }
        particle.frame = frames.at(0).frame;
        particle.ticks = frames.at(0).ticks;
    }
    view.soundRequests.push_back(effectSound(effect.sound));
}

bool BattleView::EffectInstance::stepSupportEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::InspectDarken) {
        if(!paletteFade.active()) skillStage = SkillStage::InspectClones;
        return true;
    }
    if(skillStage == SkillStage::InspectClones) {
        bool any = false;
        for(auto& p : particles) {
            if(!p.frame) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
            if(!--p.countdown) p.frame = 0;
        }
        if(!any) skillStage = SkillStage::InspectInfo;
        return true;
    }
    if(skillStage == SkillStage::InspectInfo) {
        inspectPanel(setup, effect);
        effectTicks = 96;
        skillStage = SkillStage::InspectWait;
        return true;
    }
    if(skillStage == SkillStage::InspectWait) {
        if(!--effectTicks) {
            fg.clear();
            skillStage = SkillStage::InspectRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
        }
        return true;
    }
    if(skillStage == SkillStage::InspectRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::UtilityDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::UtilityOrbit;
        bool down = effect.mode == 0;
        auto& center = particles[0];
        center.active = true;
        center.x = effectAnchorX;
        center.y = effectAnchorY;
        const auto& first = effect.animation.frames.at(0);
        center.frame = first.frame;
        center.ticks = first.ticks;
        auto& carrier = particles[1];
        carrier.active = true;
        carrier.x = effectAnchorX;
        carrier.y = down ? -12 : effectAnchorY;
        carrier.originY = down ? effectAnchorY : -12;
        carrier.frame = effect.carrierAnimation->frames.at(0).frame;
        carrier.ticks = effect.carrierAnimation->frames.at(0).ticks;
        carrier.countdown = 10;
        for(unsigned i = 0; i < 2; ++i) {
            auto& p = particles[i + 2];
            p.frame = effect.orbitFrames.at(i);
            p.x = effectAnchorX + (i ? -20 : 20);
            p.y = carrier.y;
            p.angle = uint16_t(i ? 180 : 0);
        }
    } else if(skillStage == SkillStage::UtilityOrbit) {
        auto& carrier = particles[1];
        bool up = effect.mode != 0;
        if(carrier.countdown) --carrier.countdown;
        if(!carrier.countdown) {
            carrier.countdown = 2;
            carrier.y += up ? -1 : 1;
            if(up ? carrier.originY >= carrier.y : carrier.originY < carrier.y) {
                particles = {};
                for(unsigned i = 0; i < 15; ++i) view.palette[49 + i] = view.palette[33 + i];
                effectTint[effectTargets.front()] = true;
                pulseCount = 7;
                pulseOn = false;
                skillStage = SkillStage::UtilityPulse;
                view.soundRequests.push_back(effectSound(effect.sound));
                return true;
            }
        }
        for(unsigned i = 0; i < 2; ++i) {
            auto& p = particles[i + 2];
            int angle = int(p.angle) + (i ? -8 : 8);
            if(angle < 0)
                angle += 360;
            else if(angle >= 360)
                angle -= 360;
            p.angle = uint16_t(angle);
            const auto xy = effectOrbit(view.orbitSine, p.angle, 20);
            p.x = moveEffectCoordinate(carrier.x, xy[0]);
            p.y = moveEffectCoordinate(carrier.y, xy[1]);
        }
    }
    if(skillStage == SkillStage::UtilityPulse) {
        if(paletteFade.active()) return true;
        if(!--pulseCount) {
            effectTint = {};
            skillStage = SkillStage::UtilityRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              2, 2);
        } else {
            pulseOn = !pulseOn;
            paletteFade.begin(
                50,
                pulseOn ? effect.pulseColors
                        : std::vector<uint32_t>(effectBasePalette.begin() + 34, effectBasePalette.begin() + 48),
                2, 7);
        }
        return true;
    }
    if(skillStage == SkillStage::UtilityRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}

void BattleView::EffectInstance::inspectPanel(const CombatSetup& setup, const BattleEffectDef& effect) {
    const unsigned targetSlot = effectTargets.front();
    const auto& unit = setup.units.at(targetSlot);
    for(const auto& entry : effect.panelFonts) view.loadNameGlyph(entry.at(0), entry.at(1), 2, 0);
    view.loadNameGlyph(effect.elements.at(unit.type), 0x518, 2, 0);
    fg.clear();
    fg.mode = ForegroundLayer::Mode::Inspection;
    fg.inspectTextTiles.assign(64 * 32, TileCell{});
    // Static panel text tiles: 体力 (0x500..0x507 at x=6..9), 法力 (0x508..0x50f at x=15..18), 属性+元素 (0x510..0x51b
    // at x=24..27,29..30)
    const auto putChar = [&](unsigned col, unsigned tileBase) {
        fg.inspectTextTiles[1 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 0), 0, false, false, true };
        fg.inspectTextTiles[1 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 1), 0, false, false, true };
        fg.inspectTextTiles[2 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 2), 0, false, false, true };
        fg.inspectTextTiles[2 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 3), 0, false, false, true };
    };
    putChar(6, 0x500);
    putChar(8, 0x504);
    putChar(15, 0x508);
    putChar(17, 0x50c);
    putChar(24, 0x510);
    putChar(26, 0x514);
    putChar(29, 0x518);
    // Colons at tile columns 10, 19, 28 (pixel x = 80, 152, 224)
    fg.inspectGlyphs.push_back({ 80, "skill_29/colon" });
    fg.inspectGlyphs.push_back({ 152, "skill_29/colon" });
    fg.inspectGlyphs.push_back({ 224, "skill_29/colon" });
    const auto& hidden = effect.hiddenEnemies;
    const bool secret = std::find(hidden.begin(), hidden.end(), int(unit.enemyId)) != hidden.end();
    for(size_t field = 0; field < inspectionNumberLeft.size(); ++field) {
        const auto text = inspectionNumberText(field ? unit.mp : unit.hp, secret);
        if(text.size() * 8 > inspectionNumberWidth) {
            fg.inspectNumberRows[field] = compactInspectionNumber(text);
            continue;
        }
        for(size_t digit = 0; digit < text.size(); ++digit) {
            std::string key =
                text[digit] == '?' ? "skill_29/digit_unknown" : std::string("skill_29/digit_") + text[digit];
            fg.inspectGlyphs.push_back({ inspectionNumberLeft[field] + unsigned(digit) * 8, std::move(key) });
        }
    }
    const auto& traits = setup.traitsFor(targetSlot);
    const auto catalog = view.content.combatCatalog();
    std::string label;
    unsigned count = 0;
    for(const uint16_t tid : traits.bindings()) {
        if(count >= 3) break;
        if(const auto* def = catalog ? catalog->trait(tid) : nullptr) {
            if(def->name.empty()) continue;
            if(!label.empty()) label += "、";
            label += def->name;
            ++count;
        }
    }
    if(label.empty())
        label = "无特性";
    else if(traits.sealed())
        label += "（封）";
    view.lastInspectTraits = label;
    std::vector<unsigned> glyphs;
    for(size_t i = 0; i < label.size() && glyphs.size() < 12;) {
        const uint8_t b0 = uint8_t(label[i]);
        uint32_t cp = 0x3000;
        if((b0 & 0x80u) == 0) {
            cp = b0;
            i += 1;
        } else if((b0 & 0xe0u) == 0xc0u && i + 1 < label.size()) {
            cp = ((b0 & 0x1fu) << 6) | (uint8_t(label[i + 1]) & 0x3fu);
            i += 2;
        } else if((b0 & 0xf0u) == 0xe0u && i + 2 < label.size()) {
            cp = ((b0 & 0x0fu) << 12) | ((uint8_t(label[i + 1]) & 0x3fu) << 6) | (uint8_t(label[i + 2]) & 0x3fu);
            i += 3;
        } else if((b0 & 0xf8u) == 0xf0u && i + 3 < label.size()) {
            cp = ((b0 & 0x07u) << 18) | ((uint8_t(label[i + 1]) & 0x3fu) << 12) |
                 ((uint8_t(label[i + 2]) & 0x3fu) << 6) | (uint8_t(label[i + 3]) & 0x3fu);
            i += 4;
        } else {
            ++i;
            continue;
        }
        glyphs.push_back(cp);
    }
    for(size_t i = 0; i < glyphs.size(); ++i) {
        const unsigned tileBase = 0x520 + unsigned(i) * 4;
        view.loadNameGlyph(glyphs[i], tileBase, 2, 0);
        const unsigned col = 6 + unsigned(i) * 2;
        fg.inspectTextTiles[3 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 0), 0, false, false, true };
        fg.inspectTextTiles[3 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 1), 0, false, false, true };
        fg.inspectTextTiles[4 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 2), 0, false, false, true };
        fg.inspectTextTiles[4 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 3), 0, false, false, true };
    }
}
void BattleView::EffectInstance::stepRecoveryOrbit(const CombatSetup&, uint8_t) {
    const auto& effect = *definition;
    bool newOrbit = false;
    if(skillStage == SkillStage::ItemDarken) {
        if(paletteFade.active()) return;
        skillStage = SkillStage::ItemOrbit;
        newOrbit = true;
        auto& center = particles[0];
        center.frame = effect.frame;
        center.x = effectAnchorX;
        center.y = center.depth = effectAnchorY;
        const auto& frames = effect.animation.frames;
        for(unsigned i = 0; i < effect.placements.size(); ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i + 1];
            p.active = true;
            p.delay = place.at(3);
            p.hidden = true;
            p.x = p.originX = effectAnchorX + place.at(0);
            p.y = p.originY = effectAnchorY + place.at(1);
            p.depth = effectAnchorY + place.at(2);
            p.frame = frames.at(0).frame;
            p.ticks = frames.at(0).ticks;
        }
        paletteCycle.begin(52, 7, 1);
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage == SkillStage::ItemOrbit && !newOrbit) {
        bool any = false;
        for(unsigned i = 1; i <= 7; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.delay) continue;
            const auto xy = effectOrbit(view.orbitSine, p.angle, 8);
            p.x = moveEffectCoordinate(p.originX, xy[0]);
            p.y = moveEffectCoordinate(p.originY, xy[1]);
            p.angle = uint16_t(p.angle + 30);
        }
        if(!any) {
            particles[0].frame = 0;
            paletteCycle.clear();
            skillStage = SkillStage::ItemRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return;
        }
    }
    if(skillStage == SkillStage::ItemRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return;
    }
    advanceParticles();
}

void BattleView::EffectInstance::stepGroupHealing(const CombatSetup&, uint8_t) {
    const auto& effect = *definition;
    if(skillStage == SkillStage::GroupFade) {
        if(!paletteFade.active()) {
            for(auto& particle : particles) particle.recolor = false;
            for(auto slot : effectTargets) effectTint[slot] = true;
            paletteFlash.begin(effect.flashColors);
            view.soundRequests.push_back(effectSound(effect.sound));
            skillStage = SkillStage::GroupFlash;
        }
        return;
    }
    if(skillStage == SkillStage::GroupFlash) {
        if(!paletteFlash.active()) {
            for(auto& particle : particles) particle.frame = 0;
            effectTint = {};
            skillEffectRunning = false;
        }
        return;
    }
}

void BattleView::EffectInstance::stepRevival(const CombatSetup&, uint8_t) {
    const auto& effect = *definition;
    if(skillStage == SkillStage::ReviveDarken) {
        if(paletteFade.active()) return;
        skillStage = SkillStage::ReviveAnimation;
        auto& p = particles[0];
        p.active = true;
        p.x = effectAnchorX;
        p.y = p.depth = effectAnchorY;
        p.frame = effect.animation.frames.at(0).frame;
        p.ticks = effect.animation.frames.at(0).ticks;
        view.soundRequests.push_back(effectSound(effect.sound));
    } else if(skillStage == SkillStage::ReviveAnimation && !effectSpritesRunning) {
        for(unsigned i = 0; i < 16; ++i) view.palette[48 + i] = view.partyBasePalette[i];
        effectTint[effectTargets.front()] = true;
        pulseCount = 9;
        pulseOn = false;
        skillStage = SkillStage::RevivePulse;
        return;
    }
    if(skillStage == SkillStage::RevivePulse) {
        if(paletteFade.active()) return;
        if(!--pulseCount) {
            skillStage = SkillStage::ReviveRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
        } else {
            pulseOn = !pulseOn;
            paletteFade.begin(49, { effect.pulseColors.at(pulseOn ? 0 : 1) }, 1, 6);
        }
        return;
    }
    if(skillStage == SkillStage::ReviveRestore) {
        if(!paletteFade.active()) {
            effectTint = {};
            skillEffectRunning = false;
        }
        return;
    }
    advanceParticles();
}

void BattleView::EffectInstance::stepParticles(const CombatSetup&, uint8_t) {
    const auto& effect = *definition;
    const bool healing = family == Family::HealingMotes;
    const bool motionFrame = healing ? (effectTicks++ % 2) == 0 : false;
    // The callback observes the previous frame's particle controller before animation advances.
    if(skillStage == SkillStage::Particles && !effectSpritesRunning && (!healing || motionFrame)) {
        skillEffectRunning = false;
        return;
    }
    if(healing && motionFrame) {
        const auto& path = effect.motionY;
        for(unsigned i = 0; i < particles.size(); ++i) {
            auto& particle = particles[i];
            if(!particle.active || particle.delay) continue;
            if(particle.motion < 17 && !--particle.countdown) {
                particle.countdown = particle.period;
                particle.x += (i & 1) ? 1 : -1;
            }
            const unsigned dy = path.at(particle.motion);
            if(dy) {
                particle.y += int(dy);
                ++particle.motion;
            } else {
                particle.active = false;
                particle.frame = 0;
            }
        }
    }
    advanceParticles();
}

}
