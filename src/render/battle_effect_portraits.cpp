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
void BattleView::EffectInstance::startPortraitsEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                                                      const std::vector<unsigned>& selected) {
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
    if(family == Family::WindPortrait) {
        skillStage = SkillStage::WindPortraitDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::SummonPortrait) {
        skillStage = SkillStage::PortraitDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 5);
        return;
    }
    if(family == Family::SummonScene) {
        effectAnchorX = setup.units[target].ally ? 1 : 0;
        skillStage = SkillStage::SceneDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
}

bool BattleView::EffectInstance::stepPortraitsEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::WindPortraitDarken) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_71/portrait");
        effectTicks = 1;
        pulseCount = 0;
        skillStage = SkillStage::WindPortraitReveal;
        return true;
    }
    if(skillStage == SkillStage::WindPortraitReveal) {
        if(--effectTicks) return true;
        effectTicks = 4;
        bool any = false;
        for(unsigned i = 0; i < 104; ++i) {
            unsigned delay = i / 8 + 1 + i % 8;
            if(pulseCount < delay) {
                any = true;
                if(pulseCount + 1 == delay) foregroundWipe[8 + i] = 256;
            }
        }
        ++pulseCount;
        if(any) return true;
        const auto& first = effect.animation.frames.at(0);
        const auto& path = requiredTrajectory(effect.trajectory, "trajectory");
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.delay = place.at(2);
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.active = p.hidden = true;
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 3, 3, uint8_t(p.delay));
        }
        effectSpritesRunning = effectPathsRunning = true;
        skillStage = SkillStage::WindPortraitMotes;
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage == SkillStage::WindPortraitMotes && !effectSpritesRunning && !effectPathsRunning) {
        skillStage = SkillStage::WindPortraitBlack;
        paletteFade.begin(16, std::vector<uint32_t>(32, 0), 6, 4);
        return true;
    } else if(skillStage == SkillStage::WindPortraitBlack && !paletteFade.active()) {
        skillStage = SkillStage::WindPortraitWhite;
        paletteFade.begin(16, std::vector<uint32_t>(48, 0), 6, 8);
        return true;
    } else if(skillStage == SkillStage::WindPortraitWhite && !paletteFade.active()) {
        fg.clear();
        foregroundWipe = {};
        for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
            effectTint[i] = true;
            partyHidden[i] = false;
        }
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());

        paletteFade.begin(16, colors, 6, 8);
        skillStage = SkillStage::WindPortraitRestore;
        return true;
    }
    if(skillStage == SkillStage::WindPortraitRestore) {
        if(!paletteFade.active()) {
            effectTint = {};
            skillEffectRunning = false;
        }
        return true;
    }
    if(skillStage == SkillStage::PortraitDarken) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_66/portrait");
        skillStage = SkillStage::PortraitReveal;
        paletteFade.begin(51, effect.revealColors, 10, 8);
        return true;
    }
    if(skillStage == SkillStage::PortraitReveal) {
        if(paletteFade.active()) return true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.delay = place.at(2);
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
        targetShake.begin(view.defaultTargetShake);
        skillStage = SkillStage::PortraitImpacts;
    } else if(skillStage == SkillStage::PortraitImpacts) {
        bool sounded = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                sounded = true;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!effectSpritesRunning) {
            targetShake.requestStop();
            skillStage = SkillStage::PortraitSlide;
            effectTicks = 9;
            pulseCount = 0;
            return true;
        }
    } else if(skillStage == SkillStage::PortraitSlide) {
        pulseCount += 8;
        foregroundWipe.fill(int(pulseCount));
        if(!--effectTicks) {
            fg.clear();
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
        }
        return true;
    }
    if(skillStage == SkillStage::SceneDarken) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_65/curtain");
        effectTicks = 0;
        skillStage = SkillStage::SceneReveal;
        return true;
    }
    if(skillStage == SkillStage::SceneReveal) {
        foregroundWipe[8 + effectTicks] = foregroundWipe[8 + 127 - effectTicks] = 256;
        effectTicks += 2;
        if(effectTicks == 128) {
            effectTicks = 16;
            skillStage = SkillStage::SceneWait;
        }
        return true;
    }
    if(skillStage == SkillStage::SceneWait) {
        if(--effectTicks) return true;
        for(unsigned i = 0; i < 16; ++i) effectRestoreColors[i] = effectBasePalette[16 + i];
        effectScenePalette = view.palette;
        if(effectSummonPrepared)
            for(unsigned i = 0; i < 16; ++i) effectScenePalette[48 + i] = preparedEffectPalette[i];
        skillStage = SkillStage::SceneBrighten;
        paletteFade.begin(16, effect.brightColors, 6, 8);
        return true;
    }
    if(skillStage == SkillStage::SceneBrighten) {
        if(paletteFade.active()) return true;
        fg.clear();
        foregroundWipe = {};
        windowFlash.begin();
        targetShake.begin(view.defaultTargetShake);
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 11; ++i) {
            auto& p = particles[i];
            p.x = effect.placements.at(i).at(0);
            p.y = p.depth = effect.placements.at(i).at(1);
            p.delay = 24 + i * 10;
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
        effectTicks = 20;
        pulseCount = 0;
        pulseOn = false;
        skillStage = SkillStage::SceneFrames;
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 3, 8);
    } else if(skillStage == SkillStage::SceneFrames) {
        for(unsigned i = 0; i < 11; ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        }
        if(!pulseOn && !paletteFade.active()) {
            for(unsigned i = 0; i < 15; ++i) effectRestoreColors[i] = view.palette[17 + i];
            palettePulse.begin(17, std::vector<uint32_t>(15, 0xffffff), 1, 6, 6);
            pulseOn = true;
        }
        if(!--effectTicks) {
            effectTicks = 24;
            if(pulseCount == 5) {
                fg.clear();
                targetShake.requestStop();
                windowFlash.requestStop();
                palettePulse.requestStop();
                skillStage = SkillStage::SceneFinish;
            } else
                setForegroundImage("skill_65/scene_" + std::to_string(pulseCount++));
        }
    } else if(skillStage == SkillStage::SceneFinish && !effectSpritesRunning && !palettePulse.active()) {
        if(!effectAnchorX) {
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
            return true;
        }
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          effect.hasRestoreCycles ? effect.restoreCycles : 3u);
        return true;
    }
    return false;
}
}
