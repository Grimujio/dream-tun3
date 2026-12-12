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
void BattleView::EffectInstance::startElementEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                                                    const std::vector<unsigned>& selected, bool summonPrepared) {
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
    if(family == Family::RowStorm) {
        effectScenePalette = view.palette;
        if(summonPrepared)
            for(unsigned i = 0; i < 16; ++i) effectScenePalette[48 + i] = preparedEffectPalette[i];
        skillStage = SkillStage::StormDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family == Family::IceVeil) {
        effectAnchorX = setup.units[target].ally ? 1 : 0;
        skillStage = SkillStage::IceBrighten;
        paletteFade.begin(16, effect.brightColors, 6, 8);
        return;
    }
    if(family == Family::SnowField) {
        effectAnchorX = setup.units[target].ally ? battleAreaWidth / 2 : 0;
        for(unsigned i = 0; i < 15; ++i) view.palette[33 + i] = view.palette[49 + i];
        for(auto slot : selected) effectTint[slot] = true;
        paletteFlash.begin(effect.flashColors, true);
        view.soundRequests.push_back(effectSound(effect.sound));
        skillStage = SkillStage::SnowDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family == Family::WindField) {
        effectAnchorX = setup.units[target].ally ? 1 : -1;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            p.x = effectAnchorX > 0 ? -8 : 264;
            p.y = effect.placements.at(i).at(0);
            p.depth = 224;
            p.delay = 1 + i * 6;
            p.period = effect.placements.at(i).at(1);
            p.hidden = true;
        }
        unsigned used = 20;
        for(auto slot : selected) {
            auto b = view.bounds(setup, slot);
            for(unsigned i = 0; i < 3; ++i) {
                auto& p = particles.at(used++);
                p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2 -
                      effectAnchorX * effect.slashes.at(i).at(0);
                p.y = int(setup.y[slot]) + view.offsetY[slot] + b[3] / 2 + effect.slashes.at(i).at(1);
                p.depth = int(setup.y[slot]) + view.offsetY[slot] + (b[3] + 2);
                p.period = 80 + i * 10;
                p.countdown = 16;
                p.hidden = true;
            }
        }
        effectTicks = used;
        skillStage = SkillStage::WindDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
}

bool BattleView::EffectInstance::stepElementEffect(const CombatSetup& setup, uint8_t raster) {
    const auto& effect = *definition;
    (void)setup;
    if(family == Family::RowStorm) {
        if(rowShearActive)
            for(unsigned row = 0; row < 18; ++row)
                for(unsigned line = 0; line < 8; ++line)
                    foregroundWipe[row * 8 + line] =
                        uint16_t(foregroundWipe[row * 8 + line] + effect.rowDeltas.at(row));
        if(rowShearActive) {
            bool sounded = false;
            for(unsigned i = 0; i < 28; ++i) {
                auto& p = particles[i];
                if(p.frame && !p.delay && !p.period) {
                    p.period = 1;
                    sounded = true;
                }
            }
            if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        }
    }
    if(skillStage == SkillStage::StormDarken) {
        if(paletteFade.active()) return true;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i];
            p.x = 224;
            p.y = -52;
            p.depth = 144;
            p.frame = effect.stageFrames.at(0);
            const auto& path = effect.trajectories.at(i ? 1 : 0);
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 2, 2, uint8_t(1 + i * 10), true, false);
        }
        effectPathsRunning = true;
        skillStage = SkillStage::StormPaths;
        return true;
    }
    if(skillStage == SkillStage::StormPaths) {
        if(effectPathsRunning) return true;
        setForegroundImage("skill_68/middle");
        effectTicks = 15;
        pulseCount = 2;
        skillStage = SkillStage::StormRow;
    }
    if(skillStage == SkillStage::StormRow) {
        fg.clipLeft = effectTicks * 8;
        fg.clipRight = (effectTicks + pulseCount) * 8;
        pulseCount += 2;
        if(effectTicks-- == 0) {
            fg.fillRightSolid = true;
            fg.rightSolidKey = "skill_68/solid";
            effectTicks = 71;
            auto colors = effect.brightColors;
            colors.resize(32);
            paletteFade.begin(16, colors, 9, 8);
            skillStage = SkillStage::StormReveal;
        }
        return true;
    }
    if(skillStage == SkillStage::StormReveal) {
        foregroundWipe[effectTicks] = foregroundWipe[143 - effectTicks] = 256;
        if(effectTicks-- == 0) {
            for(unsigned i = 48; i < 64; ++i) view.palette[i] = 0xffffff;
            skillStage = SkillStage::StormBrightenWait;
        }
        return true;
    }
    if(skillStage == SkillStage::StormBrightenWait) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_68/field");
        foregroundWipe = {};
        rowShearActive = true;
        const auto& formPal = *view.art->summonForm(effectSkill);
        for(unsigned i = 0; i < 13; ++i) view.palette[19 + i] = effectSummonPrepared ? formPal[i] : effect.palette[i];
        particles = {};
        for(unsigned i = 0; i < 28; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.angle = place.at(2);
            p.delay = place.at(3);
            p.active = true;
            p.hidden = true;
            const auto& first = effect.animations.at(p.angle).frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
        effectTicks = 96;
        skillStage = SkillStage::StormField;
        paletteFade.begin(32, std::vector<uint32_t>(effectScenePalette.begin() + 32, effectScenePalette.end()), 2, 8);
    } else if(skillStage == SkillStage::StormField && !paletteFade.active()) {
        // The pulse retains these thirteen colors for the next effect too.
        // Loading a summon palette does not overwrite that retained history.
        for(unsigned i = 0; i < 13; ++i) effectRestoreColors[i] = view.palette[51 + i];
        palettePulse.begin(51, std::vector<uint32_t>(13, 0xffffff), 1, 6, 6);
        skillStage = SkillStage::StormPulse;
    } else if(skillStage == SkillStage::StormPulse) {
        if(!--effectTicks) {
            palettePulse.requestStop();
            skillStage = SkillStage::StormPulseStop;
        }
    } else if(skillStage == SkillStage::StormPulseStop && !palettePulse.active()) {
        skillStage = SkillStage::StormWhiteExit;
        paletteFade.begin(16, effect.brightColors, 10, 8);
    } else if(skillStage == SkillStage::StormWhiteExit && !paletteFade.active() && !effectSpritesRunning) {
        fg.clear();
        foregroundWipe = {};
        rowShearActive = false;
        effectTint = {};
        partyHidden = {};
        skillStage = SkillStage::StormRestore;
        paletteFade.begin(16, std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48), 10,
                          8);
        return true;
    }
    if(skillStage == SkillStage::StormRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(family == Family::IceVeil && backgroundScroll.active()) backgroundScroll.step();
    if(skillStage == SkillStage::IceBrighten) {
        if(paletteFade.active()) return true;
        view.backgroundOverrideKey = "skill_67/reveal";
        backgroundRepeat = false;
        setForegroundImage("skill_67/solid", 128, 128);
        fg.tileRepeat = true;
        fg.invertClip = true;
        effectTicks = 3;
        pulseCount = 15;
        skillStage = SkillStage::IceReveal;
        return true;
    }
    if(skillStage == SkillStage::IceReveal) {
        if(--effectTicks) return true;
        effectTicks = 4;
        fg.clipLeft = pulseCount * 8;
        fg.clipRight = (32 - pulseCount) * 8;
        if(pulseCount-- == 0) {
            setForegroundImage("skill_67/veil");
            view.backgroundOverrideKey.clear();
            backgroundRepeat = true;
            effectScenePalette = effectBasePalette;
            fadeToSaved = true;
            skillStage = SkillStage::IceSavedTint;
            paletteFade.begin(17, effect.pinkColors, 1, 3);
        }
        return true;
    }
    if(skillStage == SkillStage::IceSavedTint) {
        if(paletteFade.active()) return true;
        fadeToSaved = false;
        effectTicks = 58;
        skillStage = SkillStage::IceWait;
        backgroundScroll.begin(effect.lineScroll);
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.begin() + 48),
                          6, 8);
        return true;
    }
    if(skillStage == SkillStage::IceWait) {
        if(--effectTicks) return true;
        skillStage = SkillStage::IceCover;
        effectTicks = 0;
        paletteFade.begin(51, std::vector<uint32_t>(13, 0xffffff), 8, 8);
        return true;
    }
    if(skillStage == SkillStage::IceCover) {
        foregroundWipe[effectTicks] = foregroundWipe[143 - effectTicks] = 256;
        if(++effectTicks == 72) {
            fg.clear();
            const auto& formPal = *view.art->summonForm(effectSkill);
            for(unsigned i = 0; i < 13; ++i)
                view.palette[51 + i] = effectSummonPrepared ? formPal[i] : effect.palette[i];
            for(unsigned i = 0; i < 20; ++i) {
                const auto& place = effect.placements.at(i);
                auto& p = particles[i];
                p.x = place.at(0);
                p.depth = p.originY = place.at(1);
                p.y = 16;
                p.frame = effect.stageFrames.at(0);
                p.delay = place.at(2);
                p.hidden = true;
            }
            skillStage = SkillStage::IceFall;
        }
        return true;
    }
    if(skillStage == SkillStage::IceFall) {
        unsigned lastActive = 0;
        bool sounded = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            lastActive = 0;
            if(p.motion) continue;
            lastActive = 255;
            if(p.delay) {
                if(!--p.delay) p.hidden = false;
                continue;
            }
            p.y += 16;
            if(p.y < p.originY) continue;
            p.y = p.originY;
            p.motion = 1;
            p.active = true;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            auto& splash = particles[39 - i];
            splash.x = p.x;
            splash.y = p.y;
            splash.depth = p.depth + 1;
            splash.active = true;
            const auto& clip = effect.splashAnimation->frames.at(0);
            splash.frame = clip.frame;
            splash.ticks = clip.ticks;
            if(!targetShake.active()) targetShake.begin(view.defaultTargetShake);
            sounded = true;
            effectSpritesRunning = true;
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!lastActive) skillStage = SkillStage::IceFinish;
    } else if(skillStage == SkillStage::IceFinish && !effectSpritesRunning) {
        targetShake.requestStop();
        if(!effectAnchorX) {
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
            return true;
        }
        backgroundScroll.clear();
        foregroundWipe = {};
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          3);
        return true;
    }
    if(skillStage == SkillStage::SnowDarken || skillStage == SkillStage::SnowImpacts) {
        if(!effectTicks) {
            for(unsigned i = 0; i < 30; ++i) {
                const auto& place = effect.snowflakes.at(i);
                auto& p = particles[i];
                p.x = p.originX = place.at(0);
                p.y = p.originY = place.at(1);
                p.period = place.at(2);
                p.countdown = place.at(3);
                p.frame = place.at(4);
                p.delay = place.at(5);
                p.depth = 224;
                p.hidden = true;
            }
            effectTicks = 1;
        } else
            for(unsigned i = 0; i < 30; ++i) {
                auto& p = particles[i];
                if(p.delay) {
                    if(--p.delay) continue;
                    p.hidden = false;
                }
                unsigned delta = p.period + p.motion;
                p.motion = delta & 15;
                p.x = moveEffectCoordinate(p.x, delta >> 4);
                if(p.x >= 0 && p.x < 256) {
                    p.y = moveEffectCoordinate(p.y, p.countdown);
                    if(p.y >= 0 && p.y < 144) continue;
                }
                p.delay = (raster & 15) + 1;
                p.hidden = true;
                const auto& offset = effect.resetOffsets.at(p.delay);
                p.x = moveEffectCoordinate(p.originX, offset.at(0));
                p.y = moveEffectCoordinate(p.originY, offset.at(1));
            }
    }
    if(skillStage == SkillStage::SnowDarken) {
        if(paletteFade.active()) return true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 10; ++i) {
            auto& p = particles[30 + i];
            p.x = effectAnchorX + effect.placements.at(i).at(0);
            p.y = p.depth = effect.placements.at(i).at(1);
            p.delay = 1 + i * 12;
            p.hidden = true;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage = SkillStage::SnowImpacts;
        effectSpritesRunning = true;
    } else if(skillStage == SkillStage::SnowImpacts && !effectSpritesRunning) {
        for(unsigned i = 0; i < 30; ++i) particles[i] = {};
        for(unsigned i = 0; i < 15; ++i) view.palette[33 + i] = effectBasePalette[33 + i];
        effectTint = {};
        paletteFlash.clear();
        skillStage = SkillStage::SnowRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          3);
        return true;
    }
    if(skillStage == SkillStage::SnowRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::WindDarken) {
        if(paletteFade.active()) return true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        for(unsigned i = 20; i < effectTicks; ++i) particles[i].frame = effect.stageFrames.at(0);
        skillStage = SkillStage::WindTravel;
    } else if(skillStage == SkillStage::WindTravel || skillStage == SkillStage::WindHold) {
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(p.delay) continue;
            p.x += effectAnchorX * int(p.period);
            if(effectAnchorX > 0 ? p.x >= 264 : p.x <= -8) p.x = effectAnchorX > 0 ? -8 : 264;
        }
        if(skillStage == SkillStage::WindTravel) {
            bool any = false, sounded = false;
            for(unsigned i = 20; i < effectTicks; ++i) {
                auto& p = particles[i];
                if(!p.frame) continue;
                any = true;
                if(p.period) {
                    if(--p.period) continue;
                    p.hidden = false;
                    sounded = true;
                }
                p.x += effectAnchorX * 12;
                if(!--p.countdown) p.frame = 0;
            }
            if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
            if(!any) {
                skillStage = SkillStage::WindHold;
                pulseCount = 8;
            }
        } else if(!--pulseCount) {
            particles = {};
            skillStage = SkillStage::WindRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return true;
        }
    }
    if(skillStage == SkillStage::WindRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}
}
