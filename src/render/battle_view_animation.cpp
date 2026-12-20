#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "tt/core/resource_bundle.hpp"
#include "battle_render_common.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <set>
#include <string_view>
namespace tt {
void BattleView::step(const CombatSetup& setup, uint8_t raster) {
    signalCounts = {};
    soundRequests.clear();
    if(skillPlayback) skillPlayback->windowFlash.step();
    if(skillPlayback) skillPlayback->beforeActors(setup, raster);
    for(unsigned slot = 0; slot < 8; ++slot) {
        const auto& unit = setup.units[slot];
        if(standingTicks[slot] && !--standingTicks[slot]) pose(setup, slot, "idle");
        if(unit.active && (!frameIds[slot] || (modes[slot] == "ko" && !unit.outOfFight()) ||
                           (modes[slot] == "guard" && !unit.guarding)))
            pose(setup, slot, "idle");
        if(hurtPending[slot]) {
            hurtPending[slot] = false;
            hurtTicks[slot] = unit.ally && hurtLanded[slot] && !unit.guarding ? 20 : 10;
            recoil[slot] = guardLeaps[slot].phase != GuardLeapState::Phase::Inactive ? 0 : (unit.ally ? 16 : -16);
            if(hurtTicks[slot] == 20 && guardLeaps[slot].phase == GuardLeapState::Phase::Inactive)
                pose(setup, slot, "hurt");
        } else if(hurtTicks[slot] && !--hurtTicks[slot]) {
            recoil[slot] = 0;
            if(modes[slot] == "hurt") pose(setup, slot, "idle");
        }
        if(guardLeaps[slot].phase != GuardLeapState::Phase::Inactive) {
            auto& gl = guardLeaps[slot];
            if(unit.outOfFight()) {
                gl = {};
                offsetX[slot] = 0;
                offsetY[slot] = 0;
            } else {
                switch(gl.phase) {
                case GuardLeapState::Phase::Windup:
                    if(++gl.elapsed >= 2) {
                        gl.phase = GuardLeapState::Phase::Approach;
                        gl.elapsed = 0;
                    }
                    break;
                case GuardLeapState::Phase::Approach: {
                    ++gl.elapsed;
                    const int t = int(gl.elapsed), d = int(std::max(1u, gl.duration));
                    const int forwardBow = 18 + std::abs(gl.deltaY) / 6;
                    const int bow = (forwardBow * 4 * t * (d - t)) / std::max(1, d * d);
                    const int lift = (24 * 4 * t * (d - t)) / std::max(1, d * d);
                    offsetX[slot] = gl.deltaX * t / d - bow;
                    offsetY[slot] = gl.deltaY * t / d - lift;
                    if(gl.elapsed >= gl.duration) {
                        offsetX[slot] = gl.deltaX;
                        offsetY[slot] = gl.deltaY;
                        frameIds[slot] = gl.guardFrame;
                        gl.phase = GuardLeapState::Phase::Holding;
                        gl.elapsed = 0;
                    } else if(!gl.approachFrames.empty()) {
                        frameIds[slot] = gl.approachFrames.at(std::min(
                            gl.approachFrames.size() - 1, size_t(gl.elapsed) * gl.approachFrames.size() / gl.duration));
                    }
                    break;
                }
                case GuardLeapState::Phase::Holding: {
                    frameIds[slot] = gl.guardFrame;
                    const bool takingHit =
                        effects[slot].active || overlays.hasActiveTrack(slot) || hurtPending[slot] || hurtTicks[slot];
                    if(takingHit) gl.impactSeen = true;
                    if((gl.impactSeen && !takingHit) || ++gl.elapsed >= 120) {
                        if(gl.pendingCounter && !gl.counterFrames.empty()) {
                            gl.pendingCounter = false;
                            gl.phase = GuardLeapState::Phase::Counter;
                            gl.counterIdx = 0;
                            gl.counterTicks = gl.counterFrames[0][1];
                            frameIds[slot] = gl.counterFrames[0][0];
                        } else {
                            gl.phase = GuardLeapState::Phase::Retreat;
                            gl.elapsed = 0;
                        }
                    }
                    break;
                }
                case GuardLeapState::Phase::Counter:
                    if(gl.counterTicks && --gl.counterTicks == 0) {
                        if(++gl.counterIdx >= gl.counterFrames.size()) {
                            gl.phase = GuardLeapState::Phase::Retreat;
                            gl.elapsed = 0;
                        } else {
                            gl.counterTicks = gl.counterFrames[gl.counterIdx][1];
                            frameIds[slot] = gl.counterFrames[gl.counterIdx][0];
                            if(gl.counterIdx + 1 == gl.counterFrames.size()) guardCounterHit[slot] = true;
                        }
                    }
                    break;
                case GuardLeapState::Phase::Retreat: {
                    ++gl.elapsed;
                    const int rem = int(gl.duration - std::min(gl.elapsed, gl.duration)),
                              d = int(std::max(1u, gl.duration));
                    const int t = int(gl.elapsed);
                    const int forwardBow = 18 + std::abs(gl.deltaY) / 6;
                    const int bow = (forwardBow * 4 * t * (d - t)) / std::max(1, d * d);
                    const int lift = (24 * 4 * t * (d - t)) / std::max(1, d * d);
                    offsetX[slot] = gl.deltaX * rem / d - bow;
                    offsetY[slot] = gl.deltaY * rem / d - lift;
                    if(gl.elapsed >= gl.duration) {
                        offsetX[slot] = 0;
                        offsetY[slot] = 0;
                        gl = {};
                        pose(setup, slot, "idle");
                    } else if(!gl.retreatFrames.empty()) {
                        frameIds[slot] = gl.retreatFrames.at(std::min(
                            gl.retreatFrames.size() - 1, size_t(gl.elapsed) * gl.retreatFrames.size() / gl.duration));
                    }
                    break;
                }
                case GuardLeapState::Phase::Inactive: break;
                }
            }
        } else if(unit.active && !unit.ailment.has(CombatStatus::Sleep)) {
            if(animPauseTicks[slot])
                --animPauseTicks[slot];
            else if(unit.ally) {
                signalCounts[slot] = advanceBattleAnimation(animation(setup, slot), frameIndices[slot], ticks[slot],
                                                            frameIds[slot], stopped[slot]);
                if(stopped[slot] && modes[slot] == "opening") pose(setup, slot, "idle");
            }
        }
        overlays.stepIcon(slot, unit.active && !unit.outOfFight() ? unit.ailment.icon() : 0);
        auto& effect = effects[slot];
        if(effect.active) {
            const auto& clip = art->hits().at(effect.kind).animation;
            if(advanceBattleAnimation(clip, effect.index, effect.ticks, effect.frame, effect.stopped))
                effect.active = false;
        }
        if(overlays.hasActiveTrack(slot)) {
            auto box = bounds(setup, slot);
            box[1] += offsetY[slot];
            overlays.stepPopup(slot, effect.active, box, palette);
        }
        if(koPending[slot] && !overlays.hasPopup(slot)) {
            koPending[slot] = false;
            hurtTicks[slot] = 0;
            hurtPending[slot] = false;
            recoil[slot] = 0;
            if(unit.ally)
                pose(setup, slot, "ko");
            else {
                koTicks[slot] = 49;
                soundRequests.push_back(content.soundCommand(SoundSignal::EnemyDefeated));
            }
        } else if(koTicks[slot])
            --koTicks[slot];
    }
    if(skillPlayback) {
        skillPlayback->afterActors();
        if(skillPlayback->active() && skillPlayback->isSummonPlayback() && !skillPlayback->impactReady()) {
            skillPlayback->beforeActors(setup, raster, false);
            skillPlayback->afterActors();
        }
        if(!skillPlayback->active()) skillPlayback.reset();
    }
    stepNonBlockingVfx(setup);
}
bool BattleView::summonedSkillEffect(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& selected,
                                     unsigned caster) {
    if(!art->summonForm(skill) || selected.empty() || caster >= 8 || !setup.units[caster].active) return false;
    if(setup.units[caster].ally && caster >= setup.clock.allyCount) return false;
    if(skillPlayback && skillPlayback->active()) {
        skillPlayback->cancel();
        skillPlayback.reset();
    }
    auto candidate = std::make_unique<EffectInstance>(*this);
    try {
        candidate->startSummon(setup, skill, selected, caster);
    } catch(...) {
        candidate->cancel();
        throw;
    }
    skillPlayback = std::move(candidate);
    return true;
}

bool BattleView::skillEffect(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& targets,
                             unsigned caster) {
    return startEffect(setup, skill, targets, false, caster);
}

bool BattleView::itemEffect(const CombatSetup& setup, unsigned item, unsigned target) {
    return startEffect(setup, item, { target }, true);
}

bool BattleView::startEffect(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& targets, bool item,
                             unsigned caster) {
    const auto* effect = item ? art->itemEffect(skill) : art->skillEffect(skill);
    if(targets.empty() || !effect) return false;
    if(skillPlayback && skillPlayback->active()) {
        skillPlayback->cancel();
        skillPlayback.reset();
    }
    auto candidate = std::make_unique<EffectInstance>(*this);
    try {
        candidate->startEffect(setup, *effect, skill, targets, item, caster);
    } catch(...) {
        candidate->cancel();
        throw;
    }
    skillPlayback = std::move(candidate);
    return true;
}
} // namespace tt
