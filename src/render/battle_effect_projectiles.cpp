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
void BattleView::EffectInstance::startProjectileEffect(const CombatSetup& setup, const BattleEffectDef& effect,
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
    if(family == Family::RockVolley) {
        const int allyColumn = 0, enemyColumn = battleAreaWidth / 2;
        int launch = setup.units[target].ally ? allyColumn : enemyColumn,
            destination = setup.units[target].ally ? enemyColumn : allyColumn;
        for(unsigned i = 0; i < 8; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = launch + place.at(0);
            p.y = 0;
            p.originX = destination + place.at(1);
            p.depth = p.originY = place.at(2);
            p.frame = place.at(3);
            p.period = place.at(4);
            p.countdown = place.at(5);
            p.hidden = true;
        }
        skillStage = SkillStage::RockDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::DrainStreams) {
        if(caster >= 8 || !setup.units[caster].active)
            throw std::runtime_error("Drain requires an explicit active caster");
        effectCaster = caster;
        auto b = view.bounds(setup, caster);
        effectAnchorX = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster] + b[2] / 2;
        effectAnchorY = int(setup.y[caster]) + view.offsetY[caster] + b[3] / 2;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i * 5];
            p.x = x + effect.placements.at(i).at(0);
            p.y = middle + effect.placements.at(i).at(1);
            p.depth = bottom + 1;
            p.delay = 1 + i * 12;
            p.hidden = true;
        }
        skillStage = SkillStage::DrainDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::ChargedProjectile || family == Family::ChargedGroup) {
        if(caster >= setup.clock.allyCount || !setup.units[caster].ally)
            throw std::runtime_error("Charged move requires an explicit party caster");
        effectCaster = caster;
        effectCasterId = setup.units[caster].ally ? setup.party.at(caster).id : 0;
        effectCasterHidden = false;
        auto b = view.bounds(setup, caster);
        auto& hero = particles[0];
        hero.x = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster];
        hero.y = int(setup.y[caster]) + view.offsetY[caster];
        hero.depth = hero.y + b[3];
        auto& flight = particles[1];
        bool fixed = effect.fixedDepth;
        flight.x = hero.x + b[2] / 2;
        flight.y = hero.y + (fixed ? b[3] / 2 : (b[3] + 2));
        flight.depth = fixed ? int(setup.y[target]) + view.offsetY[target] + (box[3] + 2) : flight.y;
        flight.originX = x;
        flight.originY = fixed ? middle : int(setup.y[target]) + view.offsetY[target] + (box[3] + 2);
        skillStage = SkillStage::ChargedDarken;
        paletteFade.begin(17, effect.blackBackground, 5, family == Family::ChargedGroup ? 3 : 2);
        return;
    }
    if(family == Family::AlternatingVolley) {
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used];
            p.x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + ((used & 1) ? box[2] + 16 : -16);
            p.y = int(setup.y[target]) + view.offsetY[target] - 16;
            p.depth = int(setup.y[target]) + view.offsetY[target] + (box[3] + 2);
            p.originX = x + place.at(1);
            p.originY = middle + place.at(2);
            p.delay = place.at(0);
            ++used;
        }
        effectTicks = used;
        skillStage = SkillStage::VolleyDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
}

bool BattleView::EffectInstance::stepProjectileEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::RockDarken) {
        if(!paletteFade.active()) skillStage = SkillStage::RockMoving;
        return true;
    }
    if(skillStage == SkillStage::RockMoving) {
        unsigned finished = 0;
        bool sounded = false;
        for(unsigned i = 0; i < 8; ++i) {
            auto& p = particles[i];
            if(p.motion == 0) {
                if(--p.period) continue;
                p.hidden = false;
                p.motion = 1;
                p.line.begin(p.originX, p.originY, p.countdown, true);
            }
            if(p.motion == 2) {
                ++finished;
                continue;
            }
            if(p.line.active()) continue;
            p.motion = 2;
            p.active = true;
            p.index = 0;
            p.stopped = false;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            effectSpritesRunning = true;
            sounded = true;
            if(!targetShake.active()) targetShake.begin(view.defaultTargetShake, uint8_t(5));
            for(unsigned copy = 0; copy < 4; ++copy) {
                const auto& place = effect.debris.at(copy);
                auto& debris = particles[8 + (7 - i) * 4 + copy];
                debris = {};
                debris.x = p.originX + place.at(0);
                debris.y = p.originY - 1 + place.at(1);
                debris.depth = p.originY - 1;
                debris.frame = place.at(2);
                debris.hidden = true;
                const auto& path = effect.trajectories.at(place.at(3));
                EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
                unsigned flags = place.at(4);
                debris.path.begin(std::move(clip), 2, 2, place.at(5), bool(flags & 2), bool(flags & 1));
                effectPathsRunning = true;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(finished == 8) skillStage = SkillStage::RockWait;
    } else if(skillStage == SkillStage::RockWait && !effectSpritesRunning && !effectPathsRunning &&
              !targetShake.active()) {
        skillStage = SkillStage::RockRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return true;
    }
    if(skillStage == SkillStage::RockRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::DrainDarken) {
        if(paletteFade.active()) return true;
        effectTint[effectCaster] = effectTint[effectTargets.front()] = true;
        paletteFlash.begin(effect.flashColors, true);
        effectTicks = 16;
        skillStage = SkillStage::DrainWait;
        return true;
    }
    if(skillStage == SkillStage::DrainWait) {
        if(--effectTicks) return true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i * 5];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage = SkillStage::DrainStreams;
    } else if(skillStage == SkillStage::DrainStreams) {
        unsigned finished = 0;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i * 5];
            if(p.delay) continue;
            if(!p.motion) {
                p.motion = 1;
                p.line.begin(effectAnchorX, effectAnchorY, 6, false);
                view.soundRequests.push_back(effectSound(effect.sound));
            } else if(!p.line.active())
                ++finished;
            else {
                for(unsigned tail = 4; tail > 0; --tail) {
                    particles[i * 5 + tail] = particles[i * 5 + tail - 1];
                    particles[i * 5 + tail].line.clear();
                }
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.index = 0;
                p.stopped = false;
                p.blink = false;
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
            }
        }
        if(finished == 3) skillStage = SkillStage::DrainFinish;
    } else if(skillStage == SkillStage::DrainFinish) {
        if(!effectSpritesRunning) {
            effectTicks = 8;
            skillStage = SkillStage::DrainHold;
            return true;
        }
    }
    if(skillStage == SkillStage::DrainHold) {
        if(--effectTicks) return true;
        effectTint = {};
        paletteFlash.clear();
        skillStage = SkillStage::DrainRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return true;
    }
    if(skillStage == SkillStage::DrainRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::ChargedDarken) {
        if(paletteFade.active()) return true;
        effectCasterHidden = true;
        skillStage = SkillStage::ChargedWindup;
        const auto& hero = requiredParty(*view.art, effectCasterId).clips;
        auto& p = particles[0];
        const auto& first = hero.at("charged").frames.at(0);
        p.library = view.frameLibraries.at(effectCaster);
        p.active = true;
        p.frame = first.frame;
        p.ticks = first.ticks;
    } else if(skillStage == SkillStage::ChargedWindup && !effectSpritesRunning) {
        if(family == Family::ChargedGroup) {
            skillStage = SkillStage::ChargedGroupTravel;
            auto b = view.bounds(setup, effectCaster);
            auto& hero = particles[0];
            int cx = hero.x + b[2] / 2, cy = hero.y + b[3] / 2, depth = hero.y + (b[3] + 2);
            for(unsigned i = 0; i < effectTargets.size(); ++i) {
                unsigned target = effectTargets[i];
                auto targetBox = view.bounds(setup, target);
                auto& p = particles[i + 1];
                p = {};
                p.x = cx;
                p.y = p.depth = depth;
                p.originX = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + targetBox[2] / 2;
                p.originY = int(setup.y[target]) + view.offsetY[target] + (targetBox[3] + 2);
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
                p.line.begin(p.originX, p.originY, 4, false);
            }
            for(unsigned i = 0; i < 5; ++i) {
                auto& p = particles[i + 5];
                p = {};
                p.x = cx + effect.placements.at(i).at(0);
                p.y = cy + effect.placements.at(i).at(1);
                p.depth = depth;
                p.delay = 1 + i * 5;
                p.hidden = true;
                p.active = true;
                const auto& first = effect.auraAnimation->frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
            }
            effectLinesRunning = effectSpritesRunning = true;
        } else {
            skillStage = SkillStage::ChargedTravel;
            auto& p = particles[1];
            p.active = true;
            p.stopped = false;
            p.index = 0;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.line.begin(p.originX, p.originY, 4, effect.fixedDepth);
            effectLinesRunning = effectSpritesRunning = true;
        }
    } else if(skillStage == SkillStage::ChargedTravel && !effectLinesRunning) {
        skillStage = SkillStage::ChargedImpact;
        effectSpritesRunning = true;
        const auto& first = effect.impactAnimation->frames.at(0);
        if(effect.fixedDepth) {
            const int x = particles[1].originX, y = particles[1].originY, depth = particles[1].depth;
            for(unsigned i = 0; i < 5; ++i) {
                const auto& place = effect.placements.at(i);
                auto& p = particles[i + 1];
                p = {};
                p.x = x + place.at(1);
                p.y = y + place.at(2);
                p.depth = depth;
                p.delay = place.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
            }
        } else {
            auto& p = particles[1];
            p.index = 0;
            p.stopped = false;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
            view.soundRequests.push_back(effectSound(effect.sound));
        }
    } else if(skillStage == SkillStage::ChargedImpact) {
        if(effect.fixedDepth)
            for(unsigned i = 1; i <= 5; ++i) {
                auto& p = particles[i];
                if(p.frame && !p.delay && !p.period) {
                    p.period = 1;
                    view.soundRequests.push_back(effectSound(effect.sound));
                }
            }
        if(!effectSpritesRunning) {
            effectCasterHidden = false;
            particles[0].frame = 0;
            skillStage = SkillStage::ChargedRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              1, 2);
            return true;
        }
    }
    if(skillStage == SkillStage::ChargedGroupTravel) {
        bool waiting = false, landed = false;
        for(unsigned i = 0; i < effectTargets.size(); ++i) {
            auto& p = particles[i + 1];
            if(p.motion) continue;
            waiting = true;
            if(p.line.active()) continue;
            p.motion = 1;
            p.active = true;
            p.stopped = false;
            p.index = 0;
            p.blink = false;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
            effectSpritesRunning = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!waiting) skillStage = SkillStage::ChargedGroupWait;
    } else if(skillStage == SkillStage::ChargedGroupWait && !effectSpritesRunning) {
        effectCasterHidden = false;
        particles[0].frame = 0;
        skillStage = SkillStage::ChargedRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 1,
                          3);
        return true;
    }
    if(skillStage == SkillStage::ChargedRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::VolleyDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::VolleyAnimation;
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            const auto& first = effect.animations.at(i & 1).frames.at(0);
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
    } else if(skillStage == SkillStage::VolleyAnimation) {
        bool any = false, landed = false;
        for(auto& p : particles) {
            if(!p.frame) continue;
            any = true;
            if(p.active) continue;
            if(p.motion == 0) {
                p.motion = 1;
                p.frame = effect.stageFrames.at(p.frame == effect.stageFrames.at(0) ? 2 : 4);
                p.line.begin(p.originX, p.originY, 7, true);
                effectLinesRunning = true;
                continue;
            }
            if(p.motion == 1) {
                if(p.line.active()) continue;
                p.motion = 2;
                p.frame = effect.stageFrames.at(p.frame == effect.stageFrames.at(2) ? 3 : 5);
                landed = true;
                if(!targetShake.active()) targetShake.begin(view.defaultTargetShake, uint8_t(1));
                p.period = 24;
                p.countdown = 16;
                continue;
            }
            if(p.period) {
                --p.period;
                continue;
            }
            if(!--p.countdown)
                p.frame = 0;
            else if(flickerEnabled)
                p.hidden = !p.hidden;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            skillStage = SkillStage::VolleyRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return true;
        }
    }
    if(skillStage == SkillStage::VolleyRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}
}
