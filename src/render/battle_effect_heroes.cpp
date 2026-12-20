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
void BattleView::EffectInstance::startHeroesEffect(const CombatSetup& setup, const BattleEffectDef& effect,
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
    if(family == Family::HeroDive) {
        if(caster >= setup.clock.allyCount) {
            skillEffectRunning = false;
            return;
        }
        effectCaster = caster;
        effectCasterId = setup.units[caster].ally ? setup.party.at(caster).id : 0;
        effectAnchorX = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster];
        effectAnchorY = view.offsetY[caster];
        auto& p = particles[0];
        p.originX = x;
        p.originY = bottom + 1;
        skillStage = SkillStage::DiveDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::SevenOrbs) {
        if(caster >= setup.clock.allyCount) {
            skillEffectRunning = false;
            return;
        }
        auto b = view.bounds(setup, caster);
        effectAnchorX = x;
        effectAnchorY = middle;
        effectTicks = bottom + 1;
        int cx = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster] + b[2] / 2,
            cy = int(setup.y[caster]) + view.offsetY[caster] + (b[3] + 2);
        for(unsigned i = 0; i < 7; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = cx + place.at(0);
            p.y = cy;
            p.depth = cy + place.at(1);
            p.delay = place.at(2);
            p.countdown = place.at(3);
            p.hidden = true;
        }
        skillStage = SkillStage::OrbsDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::HeroFlare) {
        if(caster >= setup.clock.allyCount) {
            skillEffectRunning = false;
            return;
        }
        effectCaster = caster;
        effectCasterId = setup.units[caster].ally ? setup.party.at(caster).id : 0;
        effectCasterHidden = false;
        effectAnchorX = x;
        effectAnchorY = middle;
        effectTicks = 16;
        particles[1].depth = bottom + 1;
        skillStage = SkillStage::FlareDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 1);
        return;
    }
    if(family == Family::RisingShower) {
        if(caster >= setup.clock.allyCount) {
            skillEffectRunning = false;
            return;
        }
        auto b = view.bounds(setup, caster);
        effectAnchorX = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster] + b[2] / 2;
        effectAnchorY = int(setup.y[caster]) + view.offsetY[caster] + (b[3] + 2);
        skillStage = SkillStage::ShowerDarken;
        paletteFade.begin(17, effect.blackBackground, 10, 2);
        return;
    }
    if(family == Family::SweepingRider) {
        if(caster >= setup.clock.allyCount) {
            skillEffectRunning = false;
            return;
        }
        auto b = view.bounds(setup, caster);
        auto& p = particles[0];
        p.x = int(setup.x[caster]) + view.offsetX[caster] + view.recoil[caster];
        p.y = int(setup.y[caster]) + view.offsetY[caster] + b[3];
        p.depth = p.y + 1;
        p.period = 16;
        effectAnchorX = x;
        effectAnchorY = middle;
        effectTicks = bottom + 1;
        skillStage = SkillStage::RiderDarken;
        paletteFade.begin(17, effect.blackBackground, 10, 4);
        return;
    }
    if(family == Family::HorizontalGusts) {
        effectAnchorX = setup.units[target].ally ? -16 : 272;
        skillStage = SkillStage::GustDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
}

bool BattleView::EffectInstance::stepHeroesEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::DiveDarken) {
        if(paletteFade.active()) return true;
        for(unsigned i = 0; i < 16; ++i) view.palette[48 + i] = view.palette[i];
        effectTint[effectCaster] = true;
        effectDepth[effectCaster] =
            int(setup.y[effectCaster]) + view.offsetY[effectCaster] + view.bounds(setup, effectCaster)[3];
        auto dark = effect.blackBackground;
        dark.resize(14);
        paletteFade.begin(50, dark, 3, 8);
        skillStage = SkillStage::DiveTint;
        return true;
    }
    if(skillStage == SkillStage::DiveTint) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::DiveRise;
    }
    if(skillStage == SkillStage::DiveRise) {
        view.offsetY[effectCaster] -= 16;
        if(int(setup.y[effectCaster]) + view.offsetY[effectCaster] > -40) return true;
        auto& p = particles[0];
        p.x = p.originX;
        p.y = 0;
        p.depth = p.originY;
        p.library = view.characterLibraries.at(effectCasterId);
        p.frame = requiredParty(*view.art, effectCasterId).diveFrames.at(0);
        // The source shares its retained restore colors with earlier effects.
        for(unsigned i = 0; i < 14; ++i) view.palette[50 + i] = effectRestoreColors[i];
        skillStage = SkillStage::DiveFall;
        return true;
    }
    if(skillStage == SkillStage::DiveFall) {
        auto& p = particles[0];
        p.y += 12;
        if(p.y < p.depth) return true;
        p.y = p.depth;
        p.frame = requiredParty(*view.art, effectCasterId).diveFrames.at(1);
        unsigned target = effectTargets.front();
        auto& clone = particles[1];
        clone.x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target];
        clone.y = int(setup.y[target]) + view.offsetY[target];
        clone.depth = clone.y + view.bounds(setup, target)[3];
        clone.frame = view.frameIds[target];
        clone.library = view.frameLibraries[target];
        clone.recolor = true;
        clone.period = 8;
        clone.countdown = 16;
        for(unsigned i = 50; i < 64; ++i) view.palette[i] = 0x6d0000;
        targetShake.begin(view.defaultTargetShake, uint8_t(2));
        skillStage = SkillStage::DiveKnock;
        view.soundRequests.push_back(effectSound(effect.sound));
        return true;
    }
    if(skillStage == SkillStage::DiveKnock) {
        unsigned target = effectTargets.front();
        auto& clone = particles[1];
        if(clone.period) {
            --clone.period;
            clone.x += 8;
            view.offsetX[target] -= 8;
            return true;
        }
        clone.x -= 4;
        view.offsetX[target] += 4;
        if(--clone.countdown) return true;
        particles[0].line.begin(effectAnchorX - 16, int(setup.y[effectCaster]) + effectAnchorY + 40, 8, false);
        effectLinesRunning = true;
        skillStage = SkillStage::DiveReturn;
        return true;
    }
    if(skillStage == SkillStage::DiveReturn) {
        if(effectLinesRunning) return true;
        particles[0].frame = particles[1].frame = 0;
        view.offsetY[effectCaster] = effectAnchorY;
        effectTint = {};
        effectDepth = {};
        skillStage = SkillStage::DiveRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return true;
    }
    if(skillStage == SkillStage::DiveRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::OrbsDarken) {
        if(paletteFade.active()) return true;
        effectRestoreColors[0] = uint16_t(effectAnchorX);
        effectRestoreColors[1] = uint16_t(effectAnchorY);
        effectRestoreColors[2] = uint16_t(effectTicks);
        for(unsigned i = 0; i < 7; ++i) particles[i].frame = effect.stageFrames.at(0);
        skillStage = SkillStage::OrbsMotion;
        return true;
    }
    if(skillStage == SkillStage::OrbsMotion) {
        bool any = false, landed = false;
        for(unsigned i = 0; i < 7; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.motion < 2 && p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
            }
            if(p.motion == 0) {
                p.y -= 4;
                if(!--p.countdown) {
                    p.motion = 1;
                    p.countdown = 5;
                    p.period = 3;
                }
                continue;
            }
            if(p.motion == 1) {
                p.y += p.originX ? -1 : 1;
                if(--p.countdown) continue;
                p.countdown = 5;
                p.originX = !p.originX;
                if(--p.period) continue;
                const auto& offset = effect.targets.at(6 - i);
                p.line.begin(effectAnchorX + offset.at(0), effectAnchorY + offset.at(1), 8, true);
                p.depth = int(effectTicks);
                p.motion = 2;
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
                continue;
            }
            if(p.motion == 2 && !p.line.active()) {
                p.motion = 3;
                p.active = true;
                p.index = 0;
                p.stopped = false;
                const auto& first = effect.impactAnimation->frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                landed = true;
                effectSpritesRunning = true;
                if(!targetShake.active()) targetShake.begin(view.defaultTargetShake, uint8_t(1));
            }
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) skillStage = SkillStage::OrbsFinish;
    } else if(skillStage == SkillStage::OrbsFinish && !effectSpritesRunning) {
        skillStage = SkillStage::OrbsRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return true;
    }
    if(skillStage == SkillStage::OrbsRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::FlareDarken) {
        if(paletteFade.active()) return true;
        if(effectTicks) {
            --effectTicks;
            return true;
        }
        effectCasterHidden = true;
        skillStage = SkillStage::FlareWindup;
        const auto& hero = requiredParty(*view.art, effectCasterId).clips;
        auto& p = particles[0];
        p.x = int(setup.x[effectCaster]) + view.offsetX[effectCaster] + view.recoil[effectCaster];
        p.y = int(setup.y[effectCaster]) + view.offsetY[effectCaster];
        p.depth = p.y + view.bounds(setup, effectCaster)[3];
        const auto& first = hero.at("flare").frames.at(0);
        p.library = view.frameLibraries.at(effectCaster);
        p.active = true;
        p.frame = first.frame;
        p.ticks = first.ticks;
        effectSpritesRunning = true;
        view.soundRequests.push_back(effectSound(effect.sound));
    } else if(skillStage == SkillStage::FlareWindup && !effectSpritesRunning) {
        skillStage = SkillStage::FlareImpact;
        const auto& first = effect.animation.frames.at(0);
        int depth = particles[1].depth;
        for(unsigned i = 0; i < 5; ++i) {
            auto& p = particles[i + 1];
            p.x = effectAnchorX + effect.placements.at(i).at(0);
            p.y = effectAnchorY + effect.placements.at(i).at(1);
            p.depth = depth;
            p.delay = 1 + i * 4;
            p.hidden = true;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
    } else if(skillStage == SkillStage::FlareImpact && !effectSpritesRunning) {
        particles[0].frame = 0;
        effectCasterHidden = false;
        skillStage = SkillStage::FlareRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          1);
        return true;
    }
    if(skillStage == SkillStage::FlareRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::ShowerDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::ShowerRise;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = effectAnchorX + place.at(0);
            p.y = p.depth = effectAnchorY;
            p.originX = place.at(1);
            p.delay = place.at(2);
            p.period = p.countdown = place.at(3);
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
    } else if(skillStage == SkillStage::ShowerRise) {
        bool any = false, sounded = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.hidden) continue;
            if(!p.originY) {
                p.originY = 1;
                sounded = true;
            }
            const auto& move = effect.motion.at(p.motion++);
            const int64_t dx = move.at(0), dy = int64_t(move.at(1)) * 2;
            if(!--p.countdown) {
                p.countdown = p.period;
                p.x = moveEffectCoordinate(p.x, p.originX ? -dx : dx);
            }
            p.y = moveEffectCoordinate(p.y, dy);
            if(p.y <= -48) {
                p.frame = 0;
                p.active = false;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            particles = {};
            for(unsigned i = 0; i < 20; ++i) {
                auto& p = particles[i];
                p.x = effect.impacts.at(i).at(0);
                p.depth = p.originY = effect.impacts.at(i).at(1);
                p.y = 0;
                p.frame = effect.stageFrames.at(0);
                p.delay = 1 + i * 6;
                p.hidden = true;
            }
            skillStage = SkillStage::ShowerFall;
            targetShake.begin(view.defaultTargetShake);
            return true;
        }
    } else if(skillStage == SkillStage::ShowerFall) {
        bool any = false, landed = false;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.motion) continue;
            if(p.delay && --p.delay) continue;
            p.hidden = false;
            p.y += 8;
            if(p.y < p.originY) continue;
            p.y = p.originY;
            p.motion = 1;
            p.active = true;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
            effectSpritesRunning = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.impactSound));
        if(!any) skillStage = SkillStage::ShowerFinish;
    } else if(skillStage == SkillStage::ShowerFinish && !effectSpritesRunning) {
        targetShake.requestStop();
        skillStage = SkillStage::ShowerRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return true;
    }
    if(skillStage == SkillStage::ShowerRestore) {
        if(!paletteFade.active() && !targetShake.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::RiderDarken) {
        if(paletteFade.active()) return true;
        particles[0].frame = effect.stageFrames.at(0);
        skillStage = SkillStage::RiderBrighten;
        paletteFade.begin(51, effect.brightColors, 9, 8);
        return true;
    }
    if(skillStage == SkillStage::RiderBrighten) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::RiderExit;
    }
    if(skillStage == SkillStage::RiderExit) {
        auto& p = particles[0];
        if(p.period) {
            --p.period;
            ++p.x;
            return true;
        }
        p.x -= 16;
        if(p.x >= 0) return true;
        p.x = 0;
        p.frame = effect.stageFrames.at(1);
        p.y = p.depth = int(effectTicks);
        skillStage = SkillStage::RiderSweep;
        return true;
    }
    if(skillStage == SkillStage::RiderSweep) {
        auto& rider = particles[0];
        rider.x += 16;
        if(rider.x + 16 >= effectAnchorX) {
            if(!rider.motion) {
                rider.motion = 1;
                const auto& first = effect.animation.frames.at(0);
                for(unsigned i = 0; i < 6; ++i) {
                    auto& p = particles[i + 1];
                    p.x = effectAnchorX + effect.placements.at(i).at(0);
                    p.y = effectAnchorY + effect.placements.at(i).at(1);
                    p.depth = int(effectTicks);
                    p.delay = 1 + i * 6;
                    p.hidden = true;
                    p.active = true;
                    p.frame = first.frame;
                    p.ticks = first.ticks;
                }
                effectSpritesRunning = true;
            }
            if(rider.x >= 240) {
                rider.frame = 0;
                skillStage = SkillStage::RiderImpacts;
            }
        }
    } else if(skillStage == SkillStage::RiderImpacts) {
        bool sounded = false;
        for(unsigned i = 1; i <= 6; ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                sounded = true;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!effectSpritesRunning) {
            skillStage = SkillStage::RiderRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
            return true;
        }
    }
    if(skillStage == SkillStage::RiderRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::GustDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::GustMotion;
        paletteFlash.begin(effect.flashColors, true);
        for(unsigned i = 0; i < effect.placements.size(); ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.frame = effect.frame;
            p.x = effectAnchorX;
            p.y = p.depth = place.at(1);
            p.delay = place.at(0);
            p.motion = 16;
            p.countdown = 5;
        }
        return true;
    }
    if(skillStage == SkillStage::GustMotion) {
        bool any = false;
        for(auto& p : particles) {
            if(!p.frame) continue;
            any = true;
            if(p.delay) {
                if(--p.delay) continue;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
            if(p.motion) {
                --p.motion;
                p.x += effectAnchorX == -16 ? 8 : -8;
            } else if(!--p.countdown)
                p.frame = 0;
            else
                p.x += effectAnchorX == -16 ? 32 : -32;
        }
        if(!any) {
            paletteFlash.clear();
            skillStage = SkillStage::GustRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        }
        return true;
    }
    if(skillStage == SkillStage::GustRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}
}
