#pragma once
#include "tt/audio/requests.hpp"
#include "tt/battle/presentation.hpp"
#include "tt/rules/combat.hpp"
#include "tt/inventory/inventory.hpp"
#include "tt/render/palette.hpp"
#include "tt/core/palette.hpp"
#include "tt/core/tile_data.hpp"
#include "tt/render/effect_motion.hpp"
#include "tt/content/battle_art_catalog.hpp"
#include "tt/content/character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/render/battle_overlays.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
namespace tt {
enum class BattleNotice {
    Victory,
    Experience,
    Gold,
    Level,
    Learned,
    Defeat,
    EscapeAttempt,
    EscapeFailed,
    Escaped,
    EnemyDeparture
};
struct TransientVfxSpec {
    enum class Kind { ChargeRing, SparkBurst, PierceBeam, StarSpark, SwordQi, ImpactTint, ImpactTintBw };
    Kind kind = Kind::SparkBurst;
    int x = 0, y = 0, depth = 0;
    unsigned delay = 0, duration = 8;
    // The effects paint in 24-bit RGB; the palette words are decoded once at
    // the configuration boundary.
    uint32_t colorPrimary = 0xffffff, colorSecondary = 0xdbdbdb;
    std::string library{};
    std::vector<unsigned> frames{};
    std::array<int, 4> cropRect{};
    int radiusStart = 14, radiusEnd = 4;
};
class BattleView : public BattlePresentationDriver {
public:
    explicit BattleView(const Content& content);
    ~BattleView() override;
    void begin(const CombatSetup& setup);
    void end() noexcept;
    void beginOpening();
    bool stepOpening();
    void step(const CombatSetup& setup, uint8_t raster = 0);
    std::vector<uint32_t> render(const CombatSetup& setup, bool windowDetail = false) const;
    BattleMotionProgress advanceMotion(BattleMotion motion, const CombatSetup& setup, unsigned actor) override;
    BattleFeedback feedback(BattleCue cue, const CombatSetup& setup, unsigned actor) const override;
    void cancelMotion(unsigned actor, bool returnToStart);
    void resetCastPosition(unsigned actor);
    void prepareSwitchIn(const CombatSetup& setup, unsigned actor);
    void markEnemyCaster(unsigned actor) { flashWhite.at(actor) = true; }
    void walkOff(const CombatSetup& setup);
    void pose(const CombatSetup& setup, unsigned slot, const std::string& name);
    void hurt(const CombatSetup& setup, unsigned slot, bool landed);
    void hit(const CombatSetup& setup, unsigned slot, unsigned kind);
    void attackImpact(const CombatSetup& setup, unsigned actor, unsigned target);
    void splashImpact(const CombatSetup& setup, unsigned actor, unsigned target);
    void healPopup(const CombatSetup& setup, unsigned caster, unsigned target, uint64_t totalAmount,
                   uint64_t baseRestored, uint64_t bonusRestored, bool boostedByTrait);
    bool hasDualPopupTrait(const CombatSetup& setup, unsigned slot) const;
    bool hasComboClip(const CombatSetup& setup, unsigned slot) const;
    bool hasRetryClip(const CombatSetup& setup, unsigned slot) const;
    bool beginItemCast(const CombatSetup& setup, unsigned slot);
    bool beginFollowUpCast(const CombatSetup& setup, unsigned slot);
    bool isAtAttackPosition(unsigned slot) const { return offsetX.at(slot) != 0; }
    void beginTraitAttack(const CombatSetup& setup, unsigned actor, bool bonusTriggered);
    void beginAttackLeap(const CombatSetup& setup, unsigned actor, bool openingStrike, unsigned targetSlot,
                         unsigned weaponTier = 0);
    void openingIntimidate(const CombatSetup& setup, unsigned actor, unsigned target);
    void beginGuardLeap(const CombatSetup& setup, unsigned guardSlot, unsigned guardedSlot);
    void triggerGuardCounter(const CombatSetup& setup, unsigned guardSlot);
    bool consumeGuardCounterHit(unsigned guardSlot);
    bool hasActiveGuardLeap(unsigned guardSlot) const {
        return guardSlot < 8 && guardLeaps[guardSlot].phase != GuardLeapState::Phase::Inactive;
    }
    void attackTraitAftermath(const CombatSetup& setup, unsigned actor, unsigned target, unsigned traitBonusElement,
                              uint64_t traitBonusDamage, bool executed, bool weaknessHit, bool criticalPierceTriggered);
    void skillTraitAftermath(const CombatSetup& setup, unsigned actor, bool fromItem, unsigned element,
                             std::optional<unsigned> markedTarget, unsigned target, uint64_t traitBonusDamage,
                             bool weaknessHit);
    void popup(const CombatSetup& setup, unsigned slot, uint64_t amount, unsigned kind,
               std::optional<uint32_t> color = {});
    void hpCostPopup(const CombatSetup& setup, unsigned slot, uint64_t amount);
    void staggeredPopup(const CombatSetup& setup, unsigned slot, uint64_t amount, unsigned kind, unsigned delayFrames,
                        int offsetX = 6, int offsetY = 0);
    std::vector<BattlePopup> activePopups(unsigned slot) const { return overlays.slotPopups(slot); }
    unsigned popupKind(unsigned slot) const {
        const auto* popup = overlays.popup(slot);
        return popup ? popup->kind : 0;
    }
    void startAfterimage(unsigned slot, unsigned layers, unsigned lagFrames, std::vector<uint8_t> alphas,
                         unsigned fadeFrames, std::array<uint8_t, 3> tintRgb);
    void stopAfterimage(unsigned slot, bool immediate = false);
    void triggerBattleShake(unsigned amplitude, unsigned frames);
    void triggerTargetFlash(unsigned slot, unsigned frames, uint32_t rgbColor, uint8_t alpha = 168);
    void spawnTransientVfx(TransientVfxSpec spec);
    void showEnemyTraitNotice(const std::string& utf8Name, unsigned durationFrames = 22);
    void showEnemyTraitNotice(const std::vector<unsigned>& glyphIds, unsigned durationFrames = 22);
    int battleShakeOffsetY() const { return battleShake.offsetY; }
    bool hasTargetFlash(unsigned slot) const { return targetFlashes.at(slot).ticks > 0; }
    bool hasAfterimage(unsigned slot) const { return afterimages.at(slot).active || afterimages.at(slot).fading; }
    size_t transientVfxCount() const { return transientVfx.size(); }
    std::optional<std::string> activeEnemyTraitNotice() const {
        return enemyTraitFlash.ticks ? std::optional<std::string>{ enemyTraitFlash.label } : std::nullopt;
    }
    const std::string& activeInspectTraits() const { return lastInspectTraits; }
    void castNotice(unsigned identity, bool item, bool enemy);
    void criticalNotice(bool enemy);
    void clearNotice() { bannerKind = -1; }
    void resultNotice(BattleNotice notice, unsigned actor = 0, uint64_t value = 0, unsigned skill = 0,
                      bool enemy = false);
    void resultLoot(const LootLine& reward);
    const std::optional<LootLine>& lootNotice() const { return currentLoot; }
    void fadeOut();
    bool skillEffect(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& targets,
                     unsigned caster = 8);
    bool summonedSkillEffect(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& targets,
                             unsigned caster);
    bool summonPreludeActive() const;
    bool itemEffect(const CombatSetup& setup, unsigned item, unsigned target);
    unsigned activeSkillEffect() const;
    unsigned activeItemEffect() const;
    void ko(unsigned slot) { koPending.at(slot) = true; }
    std::vector<SoundCommand> soundRequests;
    SoundCommand attackSound(const CombatSetup& setup, unsigned slot) const;
    const std::string& frameLibrary(unsigned slot) const { return frameLibraries.at(slot); }
    const std::vector<uint8_t>& tileAtlas() const { return atlas; }
    const Palette& colors() const { return palette; }
    std::array<uint32_t, 16> partyColors() const {
        std::array<uint32_t, 16> result{};
        std::copy_n(palette.begin(), 16, result.begin());
        return result;
    }
    void setPartyColor(unsigned index, uint32_t color) {
        if(index >= 16 || (color & ~0xffffffu)) throw std::runtime_error("Invalid party color");
        palette[index] = color;
    }
    std::array<int, 2> targetCursorPosition(const CombatSetup& setup, unsigned slot) const;
    std::array<int, 4> unitBounds(const CombatSetup& setup, unsigned slot) const { return bounds(setup, slot); }
    unsigned windowPosition() const;
    const auto& actorFrames() const { return frameIds; }
    const auto& actorOffsetX() const { return offsetX; }
    const auto& actorOffsetY() const { return offsetY; }
    const auto& actorFlashes() const { return flash; }
    const auto& actorWhiteFlashes() const { return flashWhite; }
    const auto& actorFlippedX() const { return flipX; }

private:
    std::array<unsigned, 8> frameIds{};
    std::array<int, 8> offsetX{}, offsetY{};
    std::array<bool, 8> flash{}, flashWhite{}, flipX{};
    struct MotionState {
        std::optional<BattleMotion> kind;
        unsigned elapsed = 0;
    };
    std::array<MotionState, 8> motions{};
    bool skillEffectActive() const;
    bool busy() const;
    bool finishesAttackClip(const CombatSetup& setup, unsigned slot) const;
    unsigned normalHitKind(const CombatSetup& setup, unsigned slot) const;
    const Content& content;
    std::shared_ptr<const BattleArtCatalog> art;
    std::optional<LootLine> currentLoot;
    std::shared_ptr<const CharacterResources> characterResources;
    std::map<std::string, SpriteBank> characterBanks;
    std::string effectSpritesLibrary;
    std::optional<SpriteBank> backgroundBank, foregroundBank, traitStatusBank;
    struct EnemyVisual {
        unsigned width = 0, height = 0;
        std::string sprite;
        bool authored = false;
        unsigned paletteOffset = 0;
        std::vector<uint32_t> palette;
    };
    std::map<unsigned, EnemyVisual> enemyVisuals;
    std::array<uint32_t, 16> partyBasePalette{};
    std::array<uint32_t, 10> enemyBasePalette{};
    std::vector<std::array<int, 2>> defaultTargetShake;
    std::array<uint32_t, 4> enemyKoColors{};
    std::string uiTilesKey, digitTilesKey;
    unsigned activeBackgroundKind = 0;
    std::string backgroundOverrideKey;
    std::map<unsigned, std::string> characterLibraries, hitLibraries;
    std::map<unsigned, unsigned> characterHitKinds;
    std::map<unsigned, bool> attackClipCompletion;
    std::map<unsigned, uint16_t> comboClipTraits, openingClipTraits, retryClipTraits, itemCastTraits,
        followUpCastTraits;
    std::map<unsigned, std::vector<BattleGlyph>> characterLevelNames;
    std::array<std::string, 8> frameLibraries;
    std::vector<uint8_t> atlas = std::vector<uint8_t>(interfaceAtlasBytes, 0);
    // Overlay buffers reused by every frame of a battle.
    mutable std::vector<bool> priorityBuffer, occupiedBuffer;
    mutable std::vector<uint32_t> shakeBuffer;
    std::map<std::string, std::shared_ptr<const std::string>> bankCache;
    Palette palette{};
    Palette openingPalette{};
    // Banners and weapon recolours are resolved once, so a frame never reads JSON.
    std::vector<BattleBannerSpec> banners;
    std::unordered_map<unsigned, std::vector<BattleTraitArt::WeaponRecolor>> weaponRecolors;
    // The brightness the party fades through while the battle opens and closes.
    int partyBrightness = 0;
    std::array<uint16_t, 72> openingLines{};
    std::array<uint8_t, 36> openingDelays{};
    unsigned openingTicks = 0;
    bool openingActive = false;
    std::array<unsigned, 8> frameIndices{}, ticks{}, signalCounts{}, hurtTicks{}, koTicks{}, standingTicks{},
        animPauseTicks{};
    std::array<bool, 8> stopped{}, hurtPending{}, hurtLanded{}, koPending{}, activeAttackFollowThrough{};
    std::array<int, 8> recoil{};
    std::array<std::string, 8> modes;
    struct Effect {
        bool active = false, stopped = false;
        unsigned kind = 0, index = 0, ticks = 0, frame = 0;
        int x = 0, y = 0, depth = 0;
        std::string library;
        std::vector<uint32_t> tintPalette;
    };
    std::array<Effect, 8> effects;
    BattleOverlays overlays;
    class EffectInstance;
    std::unique_ptr<EffectInstance> skillPlayback;
    std::array<uint16_t, 91> orbitSine{};
    bool startEffect(const CombatSetup& setup, unsigned identity, const std::vector<unsigned>& targets, bool item,
                     unsigned caster = 8);
    int bannerKind = -1;
    void loadBank(const std::string& key, unsigned tile);
    void loadNameGlyph(unsigned glyph, unsigned tile, unsigned ink, unsigned paper);
    void actionNotice(const std::vector<uint32_t>& glyphs, bool enemy);
    struct AfterimageSample {
        unsigned frame = 0;
        int x = 0, y = 0, depth = 0;
        std::string library{};
    };
    struct AfterimageState {
        bool active = false, fading = false;
        unsigned layers = 0, lagFrames = 2, fadeFrames = 6, fadeRemaining = 0;
        std::vector<uint8_t> alphas;
        std::array<uint8_t, 3> tintRgb{ 140, 190, 235 };
        std::vector<AfterimageSample> history;
    };
    struct BattleShakeState {
        unsigned amplitude = 0, ticks = 0;
        int offsetY = 0;
    };
    struct TargetFlashState {
        unsigned ticks = 0;
        uint32_t color = 0xffffff;
        uint8_t alpha = 168;
    };
    struct TransientVfxInstance {
        TransientVfxSpec spec;
        unsigned age = 0;
    };
    struct EnemyTraitFlashState {
        unsigned ticks = 0, count = 0;
        std::string label;
        std::array<unsigned, 4> glyphs{};
    };
    struct DashSpecState {
        bool active = false;
        unsigned frames = 7;
        int stepX = -4;
    };
    struct GuardLeapState {
        enum class Phase { Inactive, Windup, Approach, Holding, Counter, Retreat };
        Phase phase = Phase::Inactive;
        unsigned duration = 14, elapsed = 0, counterIdx = 0, counterTicks = 0;
        int deltaX = 0, deltaY = 0;
        unsigned windupFrame = 0, guardFrame = 0;
        bool impactSeen = false, pendingCounter = false;
        std::vector<unsigned> approachFrames, retreatFrames;
        std::vector<std::array<unsigned, 2>> counterFrames;
    };
    std::array<DashSpecState, 8> activeDash{};
    std::array<GuardLeapState, 8> guardLeaps{};
    std::array<bool, 8> guardCounterHit{};
    std::array<unsigned, 8> attackWeaponElement{};
    std::array<unsigned, 8> attackWeaponTier{};
    std::array<AfterimageState, 8> afterimages{};
    BattleShakeState battleShake{};
    std::array<TargetFlashState, 8> targetFlashes{};
    std::vector<TransientVfxInstance> transientVfx;
    EnemyTraitFlashState enemyTraitFlash{};
    std::string lastInspectTraits{};
    unsigned weaponBreathTicks = 0;
    void clearNonBlockingVfx() noexcept;
    void stepNonBlockingVfx(const CombatSetup& setup);
    void renderTransientVfx(std::vector<uint32_t>& pixels, unsigned scale) const;
    void renderTextBanner(std::vector<uint32_t>& pixels, unsigned bannerIndex, const unsigned* glyphs, unsigned count,
                          unsigned scale) const;
    const BattleTraitArt* findTraitSpec(const CombatSetup& setup, unsigned slot, const char* key,
                                        uint16_t* traitIdOut = nullptr) const;
    const BattleClip& animation(const CombatSetup& setup, unsigned slot) const;
    std::array<int, 4> bounds(const CombatSetup& setup, unsigned slot) const;
};
}
