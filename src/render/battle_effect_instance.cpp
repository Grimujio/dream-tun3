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
BattleView::EffectInstance::EffectInstance(BattleView& owner)
    : view(owner), initialPalette(owner.palette), initialBackgroundOverride(owner.backgroundOverrideKey),
      initialX(owner.offsetX), initialY(owner.offsetY) {}

bool BattleView::EffectInstance::summonActive() const { return summonStage != SummonStage::Inactive; }

bool BattleView::EffectInstance::skillActive() const { return skillEffectRunning || (summonSkillId && summonActive()); }

bool BattleView::EffectInstance::active() const {
    return summonActive() || skillEffectRunning || targetShake.active() || effectLinesRunning || effectPathsRunning;
}

unsigned BattleView::EffectInstance::skillId(bool item) const {
    return skillEffectRunning && effectIsItem == item ? effectSkill : 0;
}

void BattleView::EffectInstance::cancel() noexcept {
    view.palette = initialPalette;
    view.backgroundOverrideKey = initialBackgroundOverride;
    view.offsetX = initialX;
    view.offsetY = initialY;
}

void BattleView::EffectInstance::beforeActors(const CombatSetup& setup, uint8_t raster, bool flicker) {
    flickerEnabled = flicker;
    paletteFlash.step(view.palette);
    paletteCycle.step(view.palette);
    if(summonActive())
        stepSummonPrelude(setup);
    else if(skillEffectRunning)
        (this->*update)(setup, raster);
}

void BattleView::EffectInstance::afterActors() {
    if(lineReveal.active()) {
        lineReveal.step();
        for(unsigned i = 0; i < 144; ++i) foregroundWipe[i] = lineReveal.values()[i];
    }
    paletteFade.step(fadeToSaved ? effectScenePalette : view.palette);
    backgroundScroll.step();
    const auto shake = targetShake.step();
    for(auto slot : effectTargets) {
        view.offsetX[slot] += shake[0];
        view.offsetY[slot] += shake[1];
    }
    paletteBurst.step(view.palette, paletteFade);
    palettePulse.step(view.palette, paletteFade);
    foregroundScroll.step();
    effectPathsRunning = false;
    effectLinesRunning = false;
    for(auto& particle : particles) {
        if(particle.path.active() && particle.frame) {
            effectPathsRunning = true;
            bool present = true;
            particle.path.step(particle.x, particle.y, present, particle.hidden);
            if(!present) particle.frame = 0;
        }
    }
    for(auto& particle : particles) {
        if(!particle.line.active()) continue;
        if(particle.frame) effectLinesRunning = true;
        particle.line.step(particle.x, particle.y, particle.depth, particle.frame != 0);
    }
}

void BattleView::EffectInstance::setForegroundImage(std::string key, unsigned clipL, unsigned clipR) {
    // The image's anchor is part of its compiled parts; the manifest places it.
    fg.clear();
    fg.mode = ForegroundLayer::Mode::Image;
    fg.frameKey = std::move(key);
    fg.clipLeft = clipL;
    fg.clipRight = clipR;
}

void BattleView::EffectInstance::startEffect(const CombatSetup& setup, const BattleEffectDef& effect, unsigned skill,
                                             const std::vector<unsigned>& selected, bool item, unsigned caster,
                                             bool summonPrepared) {
    const unsigned target = selected.front();
    definition = &effect;
    family = effect.family;
    switch(family) {
    case Family::HealingMotes:
    case Family::CureSparkles: update = &EffectInstance::stepParticles; break;
    case Family::GroupHealing: update = &EffectInstance::stepGroupHealing; break;
    case Family::Revival: update = &EffectInstance::stepRevival; break;
    case Family::RecoveryOrbits: update = &EffectInstance::stepRecoveryOrbit; break;
    default: update = &EffectInstance::stepSceneEffect; break;
    }
    effectIsItem = item;
    effectSummonPrepared = summonPrepared;
    fg.clear();
    foregroundScroll.clear();
    foregroundWipe = {};
    foregroundVertical = 0;
    backgroundColumns = {};
    columnScrollActive = false;
    skyTrailsClosing = false;
    windowFlash.clear();
    lineReveal.clear();
    view.backgroundOverrideKey.clear();
    fadeToSaved = rowShearActive = false;
    effectBasePalette = view.palette;
    effectTint = {};
    effectDepth = {};
    effectTargets = selected;
    paletteFade.clear();
    paletteBurst.clear();
    paletteFlash.clear();
    paletteCycle.clear();
    palettePulse.clear();
    skillStage = SkillStage::Particles;
    if(!summonPrepared) {
        view.palette[48] = view.palette[49] = view.palette[50] = 0;
        for(unsigned i = 0; i < 13; ++i) view.palette[51 + i] = effect.palette[i];
    }
    auto box = view.bounds(setup, target);
    const int x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + box[2] / 2;
    particles = {};
    effectLinesRunning = effectPathsRunning = false;
    effectSkill = skill;
    effectTicks = 0;
    skillEffectRunning = effectSpritesRunning = true;
    if(item) {
        skillStage = SkillStage::ItemDarken;
        effectAnchorX = x;
        effectAnchorY = int(setup.y[target]) + view.offsetY[target] + box[3];
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    switch(family) {
    case Family::GroupHealing:
    case Family::Revival:
    case Family::HealingMotes:
    case Family::CureSparkles:
    case Family::RecoveryOrbits:
    case Family::Inspection:
    case Family::StatOrbits: startSupportEffect(setup, effect, selected, caster); return;
    case Family::RockVolley:
    case Family::DrainStreams:
    case Family::ChargedProjectile:
    case Family::ChargedGroup:
    case Family::AlternatingVolley: startProjectileEffect(setup, effect, selected, caster); return;
    case Family::CenteredSigils:
    case Family::TargetBurst:
    case Family::RisingFlare:
    case Family::FallingSparks:
    case Family::EscapeSmoke:
    case Family::StaggeredImpacts:
    case Family::FallingImpacts:
    case Family::DriftingImpact: startImpactsEffect(setup, effect, selected); return;
    case Family::RowStorm:
    case Family::IceVeil:
    case Family::SnowField:
    case Family::WindField: startElementEffect(setup, effect, selected, summonPrepared); return;
    case Family::FrostPulse:
    case Family::PoisonMist:
    case Family::SustainedQuake:
    case Family::StaggeredTempest: startStatusEffect(setup, effect, selected); return;
    case Family::SerpentScene:
    case Family::IceQueen:
    case Family::MonkScene: startSummonEffect(setup, effect, selected); return;
    case Family::WindPortrait:
    case Family::SummonPortrait:
    case Family::SummonScene: startPortraitsEffect(setup, effect, selected); return;
    case Family::SwordServant:
    case Family::SkyFigure: startScenesEffect(setup, effect, selected, caster); return;
    case Family::HeroDive:
    case Family::SevenOrbs:
    case Family::HeroFlare:
    case Family::RisingShower:
    case Family::SweepingRider:
    case Family::HorizontalGusts: startHeroesEffect(setup, effect, selected, caster); return;
    }
}
void BattleView::EffectInstance::stepSceneEffect(const CombatSetup& setup, uint8_t raster) {
    const auto& effect = *definition;
    bool earlyReturn = false;
    switch(family) {
    case Family::GroupHealing:
    case Family::Revival:
    case Family::HealingMotes:
    case Family::CureSparkles:
    case Family::RecoveryOrbits:
    case Family::Inspection:
    case Family::StatOrbits: earlyReturn = stepSupportEffect(setup, raster); break;
    case Family::RockVolley:
    case Family::DrainStreams:
    case Family::ChargedProjectile:
    case Family::ChargedGroup:
    case Family::AlternatingVolley: earlyReturn = stepProjectileEffect(setup, raster); break;
    case Family::CenteredSigils:
    case Family::TargetBurst:
    case Family::RisingFlare:
    case Family::FallingSparks:
    case Family::EscapeSmoke:
    case Family::StaggeredImpacts:
    case Family::FallingImpacts:
    case Family::DriftingImpact: earlyReturn = stepImpactsEffect(setup, raster); break;
    case Family::RowStorm:
    case Family::IceVeil:
    case Family::SnowField:
    case Family::WindField: earlyReturn = stepElementEffect(setup, raster); break;
    case Family::FrostPulse:
    case Family::PoisonMist:
    case Family::SustainedQuake:
    case Family::StaggeredTempest: earlyReturn = stepStatusEffect(setup, raster); break;
    case Family::SerpentScene:
    case Family::IceQueen:
    case Family::MonkScene: earlyReturn = stepSummonEffect(setup, raster); break;
    case Family::WindPortrait:
    case Family::SummonPortrait:
    case Family::SummonScene: earlyReturn = stepPortraitsEffect(setup, raster); break;
    case Family::SwordServant:
    case Family::SkyFigure: earlyReturn = stepScenesEffect(setup, raster); break;
    case Family::HeroDive:
    case Family::SevenOrbs:
    case Family::HeroFlare:
    case Family::RisingShower:
    case Family::SweepingRider:
    case Family::HorizontalGusts: earlyReturn = stepHeroesEffect(setup, raster); break;
    }
    if(earlyReturn) return;
    if(skillStage == SkillStage::SceneRebuild) {
        if(effectTicks == 1) {
            for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
                effectTint[i] = true;
                partyHidden[i] = false;
            }
            effectTicks = 2;
            return;
        }
        if(effectTicks == 2) {
            paletteFade.begin(49, std::vector<uint32_t>(view.partyBasePalette.begin() + 1, view.partyBasePalette.end()),
                              3, 7);
            effectTicks = 3;
            return;
        }
        if(effectTicks == 3) {
            if(!paletteFade.active()) {
                effectTint = {};
                effectTicks = 4;
            }
            return;
        }
        if(family == Family::IceVeil) {
            backgroundScroll.clear();
            foregroundWipe = {};
        }
        if(family == Family::SkyFigure) windowFlash.requestStop();
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                          effect.hasRestoreDelay ? effect.restoreDelay : 3u,
                          effect.hasRestoreCycles ? effect.restoreCycles : 3u);
        return;
    }
    if(skillStage == SkillStage::SceneRestore) {
        if(!paletteFade.active()) skillEffectRunning = false;
        return;
    }
    if(skillStage == SkillStage::Particles && !effectSpritesRunning) {
        skillEffectRunning = false;
        return;
    }
    advanceParticles();
}

void BattleView::EffectInstance::advanceParticles() {
    const auto& effect = *definition;
    bool active = false;
    for(unsigned particleIndex = 0; particleIndex < particles.size(); ++particleIndex) {
        auto& particle = particles[particleIndex];
        if(!particle.active) continue;
        active = true;
        if(particle.delay) {
            if(--particle.delay) continue;
            particle.hidden = false;
        }
        if(particle.blink && flickerEnabled) particle.hidden = !particle.hidden;
        const bool chargedGroup =
            skillStage == SkillStage::ChargedGroupTravel || skillStage == SkillStage::ChargedGroupWait;
        const BattleClip* clipPtr = nullptr;
        if(family == Family::RowStorm)
            clipPtr = &effect.animations.at(particle.angle);
        else if(family == Family::IceVeil && particleIndex >= 20)
            clipPtr = &requiredClip(effect.splashAnimation, "splash_animation");
        else if(skillStage == SkillStage::OrbsMotion || skillStage == SkillStage::OrbsFinish)
            clipPtr =
                particle.motion >= 3 ? &requiredClip(effect.impactAnimation, "impact_animation") : &effect.animation;
        else if(skillStage == SkillStage::FlareWindup)
            clipPtr = &requiredParty(*view.art, effectCasterId).clips.at("flare");
        else if(chargedGroup)
            clipPtr = particleIndex >= 5 ? &requiredClip(effect.auraAnimation, "aura_animation")
                                         : (particle.motion ? &requiredClip(effect.impactAnimation, "impact_animation")
                                                            : &effect.animation);
        else if(skillStage == SkillStage::ChargedWindup)
            clipPtr = &requiredParty(*view.art, effectCasterId).clips.at("charged");
        else if(skillStage == SkillStage::ChargedImpact || skillStage == SkillStage::ShowerFall ||
                skillStage == SkillStage::ShowerFinish)
            clipPtr = &requiredClip(effect.impactAnimation, "impact_animation");
        else if(skillStage == SkillStage::VolleyAnimation ||
                (skillStage == SkillStage::BurstAnimation && !effect.animations.empty()))
            clipPtr = &effect.animations.at(particleIndex & 1);
        else if(skillStage == SkillStage::UtilityOrbit && particleIndex == 1)
            clipPtr = &requiredClip(effect.carrierAnimation, "carrier_animation");
        else if(skillStage == SkillStage::FallAnimation && particle.motion)
            clipPtr = &requiredClip(effect.impactAnimation, "impact_animation");
        else
            clipPtr = &effect.animation;
        const auto& clip = *clipPtr;
        advanceBattleAnimation(clip, particle.index, particle.ticks, particle.frame, particle.stopped);
        const int blinkFrom = clip.blinkFrom;
        if(blinkFrom >= 0 && particle.index >= unsigned(blinkFrom)) particle.blink = true;
        if(particle.stopped) {
            particle.active = false;
            if(clip.clearOnStop) particle.frame = 0;
        }
    }
    if(!active) effectSpritesRunning = false;
}
}
