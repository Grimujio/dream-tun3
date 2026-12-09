#include "battle_effect_common.hpp"
#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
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
void BattleView::EffectInstance::startStatusEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                                                   const std::vector<unsigned>& selected) {
    const unsigned target = selected.front();
    auto box = view.bounds(setup, target);
    const int x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + box[2] / 2;
    const int middle = int(setup.y[target]) + view.offsetY[target] + box[3] / 2;
    const int bottom = int(setup.y[target]) + view.offsetY[target] + ((box[3] + 1) & 255);
    (void)target;
    (void)box;
    (void)x;
    (void)middle;
    (void)bottom;
    if(family == Family::FrostPulse) {
        effectAnchorX = x;
        effectAnchorY = middle;
        effectTicks = bottom + 1;
        skillStage = SkillStage::FrostDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::PoisonMist) {
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1);
            p.y = p.depth = place.at(2);
            p.hidden = true;
        }
        effectTicks = used;
        foregroundScroll.begin(effect.lineScroll);
        for(unsigned i = 0; i < 13; ++i) effectRestoreColors[i] = view.palette[51 + i];
        for(unsigned i = 51; i < 64; ++i) view.palette[i] = 0x242424;
        skillStage = SkillStage::PoisonDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 8);
        return;
    }
    if(family == Family::SustainedQuake) {
        skillStage = SkillStage::QuakeDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::StaggeredTempest) {
        const bool relative = effect.relative;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1) + (relative ? x : 0);
            p.y = place.at(2) + (relative ? bottom + 1 : 0);
            p.depth = relative ? bottom + 1 + place.at(3) : p.y;
        }
        effectTicks = used;
        skillStage = SkillStage::TempestDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
}

bool BattleView::EffectInstance::stepStatusEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::FrostDarken) {
        if(paletteFade.active()) return true;
        for(unsigned i = 0; i < 15; ++i) {
            effectRestoreColors[i] = view.palette[49 + i];
            view.palette[49 + i] = effectBasePalette[33 + i];
        }
        effectTint[effectTargets.front()] = true;
        pulseCount = 7;
        pulseOn = false;
        skillStage = SkillStage::FrostPulse;
        return true;
    }
    if(skillStage == SkillStage::FrostPulse) {
        if(paletteFade.active()) return true;
        if(!--pulseCount) {
            view.palette[49] = view.palette[50] = 0;
            for(unsigned i = 0; i < 13; ++i) view.palette[51 + i] = effect.palette[i];
            effectTint = {};
            auto& p = particles[0];
            p.x = effectAnchorX;
            p.y = effectAnchorY;
            p.depth = int(effectTicks);
            p.frame = effect.frame;
            p.period = 32;
            p.countdown = 16;
            view.soundRequests.push_back(effectSound(effect.sound));
            skillStage = SkillStage::FrostHold;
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
    if(skillStage == SkillStage::FrostHold) {
        auto& p = particles[0];
        if(p.period && --p.period) return true;
        if(!--p.countdown) {
            p.frame = 0;
            skillStage = SkillStage::FrostRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        } else if(flickerEnabled)
            p.hidden = !p.hidden;
        return true;
    }
    if(skillStage == SkillStage::FrostRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(family == Family::PoisonMist) foregroundScroll.step();
    if(skillStage == SkillStage::PoisonDarken) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_25/overlay");
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage = SkillStage::PoisonParticles;
        paletteFade.begin(51, paletteWords(effect.palette), 6, 8);
    } else if(skillStage == SkillStage::PoisonParticles) {
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!paletteFade.active() && !effectSpritesRunning) {
            auto colors = effect.blackBackground;
            colors.resize(13);
            skillStage = SkillStage::PoisonFadeSprites;
            paletteFade.begin(51, colors, 3, 8);
            return true;
        }
    }
    if(skillStage == SkillStage::PoisonFadeSprites) {
        if(!paletteFade.active()) {
            fg.clear();
            foregroundScroll.clear();
            foregroundWipe = {};
            foregroundVertical = 0;
            backgroundColumns = {};
            columnScrollActive = false;
            skyTrailsClosing = false;
            windowFlash.clear();
            lineReveal.clear();
            skillStage = SkillStage::PoisonRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 8);
        }
        return true;
    }
    if(skillStage == SkillStage::PoisonRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::QuakeDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::QuakeShake;
        targetShake.begin(view.defaultTargetShake, uint8_t(effect.cycles));
        view.soundRequests.push_back(effectSound(effect.sound));
        return true;
    }
    if(skillStage == SkillStage::QuakeShake) {
        if(!targetShake.active()) {
            skillStage = SkillStage::QuakeRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        }
        return true;
    }
    if(skillStage == SkillStage::QuakeRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::TempestDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::TempestAnimation;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        targetShake.begin(view.defaultTargetShake);
        for(unsigned i = 0; i < 15; ++i) effectRestoreColors[i] = view.palette[17 + i];
        palettePulse.begin(17, effect.pulseColors, 2, 4, 3);
        if(const auto sound = effectSound(effect.startSound); sound != PsgCommand{})
            view.soundRequests.push_back(sound);
    } else if(skillStage == SkillStage::TempestAnimation) {
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!effectSpritesRunning) {
            targetShake.requestStop();
            palettePulse.requestStop();
            skillStage = SkillStage::TempestWait;
            return true;
        }
    }
    if(skillStage == SkillStage::TempestWait) {
        if(!palettePulse.active()) {
            skillStage = SkillStage::TempestRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              5, 3);
        }
        return true;
    }
    if(skillStage == SkillStage::TempestRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}
}