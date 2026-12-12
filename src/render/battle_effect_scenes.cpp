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
void BattleView::EffectInstance::startScenesEffect(const CombatSetup& setup, const BattleEffectDef& effect,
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
    if(family == Family::SwordServant) {
        skillStage = SkillStage::SwordDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::SkyFigure) {
        skillStage = SkillStage::SkyDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
}

bool BattleView::EffectInstance::stepScenesEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::SwordDarken) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_74/portrait");
        effectTicks = 0;
        skillStage = SkillStage::SwordReveal;
        return true;
    }
    if(skillStage == SkillStage::SwordReveal) {
        if(effectTicks < 112) {
            foregroundWipe[8 + effectTicks++] = 256;
            return true;
        }
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = 0;
            p.depth = p.originY = place.at(1);
            p.frame = effect.stageFrames.at(0);
            p.delay = 1 + i * 6;
            p.hidden = true;
        }
        skillStage = SkillStage::SwordFall;
        return true;
    }
    if(skillStage == SkillStage::SwordFall) {
        bool any = false, sounded = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            if(!p.motion) {
                p.y += 8;
                if(p.y < p.originY) continue;
                p.y = p.originY;
                p.frame = effect.stageFrames.at(1);
                p.motion = 1;
                if(!targetShake.active()) targetShake.begin(view.defaultTargetShake);
            } else if(p.motion == 1) {
                p.motion = 2;
                p.frame = effect.stageFrames.at(2);
            } else if(p.motion == 2) {
                p.motion = 3;
                p.active = true;
                const auto& first = effect.animation.frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
                sounded = true;
                if(!paletteBurst.active())
                    for(unsigned color = 0; color < 15; ++color) effectRestoreColors[color] = view.palette[17 + color];
                paletteBurst.begin(17, effect.brightColors, 1, 5);
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            targetShake.requestStop();
            effectTicks = 112;
            skillStage = SkillStage::SwordHide;
            return true;
        }
    }
    if(skillStage == SkillStage::SwordHide) {
        if(effectTicks) {
            foregroundWipe[8 + --effectTicks] = 0;
            return true;
        }
        fg.clear();
        foregroundWipe = {};
        for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
        effectTicks = 1;
        skillStage = SkillStage::SceneRebuild;
        return true;
    }
    if(family == Family::SkyFigure && skillStage != SkillStage::SkyDarken) {
        bool any = false;
        for(unsigned i = 1; i <= 30; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            p.y -= 8;
            if(p.y <= 0) {
                if(skyTrailsClosing)
                    p.frame = 0;
                else
                    p.y = p.originY;
            }
        }
        if(skyTrailsClosing && !any) pulseOn = true;
    }
    if(skillStage == SkillStage::SkyDarken) {
        if(paletteFade.active()) return true;
        auto& main = particles[0];
        main.x = 200;
        main.y = -52;
        main.depth = 112;
        main.frame = effect.stageFrames.at(0);
        main.period = 1;
        for(unsigned group = 0; group < 10; ++group)
            for(unsigned copy = 0; copy < 3; ++copy) {
                const auto& place = effect.placements.at(group);
                auto& p = particles[1 + group * 3 + copy];
                p.x = place.at(0);
                p.y = p.depth = p.originY = place.at(1);
                p.frame = place.at(2 + copy);
                p.delay = 1 + group * 6 + copy * 6;
                p.hidden = true;
            }
        skillStage = SkillStage::SkyDescend;
        return true;
    }
    if(skillStage == SkillStage::SkyDescend) {
        auto& main = particles[0];
        if(--main.period) return true;
        main.period = 2;
        if(++main.y < 64) return true;
        main.y = 64;
        main.period = 1;
        main.countdown = 35;
        main.motion = 0;
        main.originX = 31;
        effectScenePalette = view.palette;
        windowFlash.begin();
        paletteFade.begin(16, effect.brightColors, 14, 8);
        skillStage = SkillStage::SkyRows;
        view.soundRequests.push_back(effectSound(effect.sound));
        return true;
    }
    if(skillStage == SkillStage::SkyRows) {
        auto& main = particles[0];
        if(!--main.period) {
            if(!--main.countdown) {
                main.frame = 0;
                skillStage = SkillStage::SkyBrightenWait;
                return true;
            }
            main.period = 4;
            const unsigned val = effect.rowPattern.at(main.motion++);
            if(fg.mode != ForegroundLayer::Mode::SkyRows) {
                fg.clear();
                fg.mode = ForegroundLayer::Mode::SkyRows;
            }
            fg.rowKeys[unsigned(main.originX)] = "skill_69/row_" + std::to_string(val);
            main.originX = (main.originX + 31) % 32;
        }
        foregroundVertical = int16_t(uint16_t(foregroundVertical - 2));
        return true;
    }
    if(skillStage == SkillStage::SkyBrightenWait) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_69/portrait", 0, 256);
        foregroundVertical = 0;
        effectTicks = 64;
        pulseCount = 0;
        pulseOn = false;
        skillStage = SkillStage::SkySlide;
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 8, 8);
        return true;
    }
    if(skillStage == SkillStage::SkySlide) {
        foregroundVertical = int16_t(uint16_t(foregroundVertical + 12));
        if(--effectTicks) return true;
        effectTicks = 6;
        ++pulseCount;
        fg.clipLeft = pulseCount * 8;
        fg.clipRight = (32 - pulseCount) * 8;
        if(pulseCount == 16) {
            fg.clear();
            skyTrailsClosing = true;
            skillStage = SkillStage::SkyTrails;
        }
        return true;
    }
    if(skillStage == SkillStage::SkyTrails) {
        if(!pulseOn) return true;
        for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
        effectTicks = 1;
        skillStage = SkillStage::SceneRebuild;
        return true;
    }
    return false;
}
}
