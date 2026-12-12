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
void BattleView::EffectInstance::startSummonEffect(const CombatSetup& setup, const BattleEffectDef& effect,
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
    if(family == Family::SerpentScene) {
        setForegroundImage("skill_73/portrait");
        effectTicks = 15;
        effectAnchorX = 0;
        skillStage = SkillStage::SerpentReveal;
        return;
    }
    if(family == Family::IceQueen) {
        auto colors = effect.whiteColors;
        colors.resize(15);
        skillStage = SkillStage::QueenDarken;
        paletteFade.begin(17, colors, 5, 2);
        return;
    }
    if(family == Family::MonkScene) {
        auto colors = effect.brightColors;
        colors.resize(15);
        skillStage = SkillStage::MonkBrighten;
        paletteFade.begin(17, colors, 5, 2);
        return;
    }
}

bool BattleView::EffectInstance::stepSummonEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::SerpentReveal) {
        effectAnchorX -= 8;
        foregroundWipe.fill(effectAnchorX);
        if(--effectTicks) return true;
        paletteFade.begin(51,
                          effectSummonPrepared
                              ? std::vector<uint32_t>(preparedEffectPalette.begin() + 3, preparedEffectPalette.end())
                              : std::vector<uint32_t>(view.palette.begin() + 51, view.palette.end()),
                          8, 8);
        skillStage = SkillStage::SerpentEffectRestore;
        return true;
    }
    if(skillStage == SkillStage::SerpentEffectRestore) {
        if(paletteFade.active()) return true;
        columnScrollActive = true;
        backgroundColumns = {};
        effectTicks = 128;
        pulseCount = 1;
        effectAnchorY = 0;
        view.palette[0] = 0x00006d;
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.originY = p.depth = place.at(1);
            p.frame = place.at(2);
            p.delay = place.at(3);
            p.period = place.at(4);
            p.hidden = true;
        }
        paletteFade.begin(16, effect.whiteColors, 10, 3);
        skillStage = SkillStage::SerpentRise;
        view.soundRequests.push_back(effectSound(effect.sound));
        return true;
    }
    if(skillStage == SkillStage::SerpentRise || skillStage == SkillStage::SerpentBrighten) {
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(p.delay) {
                --p.delay;
                continue;
            }
            if(flickerEnabled) p.hidden = !p.hidden;
            p.y -= int(p.period);
            if(p.y <= 0) p.y = p.originY;
        }
        if(!--pulseCount) {
            pulseCount = 3;
            const auto& wave = effect.columnWave;
            for(unsigned i = 0; i < 16; ++i)
                backgroundColumns[i] = wave.at((effectAnchorY + int(i)) % int(wave.size()));
            effectAnchorY = (effectAnchorY + 1) % int(wave.size());
        }
        if(skillStage == SkillStage::SerpentRise && !--effectTicks) {
            paletteFade.begin(16, effect.brightColors, 10, 8);
            skillStage = SkillStage::SerpentBrighten;
            return true;
        }
        if(skillStage == SkillStage::SerpentBrighten && !paletteFade.active()) {
            columnScrollActive = false;
            backgroundColumns = {};
            view.palette[0] = 0;
            fg.clear();
            foregroundWipe = {};
            particles = {};
            for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
                effectTint[i] = true;
                partyHidden[i] = false;
            }
            auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
            colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());
            paletteFade.begin(16, colors, 12, 8);
            skillStage = SkillStage::SerpentRestore;
        }
        return true;
    }
    if(skillStage == SkillStage::SerpentRestore) {
        if(!paletteFade.active()) {
            effectTint = {};
            skillEffectRunning = false;
        }
        return true;
    }
    if(skillStage == SkillStage::QueenDarken) {
        if(paletteFade.active()) return true;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i];
            p.x = 256;
            p.y = 16;
            p.depth = 144;
            p.frame = effect.stageFrames.at(0);
            p.delay = 1 + i * 7;
            p.hidden = true;
        }
        skillStage = SkillStage::QueenApproach;
        return true;
    }
    if(skillStage == SkillStage::QueenApproach) {
        bool any = false;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i];
            if(p.motion) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            p.x -= 4;
            if(p.x <= 176) {
                p.motion = 1;
                if(i) p.frame = 0;
            } else if(i)
                p.hidden = !p.hidden;
        }
        if(any) return true;
        effectScenePalette = view.palette;
        paletteFade.begin(16, effect.whiteColors, 10, 8);
        skillStage = SkillStage::QueenWhite;
        return true;
    }
    if(skillStage == SkillStage::QueenWhite) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_72/portrait");
        fg.tileRepeat = true;
        effectAnchorX = 0;
        effectTicks = 48;
        pulseCount = 64;
        windowFlash.begin();
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 8, 8);
        skillStage = SkillStage::QueenSlide;
        view.soundRequests.push_back(effectSound(effect.sound));
        return true;
    }
    if(skillStage == SkillStage::QueenSlide) {
        if(effectTicks) {
            if(!--effectTicks) windowFlash.requestStop();
        }
        if(!effectTicks) {
            effectAnchorX -= 4;
            if(pulseCount && !--pulseCount) paletteFade.begin(16, effect.brightColors, 10, 8);
        }
        effectAnchorX -= 4;
        foregroundWipe.fill(effectAnchorX);
        if(paletteFade.active() || pulseCount) return true;
        fg.clear();
        foregroundWipe = {};
        particles[0].frame = 0;
        for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
            effectTint[i] = true;
            partyHidden[i] = false;
        }
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        const auto& bgPal = view.art->backgrounds().at(setup.kind).palette;
        for(unsigned i = 0; i < 16; ++i) colors[i] = bgPal[i];
        colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());
        paletteFade.begin(16, colors, 8, 8);
        skillStage = SkillStage::QueenRestore;
        return true;
    }
    if(skillStage == SkillStage::QueenRestore) {
        if(!paletteFade.active()) {
            effectTint = {};
            skillEffectRunning = false;
        }
        return true;
    }
    if(family == Family::MonkScene && lineReveal.active()) {
        lineReveal.step();
        for(unsigned i = 0; i < 144; ++i) foregroundWipe[i] = lineReveal.values()[i];
    }
    if(skillStage == SkillStage::MonkBrighten) {
        if(paletteFade.active()) return true;
        setForegroundImage("skill_70/portrait");
        auto& p = particles[0];
        p.x = 144;
        p.y = 104;
        p.depth = 144;
        p.frame = effect.stageFrames.at(2);
        lineReveal.begin(96, 16);
        skillStage = SkillStage::MonkReveal;
        return true;
    }
    if(skillStage == SkillStage::MonkReveal) {
        if(lineReveal.active()) return true;
        foregroundWipe.fill(256);
        foregroundVertical = 0;
        effectTicks = 4;
        skillStage = SkillStage::MonkRise;
        return true;
    }
    if(skillStage == SkillStage::MonkRise) {
        foregroundVertical -= 8;
        if(--effectTicks) return true;
        auto& p = particles[0];
        p.x = 144;
        p.y = 56;
        p.depth = 144;
        p.frame = effect.stageFrames.at(0);
        p.period = 24;
        p.countdown = 24;
        targetShake.begin(view.defaultTargetShake, uint8_t(6));
        skillStage = SkillStage::MonkHold;
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage == SkillStage::MonkHold) {
        auto& p = particles[0];
        if(p.period) {
            --p.period;
            return true;
        }
        p.hidden = !p.hidden;
        if(--p.countdown) return true;
        particles = {};
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& particle = particles[i];
            particle.x = place.at(0);
            particle.y = 0;
            particle.depth = particle.originY = place.at(1);
            particle.frame = effect.stageFrames.at(1);
            particle.delay = place.at(2);
            particle.countdown = place.at(3);
            particle.hidden = true;
        }
        skillStage = SkillStage::MonkFall;
        return true;
    }
    if(skillStage == SkillStage::MonkFall) {
        bool any = false, sounded = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(!p.frame || p.motion) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            p.y += 6;
            if(p.y < p.originY) continue;
            p.y = p.originY;
            p.motion = 1;
            sounded = true;
            if(!targetShake.active()) targetShake.begin(view.defaultTargetShake);
            const auto& path = requiredTrajectory(effect.trajectory, "trajectory");
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 2, 2, 0, bool(p.countdown & 2), bool(p.countdown & 1));
            effectPathsRunning = true;
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) skillStage = SkillStage::MonkPaths;
    } else if(skillStage == SkillStage::MonkPaths && !effectPathsRunning) {
        targetShake.requestStop();
        paletteFade.begin(51, std::vector<uint32_t>(13, 0xffffff), 8, 5);
        skillStage = SkillStage::MonkParticleWhite;
        return true;
    }
    if(skillStage == SkillStage::MonkParticleWhite) {
        if(paletteFade.active()) return true;
        paletteFade.begin(16, effect.brightColors, 8, 8);
        skillStage = SkillStage::MonkSceneWhite;
        return true;
    }
    if(skillStage == SkillStage::MonkSceneWhite) {
        if(paletteFade.active()) return true;
        fg.clear();
        for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
            effectTint[i] = true;
            partyHidden[i] = false;
        }
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());

        paletteFade.begin(16, colors, 8, 8);
        skillStage = SkillStage::MonkRestore;
        return true;
    }
    if(skillStage == SkillStage::MonkRestore) {
        if(!paletteFade.active()) {
            effectTint = {};
            skillEffectRunning = false;
        }
        return true;
    }
    return false;
}

void BattleView::EffectInstance::startSummon(const CombatSetup& setup, unsigned skill,
                                             const std::vector<unsigned>& targets, unsigned caster) {
    effectCaster = caster;
    summonSkillId = skill;
    summonTargets = targets;
    if(!setup.units[caster].ally) {
        summonStage = SummonStage::PrepareSkill;
        return;
    }
    effectTint[caster] = true;
    for(unsigned i = 0; i < 16; ++i) view.palette[48 + i] = view.partyBasePalette[i];
    summonStage = SummonStage::Loading;
}

void BattleView::EffectInstance::stepSummonPrelude(const CombatSetup& setup) {
    const auto& prelude = view.art->summonPrelude();
    auto animate = [&] {
        bool any = false;
        for(unsigned i = 0; i < 8; ++i) {
            auto& p = particles[i];
            if(!p.active) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            const auto& clip = i ? prelude.moteAnimation
                                 : (summonStage == SummonStage::Exit ? prelude.exitAnimation : prelude.dropAnimation);
            advanceBattleAnimation(clip, p.index, p.ticks, p.frame, p.stopped);
            if(p.stopped) {
                p.active = false;
                if(clip.clearOnStop) p.frame = 0;
            }
        }
        effectSpritesRunning = any;
    };
    if(summonStage >= SummonStage::PrepareSkill) {
        const auto& effect = (*view.art->skillEffect(summonSkillId));
        const auto& formPal = *view.art->summonForm(summonSkillId);
        if(summonStage == SummonStage::PrepareSkill) {
            preparedEffectPalette = {};
            for(unsigned i = 0; i < 13; ++i) preparedEffectPalette[3 + i] = effect.palette[i];
            summonStage = SummonStage::LoadSkill;
            return;
        }
        if(summonStage == SummonStage::LoadSkill) {
            summonStage = SummonStage::PrepareForm;
            return;
        }
        if(summonStage == SummonStage::PrepareForm) {
            view.palette[48] = view.palette[49] = view.palette[50] = 0;
            for(unsigned i = 0; i < 13; ++i) view.palette[51 + i] = formPal[i];
            summonStage = SummonStage::LoadForm;
            return;
        }
        if(summonStage == SummonStage::LoadForm) {
            summonStage = SummonStage::FinishPrepare;
            return;
        }
        if(summonStage == SummonStage::FinishPrepare) {
            summonStage = SummonStage::Ready;
            return;
        }
        unsigned skill = summonSkillId, caster = effectCaster;
        auto selected = summonTargets;
        summonStage = SummonStage::Inactive;
        summonSkillId = 0;
        startEffect(setup, effect, skill, selected, false, caster, true);
        return;
    }
    if(summonStage == SummonStage::Loading) {
        summonStage = SummonStage::Loaded;
        return;
    }
    if(summonStage == SummonStage::Loaded) {
        auto b = view.bounds(setup, effectCaster);
        auto& p = particles[0];
        p.x = int(setup.x[effectCaster]) + view.offsetX[effectCaster] + view.recoil[effectCaster] + b[2] / 2;
        p.y = 0;
        p.depth = int(setup.y[effectCaster]) + view.offsetY[effectCaster] + (b[3] + 2);
        const auto& first = prelude.dropAnimation.frames.at(0);
        p.frame = first.frame;
        p.ticks = first.ticks;
        summonStage = SummonStage::Descending;
        return;
    }
    if(flickerEnabled) particles[0].hidden = !particles[0].hidden;
    if(summonStage == SummonStage::Descending) {
        auto& p = particles[0];
        p.y += 12;
        if(p.y >= p.depth) {
            p.y = p.depth;
            p.active = true;
            effectSpritesRunning = true;
            summonStage = SummonStage::LandAnimation;
        } else
            return;
    } else if(summonStage == SummonStage::LandAnimation && !effectSpritesRunning) {
        auto b = view.bounds(setup, effectCaster);
        int x = int(setup.x[effectCaster]) + view.offsetX[effectCaster] + view.recoil[effectCaster] + b[2] / 2,
            y = int(setup.y[effectCaster]) + view.offsetY[effectCaster] + b[3] / 2,
            z = int(setup.y[effectCaster]) + view.offsetY[effectCaster] + (b[3] + 2);
        const auto& first = prelude.moteAnimation.frames.at(0);
        for(unsigned i = 0; i < 7; ++i) {
            const auto& place = prelude.placements.at(i);
            auto& p = particles[i + 1];
            p.x = x + place.at(0);
            p.y = y + place.at(1);
            p.depth = z + place.at(2);
            p.hidden = true;
            p.active = true;
            p.delay = 1 + i * 7;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
        summonStage = SummonStage::Motes;
    } else if(summonStage == SummonStage::Motes) {
        bool any = false;
        for(unsigned i = 1; i < 8; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.hidden) continue;
            p.y -= 8;
            if(p.y <= -8) {
                p.frame = 0;
                p.active = false;
            }
        }
        if(!any) {
            paletteFade.begin(49, std::vector<uint32_t>(15, 0xffffff), 2, 10);
            summonStage = SummonStage::Brighten;
        }
    } else if(summonStage == SummonStage::Brighten) {
        if(!paletteFade.active())
            summonStage = SummonStage::Rise;
        else {
            animate();
            return;
        }
    }
    if(summonStage == SummonStage::Rise) {
        view.offsetY[effectCaster] -= 16;
        if(int(setup.y[effectCaster]) + view.offsetY[effectCaster] <= -40) {
            partyHidden[effectCaster] = true;
            view.offsetY[effectCaster] = 0;
            auto& p = particles[0];
            const auto& first = prelude.exitAnimation.frames.at(0);
            p.index = 0;
            p.stopped = false;
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.active = true;
            effectSpritesRunning = true;
            summonStage = SummonStage::Exit;
        }
    } else if(summonStage == SummonStage::Exit && !effectSpritesRunning) {
        for(unsigned i = 0; i < setup.clock.allyCount; ++i) partyHidden[i] = true;
        summonStage = summonSkillId ? SummonStage::PrepareSkill : SummonStage::Inactive;
        return;
    }
    animate();
}
}
