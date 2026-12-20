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
namespace {
bool traitHas(const BattleTraitArt& trait, std::string_view key) {
    if(key == "dual_popup") return trait.dualPopup.has_value();
    if(key == "dash") return trait.dash.has_value();
    if(key == "guard_leap") return trait.guardLeap.has_value();
    if(key == "charge_ring") return trait.chargeRing.has_value();
    if(key == "hitstop_frames") return trait.hasHitstopFrames;
    if(key == "spark_burst") return trait.sparkBurst.has_value();
    if(key == "overlay_burst") return trait.overlayBurst.has_value();
    if(key == "target_flash") return trait.targetFlash.has_value();
    if(key == "kill_shake") return trait.killShake.has_value();
    if(key == "screen_shake") return trait.screenShake.has_value();
    if(key == "kill_flash_frames") return trait.hasKillFlashFrames;
    if(key == "weapon_recolor") return trait.weaponRecolor.has_value();
    if(key == "opening_clip") return trait.openingClip.has_value();
    return false;
}
} // namespace
const BattleTraitArt* BattleView::findTraitSpec(const CombatSetup& setup, unsigned slot, const char* key,
                                                uint16_t* traitIdOut) const {
    if(slot >= 8 || !setup.units[slot].ally) return nullptr;
    const unsigned charId = setup.party[slot].id;
    for(const uint16_t tid : setup.traitsFor(slot).bindings()) {
        if(const auto* spec = art->trait(charId, tid)) {
            if(spec->silent) continue;
            if(traitHas(*spec, key)) {
                if(traitIdOut) *traitIdOut = tid;
                return spec;
            }
        }
    }
    return nullptr;
}
void BattleView::attackImpact(const CombatSetup& setup, unsigned actor, unsigned target) {
    hit(setup, target, normalHitKind(setup, actor));
    if(actor < 8 && setup.units[actor].ally) {
        const unsigned tier =
            attackWeaponTier[actor] ? attackWeaponTier[actor] : unsigned(setup.traitsFor(actor).sharpArrows());
        if(tier >= 1 && tier < 4) {
            if(const auto* wrSpec = findTraitSpec(setup, actor, "weapon_recolor");
               wrSpec && wrSpec->weaponRecolor->tierPresent[tier]) {
                effects.at(target).tintPalette = wrSpec->weaponRecolor->tierPalettes[tier];
            }
        }
    }
}
void BattleView::splashImpact(const CombatSetup& setup, unsigned actor, unsigned target) {
    if(!setup.units.at(actor).ally) {
        attackImpact(setup, actor, target);
        return;
    }
    const unsigned charId = setup.party[actor].id;
    for(const uint16_t tid : setup.traitsFor(actor).bindings()) {
        if(const auto* spec = art->trait(charId, tid)) {
            if(!spec->silent) {
                attackImpact(setup, actor, target);
                return;
            }
        }
    }
}
void BattleView::healPopup(const CombatSetup& setup, unsigned caster, unsigned target, uint64_t totalAmount,
                           uint64_t baseRestored, uint64_t bonusRestored, bool boostedByTrait) {
    if(boostedByTrait) {
        if(const auto* spec = findTraitSpec(setup, caster, "dual_popup")) {
            const auto& dp = *spec->dualPopup;
            const uint64_t primary = (baseRestored || bonusRestored) ? baseRestored : totalAmount;
            popup(setup, target, primary, 2);
            if(bonusRestored > 0) {
                staggeredPopup(setup, target, bonusRestored, 2, dp.delayFrames, dp.offsetX, dp.offsetY);
            }
            return;
        }
    }
    popup(setup, target, totalAmount, 2);
}
bool BattleView::hasDualPopupTrait(const CombatSetup& setup, unsigned slot) const {
    return findTraitSpec(setup, slot, "dual_popup") != nullptr;
}
bool BattleView::hasComboClip(const CombatSetup& setup, unsigned slot) const {
    if(slot >= 8 || !setup.units[slot].ally) return false;
    const auto found = comboClipTraits.find(setup.party[slot].id);
    if(found == comboClipTraits.end()) return false;
    const auto& bindings = setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(), bindings.end(), found->second) != bindings.end();
}
bool BattleView::hasRetryClip(const CombatSetup& setup, unsigned slot) const {
    if(slot >= 8 || !setup.units[slot].ally) return false;
    const auto found = retryClipTraits.find(setup.party[slot].id);
    if(found == retryClipTraits.end()) return false;
    const auto& bindings = setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(), bindings.end(), found->second) != bindings.end();
}
bool BattleView::beginItemCast(const CombatSetup& setup, unsigned slot) {
    if(slot >= 8 || !setup.units[slot].ally) return false;
    const auto found = itemCastTraits.find(setup.party[slot].id);
    if(found == itemCastTraits.end()) return false;
    const auto& bindings = setup.traitsFor(slot).bindings();
    if(std::find(bindings.begin(), bindings.end(), found->second) == bindings.end()) return false;
    const auto* spec = art->trait(setup.party[slot].id, found->second);
    if(!spec || !spec->itemCast) return false;
    pose(setup, slot, "item_cast");
    if(spec->itemCastTintFrames) triggerTargetFlash(slot, spec->itemCastTintFrames, spec->itemCastTintColor, 180);
    return true;
}
bool BattleView::beginFollowUpCast(const CombatSetup& setup, unsigned slot) {
    if(slot >= 8 || !setup.units[slot].ally) return false;
    const auto found = followUpCastTraits.find(setup.party[slot].id);
    if(found == followUpCastTraits.end()) return false;
    const auto& bindings = setup.traitsFor(slot).bindings();
    if(std::find(bindings.begin(), bindings.end(), found->second) == bindings.end()) return false;
    const auto* spec = art->trait(setup.party[slot].id, found->second);
    if(!spec || !spec->followUpCast) return false;
    pose(setup, slot, "followup_cast");
    if(spec->followUpCastTintFrames)
        triggerTargetFlash(slot, spec->followUpCastTintFrames, spec->followUpCastTintColor, 180);
    return true;
}
void BattleView::beginAttackLeap(const CombatSetup& setup, unsigned actor, bool openingStrike, unsigned targetSlot,
                                 unsigned weaponTier) {
    activeDash.at(actor) = {};
    if(actor < 8 && guardLeaps[actor].phase != GuardLeapState::Phase::Inactive) {
        guardLeaps[actor] = {};
        offsetX[actor] = offsetY[actor] = 0;
    }
    if(actor >= 8 || !setup.units[actor].ally) return;
    attackWeaponTier.at(actor) = weaponTier;
    if(const auto mem = setup.traitsFor(actor).storedTacticMemory()) attackWeaponElement.at(actor) = mem->element;
    const auto* spec = findTraitSpec(setup, actor, "dash");
    if(!spec) return;
    const bool hasAtbBonus =
        targetSlot < 8 && setup.units[targetSlot].active && setup.clock.meters[targetSlot] < CombatClock::fullMeter;
    if(!openingStrike && !hasAtbBonus) return;
    const auto& ds = *spec->dash;
    activeDash.at(actor) = { true, ds.frames, ds.stepX };
    startAfterimage(actor, ds.layers, ds.lagFrames, ds.alphas, ds.fadeFrames, ds.tintRgb);
}
void BattleView::beginGuardLeap(const CombatSetup& setup, unsigned guardSlot, unsigned guardedSlot) {
    if(guardSlot >= 8 || guardedSlot >= 8 || !setup.units[guardSlot].ally || guardSlot == guardedSlot) return;
    const auto* spec = findTraitSpec(setup, guardSlot, "guard_leap");
    if(!spec) return;
    const auto& gl = *spec->guardLeap;
    const size_t distIdx = size_t(std::clamp<int>(std::abs(int(guardSlot) - int(guardedSlot)) - 1, 0, 2));
    auto& st = guardLeaps.at(guardSlot);
    st = {};
    st.phase = GuardLeapState::Phase::Windup;
    st.duration = gl.durationsByDistance.at(distIdx);
    st.deltaX = int(setup.x[guardedSlot]) - 28 - int(setup.x[guardSlot]);
    st.deltaY = int(setup.y[guardedSlot]) - int(setup.y[guardSlot]);
    st.windupFrame = gl.windupFrame;
    st.guardFrame = gl.guardFrame;
    st.approachFrames = gl.approachFrames;
    st.retreatFrames = gl.retreatFrames;
    st.counterFrames = gl.counterFrames;
    frameIds[guardSlot] = st.windupFrame;
}
void BattleView::triggerGuardCounter(const CombatSetup&, unsigned guardSlot) {
    if(guardSlot >= 8) return;
    auto& st = guardLeaps.at(guardSlot);
    if(st.phase == GuardLeapState::Phase::Inactive || st.counterFrames.empty()) return;
    st.pendingCounter = true;
}
bool BattleView::consumeGuardCounterHit(unsigned guardSlot) {
    if(guardSlot >= 8 || !guardCounterHit[guardSlot]) return false;
    guardCounterHit[guardSlot] = false;
    return true;
}
void BattleView::openingIntimidate(const CombatSetup& setup, unsigned actor, unsigned target) {
    if(actor >= 8 || target >= 8 || !setup.units[actor].ally || !setup.units[target].active) return;
    const auto* spec = findTraitSpec(setup, actor, "opening_clip");
    if(!spec) return;
    pose(setup, actor, "opening");
    if(spec->overlayBurst) {
        const auto& ob = *spec->overlayBurst;
        if((ob.kind == "impact_tint_bw" || ob.kind == "impact_tint") && !ob.frames.empty()) {
            const auto box = bounds(setup, target);
            TransientVfxSpec vfx;
            vfx.kind =
                ob.kind == "impact_tint_bw" ? TransientVfxSpec::Kind::ImpactTintBw : TransientVfxSpec::Kind::ImpactTint;
            vfx.x = box[0] + box[2] / 2;
            vfx.y = box[1] + box[3] / 2;
            vfx.depth = box[1] + (box[3] + 1);
            vfx.delay = ob.delayFrames;
            vfx.duration = ob.durationFrames;
            vfx.colorPrimary = ob.palette.empty() ? 0xffffff : ob.palette.at(0);
            vfx.colorSecondary = ob.palette.size() > 1 ? ob.palette.at(1) : 0xffffff;
            vfx.library = frameLibraries.at(actor);
            vfx.frames = ob.frames;
            spawnTransientVfx(std::move(vfx));
        }
    }
    if(spec->screenShake) triggerBattleShake(spec->screenShake->amplitude, spec->screenShake->frames);
    if(spec->targetFlash)
        triggerTargetFlash(target, spec->targetFlash->frames, spec->targetFlash->color,
                           uint8_t(spec->targetFlash->alpha));
}
void BattleView::beginTraitAttack(const CombatSetup& setup, unsigned actor, bool bonusTriggered) {
    activeAttackFollowThrough.at(actor) = false;
    if(!bonusTriggered || actor >= 8 || !setup.units[actor].ally) return;
    const auto* ringSpec = findTraitSpec(setup, actor, "charge_ring");
    if(findTraitSpec(setup, actor, "hitstop_frames") || findTraitSpec(setup, actor, "spark_burst"))
        activeAttackFollowThrough.at(actor) = true;
    if(ringSpec) {
        const auto& cr = *ringSpec->chargeRing;
        const unsigned pause = cr.pauseFrames;
        animPauseTicks.at(actor) = pause;
        const auto box = bounds(setup, actor);
        TransientVfxSpec vfx;
        vfx.kind = TransientVfxSpec::Kind::ChargeRing;
        vfx.x = box[0] + offsetX[actor] + box[2] / 2;
        vfx.y = box[1] + offsetY[actor] + box[3] / 2;
        vfx.depth = box[1] + (box[3] + 1);
        vfx.delay = 0;
        vfx.duration = pause;
        vfx.colorPrimary = cr.color;
        vfx.colorSecondary = 0xffffff;
        vfx.radiusStart = cr.radiusStart;
        vfx.radiusEnd = cr.radiusEnd;
        spawnTransientVfx(std::move(vfx));
    }
}
void BattleView::attackTraitAftermath(const CombatSetup& setup, unsigned actor, unsigned target,
                                      unsigned traitBonusElement, uint64_t traitBonusDamage, bool executed,
                                      bool weaknessHit, bool criticalPierceTriggered) {
    if(criticalPierceTriggered) {
        if(const auto* obSpec = findTraitSpec(setup, actor, "overlay_burst")) {
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "pierce_beam") {
                const auto box = bounds(setup, target);
                const auto& pal = ob.palette;
                TransientVfxSpec vfx;
                vfx.kind = TransientVfxSpec::Kind::PierceBeam;
                vfx.x = box[0] + box[2] / 2;
                vfx.y = box[1] + box[3] / 2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary = pal.at(0);
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
                const unsigned tier =
                    attackWeaponTier[actor] ? attackWeaponTier[actor] : unsigned(setup.traitsFor(actor).sharpArrows());
                if(tier >= 1 && tier < 4) {
                    if(const auto* wrSpec = findTraitSpec(setup, actor, "weapon_recolor");
                       wrSpec && wrSpec->weaponRecolor->tierPresent[tier]) {
                        const auto& tpal = wrSpec->weaponRecolor->tierPalettes[tier];
                        if(!tpal.empty()) vfx.colorPrimary = tpal.back();
                        vfx.colorSecondary = tpal.size() > 1 ? tpal.front() : 0xffffff;
                    }
                }
                spawnTransientVfx(std::move(vfx));
            }
        }
        if(const auto* tfSpec = findTraitSpec(setup, actor, "target_flash")) {
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(weaknessHit) {
        if(const auto* tfSpec = findTraitSpec(setup, actor, "target_flash")) {
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(traitBonusElement > 0 && traitBonusDamage > 0) {
        if(const auto* obSpec = findTraitSpec(setup, actor, "overlay_burst")) {
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "impact_tint" && !ob.frames.empty()) {
                const auto box = bounds(setup, target);
                uint32_t elemColor = ob.palette.at(0);
                if(const auto* wrSpec = findTraitSpec(setup, actor, "weapon_recolor")) {
                    const auto& recolor = *wrSpec->weaponRecolor;
                    if(traitBonusElement < 6 && recolor.elementPresent[traitBonusElement])
                        elemColor = recolor.elementPalettes[traitBonusElement].back();
                }
                TransientVfxSpec vfx;
                vfx.kind = TransientVfxSpec::Kind::ImpactTint;
                vfx.x = box[0] + box[2] / 2;
                vfx.y = box[1] + box[3] / 2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary = elemColor;
                vfx.colorSecondary = 0xffffff;
                vfx.library = frameLibraries.at(actor);
                vfx.frames = ob.frames;
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    const bool triggered = (traitBonusDamage > 0) || executed;
    if(!triggered) {
        activeAttackFollowThrough.at(actor) = false;
        return;
    }
    if(const auto* hs = findTraitSpec(setup, actor, "hitstop_frames")) animPauseTicks.at(actor) = hs->hitstopFrames;
    if(executed) {
        if(const auto* ks = findTraitSpec(setup, actor, "kill_shake")) {
            const auto& sk = *ks->killShake;
            triggerBattleShake(sk.amplitude, sk.frames);
        } else if(const auto* ss = findTraitSpec(setup, actor, "screen_shake")) {
            const auto& sk = *ss->screenShake;
            triggerBattleShake(sk.amplitude, sk.frames);
        }
        if(const auto* kf = findTraitSpec(setup, actor, "kill_flash_frames"))
            triggerTargetFlash(target, kf->killFlashFrames, 0xffffff, 220);
    } else if(const auto* ss = findTraitSpec(setup, actor, "screen_shake")) {
        const auto& sk = *ss->screenShake;
        triggerBattleShake(sk.amplitude, sk.frames);
    }
    if(const auto* sbSpec = findTraitSpec(setup, actor, "spark_burst")) {
        const auto& sb = *sbSpec->sparkBurst;
        const auto box = bounds(setup, target);
        const auto& pal = executed ? sb.killPalette : sb.normalPalette;
        TransientVfxSpec vfx;
        vfx.kind = TransientVfxSpec::Kind::SparkBurst;
        vfx.x = box[0] + box[2] / 2;
        vfx.y = box[1] + box[3] / 2;
        vfx.depth = box[1] + (box[3] + 1);
        vfx.delay = sb.delayFrames;
        vfx.duration = sb.durationFrames;
        vfx.colorPrimary = pal.at(0);
        vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
        spawnTransientVfx(std::move(vfx));
    }
    if(traitBonusDamage > 0) {
        if(const auto* dpSpec = findTraitSpec(setup, actor, "dual_popup")) {
            const auto& dp = *dpSpec->dualPopup;
            staggeredPopup(setup, target, traitBonusDamage, 0 + 1, dp.delayFrames, dp.offsetX, dp.offsetY);
        }
    }
}
void BattleView::skillTraitAftermath(const CombatSetup& setup, unsigned actor, bool, unsigned element,
                                     std::optional<unsigned> markedTarget, unsigned target, uint64_t traitBonusDamage,
                                     bool weaknessHit) {
    if(markedTarget && *markedTarget == target) {
        if(const auto* obSpec = findTraitSpec(setup, actor, "overlay_burst")) {
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "star_spark") {
                const auto box = bounds(setup, target);
                const auto& pal = ob.palette;
                TransientVfxSpec vfx;
                vfx.kind = TransientVfxSpec::Kind::StarSpark;
                vfx.x = box[0] + box[2] / 2;
                vfx.y = box[1] + box[3] / 2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary = pal.at(0);
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
                const unsigned tier =
                    attackWeaponTier[actor] ? attackWeaponTier[actor] : unsigned(setup.traitsFor(actor).sharpArrows());
                if(tier >= 1 && tier < 4) {
                    if(const auto* wrSpec = findTraitSpec(setup, actor, "weapon_recolor");
                       wrSpec && wrSpec->weaponRecolor->tierPresent[tier]) {
                        const auto& tpal = wrSpec->weaponRecolor->tierPalettes[tier];
                        if(!tpal.empty()) vfx.colorPrimary = tpal.back();
                        vfx.colorSecondary = tpal.size() > 1 ? tpal.front() : 0xffffff;
                    }
                }
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    if(weaknessHit) {
        if(const auto* tfSpec = findTraitSpec(setup, actor, "target_flash")) {
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(traitBonusDamage > 0) {
        if(element > 0 && findTraitSpec(setup, actor, "weapon_recolor")) {
            const auto box = bounds(setup, target);
            TransientVfxSpec vfx;
            vfx.kind = TransientVfxSpec::Kind::SwordQi;
            vfx.x = box[0] + box[2] / 2;
            vfx.y = box[1] + box[3] / 2;
            vfx.depth = box[1] + (box[3] + 1);
            vfx.delay = 9;
            vfx.duration = 7;
            vfx.colorPrimary = 0xffff92;
            vfx.colorSecondary = 0xffffff;
            spawnTransientVfx(std::move(vfx));
        }
        if(const auto* dpSpec = findTraitSpec(setup, actor, "dual_popup")) {
            const auto& dp = *dpSpec->dualPopup;
            staggeredPopup(setup, target, traitBonusDamage, 1, dp.delayFrames, dp.offsetX, dp.offsetY);
        }
    }
}
} // namespace tt
