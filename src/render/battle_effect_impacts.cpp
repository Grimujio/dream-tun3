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
void BattleView::EffectInstance::startImpactsEffect(const CombatSetup& setup, const BattleEffectDef& effect,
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
    if(family == Family::CenteredSigils) {
        unsigned used = 0;
        for(auto slot : selected) {
            auto b = view.bounds(setup, slot);
            for(unsigned copy = 0; copy < effect.copies; ++copy) {
                auto& p = particles[used++];
                p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2;
                p.y = int(setup.y[slot]) + view.offsetY[slot] + b[3] / 2;
                p.depth = int(setup.y[slot]) + view.offsetY[slot] + ((b[3] + 2) & 255);
                if(effect.delayedSoundLimit >= 0) {
                    const auto& place = effect.placements.at(copy);
                    p.x += place.at(0);
                    p.y += place.at(1);
                    p.delay = place.at(2);
                    p.hidden = true;
                }
            }
        }
        effectTicks = used;
        skillStage = SkillStage::BurstDarken;
        paletteFade.begin(17, effect.blackBackground, 5, uint8_t(effect.restoreCycles));
        return;
    }
    if(family == Family::FallingSparks) {
        const bool group = effect.group;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.x = group ? place.at(0) : x + place.at(0);
            p.y = 0;
            p.originY = group ? place.at(1) : bottom + 1 + place.at(1);
            p.delay = place.at(group ? 3 : 2);
            p.period = group ? place.at(2) : 8;
            p.depth = group ? p.originY : bottom + 1 + place.at(3);
            p.frame = effect.frame;
            p.hidden = true;
        }
        effectTicks = used;
        skillStage = SkillStage::SparksStart;
        paletteFade.begin(17, effect.blackBackground, 5, group ? 3 : 2);
        return;
    }
    if(family == Family::EscapeSmoke) {
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1);
            p.y = place.at(2);
            p.depth = place.at(3);
        }
        effectTicks = used;
        skillStage = SkillStage::SmokeDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family == Family::StaggeredImpacts || family == Family::FallingImpacts) {
        bool falling = family == Family::FallingImpacts;
        unsigned used = 0;
        for(auto slot : selected) {
            auto b = view.bounds(setup, slot);
            int px = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2,
                depth = int(setup.y[slot]) + view.offsetY[slot] + ((b[3] + 2) & 255);
            for(const auto& place : effect.placements) {
                auto& p = particles.at(used++);
                if(falling) {
                    p.x = px + place.at(0);
                    p.y = 0;
                    p.originY = depth + place.at(1);
                    p.delay = place.at(2);
                    p.depth = depth + place.at(3);
                } else {
                    p.delay = place.at(0);
                    p.x = px + place.at(1);
                    p.y = depth + place.at(2);
                    p.depth = depth + place.at(3);
                }
            }
        }
        effectTicks = used;
        skillStage = falling ? SkillStage::FallDarken : SkillStage::MeteorDarken;
        paletteFade.begin(17, effect.blackBackground, 5, falling ? 2 : 1);
        return;
    }
    if(family == Family::TargetBurst || family == Family::RisingFlare) {
        const bool burst = family == Family::TargetBurst;
        unsigned used = 0;
        for(auto slot : selected) {
            auto b = view.bounds(setup, slot);
            int px = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2;
            int py = int(setup.y[slot]) + view.offsetY[slot], depth = py + ((b[3] + 2) & 255);
            if(burst)
                for(const auto& place : effect.placements) {
                    auto& p = particles.at(used++);
                    p.x = px + place.at(1);
                    p.y = py + b[3] / 2 + place.at(2);
                    p.depth = depth;
                    p.delay = place.at(0);
                }
            else {
                auto& p = particles.at(used++);
                p.x = px;
                p.y = p.depth = depth;
            }
        }
        effectTicks = used;
        skillStage = SkillStage::BurstDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family == Family::DriftingImpact) {
        for(unsigned i = 0; i < selected.size(); ++i) {
            unsigned slot = selected[i];
            auto b = view.bounds(setup, slot);
            auto& p = particles[i];
            p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2;
            p.y = p.depth = int(setup.y[slot]) + view.offsetY[slot] + ((b[3] + 2) & 255);
        }
        skillStage = SkillStage::ImpactDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
}

bool BattleView::EffectInstance::stepImpactsEffect(const CombatSetup& setup, uint8_t) {
    const auto& effect = *definition;
    (void)setup;
    if(skillStage == SkillStage::SparksStart) {
        skillStage = SkillStage::SparksFall;
        if(const auto sound = effectSound(effect.sound); sound != PsgCommand{}) view.soundRequests.push_back(sound);
        if(effect.group) targetShake.begin(view.defaultTargetShake);
        return true;
    }
    if(skillStage == SkillStage::SparksFall) {
        bool any = false, landed = false;
        for(auto& p : particles) {
            if(!p.frame) continue;
            any = true;
            if(!p.motion) {
                if(p.delay && --p.delay) continue;
                p.hidden = false;
                p.y += int(p.period);
                if(p.y < p.originY) continue;
                p.y = p.originY;
                p.motion = 1;
                p.active = true;
                p.index = 0;
                p.stopped = false;
                const auto& first = effect.animation.frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                landed = true;
            } else if(p.frame >= 217)
                p.y -= 3;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.impactSound));
        if(!any) {
            const bool group = effect.group;
            if(group) targetShake.requestStop();
            skillStage = SkillStage::SparksRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              group ? 5 : 4, group ? 3 : 2);
            return true;
        }
    }
    if(skillStage == SkillStage::SparksRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::MeteorDarken || skillStage == SkillStage::FallDarken ||
       skillStage == SkillStage::SmokeDarken) {
        if(paletteFade.active()) return true;
        bool falling = skillStage == SkillStage::FallDarken, smoke = skillStage == SkillStage::SmokeDarken;
        skillStage = falling ? SkillStage::FallAnimation
                     : smoke ? SkillStage::SmokeAnimation
                             : SkillStage::MeteorAnimation;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        if(!smoke) targetShake.begin(view.defaultTargetShake);
    } else if(skillStage == SkillStage::MeteorAnimation || skillStage == SkillStage::SmokeAnimation) {
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!effectSpritesRunning) {
            bool smoke = skillStage == SkillStage::SmokeAnimation;
            if(!smoke) targetShake.requestStop();
            skillStage = smoke ? SkillStage::SmokeRestore : SkillStage::MeteorRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, smoke ? 3 : 1);
            return true;
        }
    } else if(skillStage == SkillStage::FallAnimation) {
        bool any = false, landed = false;
        for(auto& p : particles) {
            if(!p.frame) continue;
            any = true;
            if(p.motion || p.delay) continue;
            p.y += 6;
            if(p.originY > p.y) continue;
            p.y = p.originY;
            p.motion = 1;
            p.index = 0;
            p.stopped = false;
            p.active = true;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            targetShake.requestStop();
            skillStage = SkillStage::FallRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return true;
        }
    }
    if(skillStage == SkillStage::MeteorRestore || skillStage == SkillStage::FallRestore ||
       skillStage == SkillStage::SmokeRestore) {
        if(!paletteFade.active() && (skillStage != SkillStage::FallRestore || !targetShake.active()))
            skillEffectRunning = false;
        return true;
    }
    if(skillStage == SkillStage::BurstDarken) {
        if(family != Family::RisingFlare && paletteFade.active()) return true;
        skillStage = SkillStage::BurstAnimation;
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            const auto& clip = !effect.animations.empty() ? effect.animations.at(i & 1) : effect.animation;
            const auto& first = clip.frames.at(0);
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        if(effect.delayedSoundLimit < 0) view.soundRequests.push_back(effectSound(effect.sound));
    } else if(skillStage == SkillStage::BurstAnimation) {
        for(unsigned i = 0; i < (effect.delayedSoundLimit > 0 ? unsigned(effect.delayedSoundLimit) : 0u); ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        }
        bool finished = !effectSpritesRunning;
        if(effect.driftWhenBlink) {
            finished = true;
            for(auto& p : particles)
                if(p.frame) {
                    finished = false;
                    if(p.blink) --p.y;
                }
        }
        if(finished) {
            skillStage = SkillStage::BurstRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, (effect.hasRestoreCycles ? effect.restoreCycles : uint8_t(2)));
            return true;
        }
    }
    if(skillStage == SkillStage::BurstRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    bool newImpact = false;
    if(skillStage == SkillStage::ImpactDarken) {
        if(paletteFade.active()) return true;
        skillStage = SkillStage::ImpactMotion;
        effectTicks = 0;
        newImpact = true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTargets.size(); ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage == SkillStage::ImpactMotion && !newImpact) {
        if(effectSpritesRunning) {
            const auto& path = effect.motionXY;
            const auto& delta = path.at(effectTicks++ % path.size());
            for(unsigned i = 0; i < effectTargets.size(); ++i) {
                particles[i].x += delta.at(0);
                particles[i].y += delta.at(1);
            }
        } else {
            skillStage = SkillStage::ImpactRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              5, 2);
            return true;
        }
    }
    if(skillStage == SkillStage::ImpactRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return true;
    }
    return false;
}
}