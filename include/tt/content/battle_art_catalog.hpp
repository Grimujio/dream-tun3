#pragma once
#include "tt/core/tile_data.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace tt {
struct Content;

// One authored frame: a sprite-bank frame id and its display duration.
struct BattleClipFrame {
    unsigned frame = 0;
    unsigned ticks = 0;
};
struct BattleClip {
    std::vector<BattleClipFrame> frames;
    std::vector<unsigned> signals;
    bool loop = false;
    // Clear the particle image once the clip stops instead of holding its last frame.
    bool clearOnStop = false;
    int blinkFrom = -1;
};
struct BattleGlyph {
    uint32_t code = 0x3000;
    uint32_t tile = 0;
};
struct BattleBannerSpec {
    unsigned x = 0, y = 0, width = 0, height = 0;
    std::vector<TileCell> cells;
};
struct BattleImageBank {
    std::string file;
    size_t bytes = 0;
};
struct BattleBackgroundArt {
    std::array<uint32_t, 16> palette{};
};
struct BattleOverlaySpec {
    std::vector<int> popupPath;
    std::array<uint32_t, 5> popupColors{};
    std::map<unsigned, BattleClip> statusClips;
};
struct BattleResultLabels {
    std::vector<uint32_t> received;
    std::vector<uint32_t> pending;
};
struct BattleHitArt {
    BattleClip animation;
    std::vector<uint32_t> palette;
    int x = 0, y = 0;
    std::string library;
};
struct BattleTraitArt {
    struct DualPopup {
        unsigned delayFrames = 0;
        int offsetX = 0, offsetY = 0;
    };
    struct Dash {
        unsigned frames = 0;
        int stepX = 0;
        unsigned layers = 0, lagFrames = 0, fadeFrames = 0;
        std::vector<uint8_t> alphas;
        std::array<uint8_t, 3> tintRgb{140, 190, 235};
    };
    struct GuardLeap {
        std::array<unsigned, 3> durationsByDistance{};
        unsigned windupFrame = 0, guardFrame = 0;
        std::vector<unsigned> approachFrames, retreatFrames;
        std::vector<std::array<unsigned, 2>> counterFrames;
    };
    struct ChargeRing {
        unsigned pauseFrames = 0;
        uint32_t color = 0;
        int radiusStart = 0, radiusEnd = 0;
    };
    struct SparkBurst {
        unsigned delayFrames = 0, durationFrames = 0;
        std::vector<uint32_t> normalPalette, killPalette;
    };
    struct OverlayBurst {
        std::string kind;
        std::vector<uint32_t> palette;
        unsigned delayFrames = 0, durationFrames = 0;
        std::vector<unsigned> frames;
    };
    struct TargetFlash {
        unsigned frames = 0;
        uint32_t color = 0;
        unsigned alpha = 168;
    };
    struct Shake {
        unsigned amplitude = 0, frames = 0;
    };
    struct WeaponRecolor {
        std::array<int, 4> cropRect{};
        std::unordered_map<std::string, std::array<int, 4>> frameRects;
        std::array<std::vector<uint32_t>, 6> elementPalettes;
        std::array<bool, 6> elementPresent{};
        std::array<std::vector<uint32_t>, 4> tierPalettes;
        std::array<bool, 4> tierPresent{};
    };

    bool silent = false;
    std::optional<BattleClip> comboClip, openingClip, retryClip, itemCast, followUpCast;
    unsigned itemCastTintFrames = 0, followUpCastTintFrames = 0;
    uint32_t itemCastTintColor = 0, followUpCastTintColor = 0;
    std::optional<DualPopup> dualPopup;
    std::optional<Dash> dash;
    std::optional<GuardLeap> guardLeap;
    std::optional<ChargeRing> chargeRing;
    bool hasHitstopFrames = false;
    unsigned hitstopFrames = 0;
    std::optional<SparkBurst> sparkBurst;
    std::optional<OverlayBurst> overlayBurst;
    std::optional<TargetFlash> targetFlash;
    std::optional<Shake> killShake, screenShake;
    bool hasKillFlashFrames = false;
    unsigned killFlashFrames = 0;
    std::optional<WeaponRecolor> weaponRecolor;
};
struct BattlePartyArt {
    unsigned id = 0;
    std::string library, file;
    unsigned hitKind = 0;
    bool finishAttackClip = false;
    unsigned attackSound = 0;
    std::unordered_map<std::string, BattleClip> clips;
    std::map<uint16_t, BattleTraitArt> traits;
    std::vector<BattleGlyph> levelName;
    std::vector<unsigned> inspectionFrames, diveFrames;
};
struct BattleEnemyArt {
    unsigned width = 0, height = 0;
    std::string sprite;
    bool authored = false;
    unsigned paletteOffset = 0;
    std::vector<uint32_t> palette;
};
enum class BattleEffectFamily {
    AlternatingVolley, CenteredSigils, ChargedGroup, ChargedProjectile, DrainStreams, DriftingImpact, EscapeSmoke,
    FallingImpacts, FallingSparks, FrostPulse, GroupHealing, HealingMotes, HeroDive, HeroFlare,
    HorizontalGusts, IceQueen, IceVeil, Inspection, MonkScene, PoisonMist, Revival,
    RisingFlare, RisingShower, RockVolley, RowStorm, SerpentScene, SevenOrbs, SkyFigure,
    SnowField, StaggeredImpacts, StaggeredTempest, StatOrbits, SummonPortrait, SummonScene, SustainedQuake,
    SweepingRider, SwordServant, TargetBurst, WindField, WindPortrait, CureSparkles, RecoveryOrbits
};
struct BattleTrajectory {
    std::vector<std::array<int, 2>> steps;
    bool repeats = false, removes = false;
    int blinkFrom = -1;
};
struct BattleEffectDef {
    BattleEffectFamily family = BattleEffectFamily::CureSparkles;
    std::array<uint32_t, 13> palette{};
    BattleClip animation;
    std::optional<BattleClip> impactAnimation, carrierAnimation, auraAnimation, splashAnimation;
    std::vector<BattleClip> animations;
    std::vector<uint32_t> blackBackground, brightColors, flashColors, pinkColors, pulseColors, revealColors,
        whiteColors;
    std::vector<int> columnWave, hiddenEnemies, lineScroll, motionY, orbitFrames, rowDeltas, rowPattern;
    // Sprite frames the playback selects by family rather than from a table.
    std::vector<unsigned> stageFrames;
    std::vector<std::vector<int>> placements, impacts, motion, motionXY, panelFonts, debris, resetOffsets, slashes,
        snowflakes, targets;
    std::vector<BattleTrajectory> trajectories;
    std::optional<BattleTrajectory> trajectory;
    std::vector<int> elements;
    unsigned sound = 0, startSound = 0, impactSound = 0;
    unsigned frame = 0;
    unsigned mode = 0;
    unsigned copies = 1;
    unsigned cycles = 0;
    unsigned restoreCycles = 3;
    unsigned restoreDelay = 3;
    bool hasRestoreCycles = false;
    int delayedSoundLimit = -1;
    bool group = false, fixedDepth = false, relative = false, driftWhenBlink = false;
};
struct BattleSummonPrelude {
    BattleClip dropAnimation, moteAnimation, exitAnimation;
    std::vector<std::array<int, 3>> placements;
};

// Every battle presentation table is decoded once when Content first exposes
// it. The render layer consumes these immutable records and never reads JSON.
class BattleArtCatalog {
public:
    explicit BattleArtCatalog(const Content& content);

    const BattleOverlaySpec& overlays() const { return overlaySpec; }
    const std::vector<int>& partyLeapY() const { return leapY; }
    const std::vector<int>& popupPath() const { return overlaySpec.popupPath; }
    const std::vector<std::array<int, 2>>& targetShake() const { return shakePath; }
    const std::array<uint32_t, 16>& partyPalette() const { return partyRow; }
    const std::array<uint32_t, 10>& enemyPalette() const { return enemyRow; }
    const std::array<uint32_t, 4>& enemyKoColors() const { return koColors; }
    const std::array<uint16_t, 91>& orbitSine() const { return sine; }
    const std::vector<BattleBannerSpec>& banners() const { return bannerSpecs; }
    const std::map<unsigned, BattleBackgroundArt>& backgrounds() const { return backgroundArt; }
    const BattleSummonPrelude& summonPrelude() const { return summonArt; }
    const std::array<uint32_t, 13>* summonForm(unsigned skill) const;
    const BattleEffectDef* skillEffect(unsigned skill) const;
    const BattleEffectDef* itemEffect(unsigned item) const;
    const std::vector<BattleHitArt>& hits() const { return hitArt; }
    const std::string& effectSprites() const { return effectSpritesKey; }
    const std::string& backgroundSprites() const { return backgroundSpritesKey; }
    const std::string& foregroundSprites() const { return foregroundSpritesKey; }
    const std::string& uiTiles() const { return uiTilesKey; }
    const std::string& digitTiles() const { return digitTilesKey; }
    const BattleImageBank& imageBank(const std::string& key) const;
    const std::map<unsigned, BattlePartyArt>& parties() const { return partyArt; }
    const std::map<unsigned, BattleEnemyArt>& enemies() const { return enemyArt; }
    const BattlePartyArt* party(unsigned characterId) const;
    const BattleEnemyArt* enemy(unsigned enemyId) const;
    const BattleTraitArt* trait(unsigned characterId, uint16_t traitId) const;
    const std::vector<uint32_t>& skillNameGlyphs(unsigned skill) const;
    const std::vector<uint32_t>& itemNameGlyphs(unsigned item) const;
    const BattleResultLabels& resultLabels() const { return labels; }
    const std::vector<BattleGlyph>& resultNotice(unsigned notice) const;
    const std::vector<BattleGlyph>& levelNameLayout() const { return levelNames; }
    const std::vector<uint32_t>& criticalNotice(bool enemy) const { return enemy ? criticalEnemy : criticalParty; }
    const std::vector<uint8_t>& rewardDigits() const { return rewardDigitTiles; }
    const std::string& statusIconsFile() const { return iconsFile; }

private:
    BattleOverlaySpec overlaySpec;
    std::vector<int> leapY;
    std::vector<std::array<int, 2>> shakePath;
    std::array<uint32_t, 16> partyRow{};
    std::array<uint32_t, 10> enemyRow{};
    std::array<uint32_t, 4> koColors{};
    std::array<uint16_t, 91> sine{};
    std::vector<BattleBannerSpec> bannerSpecs;
    std::map<unsigned, BattleBackgroundArt> backgroundArt;
    BattleSummonPrelude summonArt;
    std::map<unsigned, std::array<uint32_t, 13>> summonForms;
    std::map<unsigned, BattleEffectDef> skillEffects;
    std::map<unsigned, BattleEffectDef> itemEffects;
    std::vector<BattleHitArt> hitArt;
    std::map<unsigned, std::string> hitLibraries;
    std::map<std::string, BattleImageBank> imageBanks;
    std::map<unsigned, BattlePartyArt> partyArt;
    std::map<unsigned, BattleEnemyArt> enemyArt;
    std::map<unsigned, std::vector<uint32_t>> skillGlyphs, itemGlyphs;
    BattleResultLabels labels;
    std::map<unsigned, std::vector<BattleGlyph>> notices;
    std::vector<BattleGlyph> levelNames;
    std::vector<uint32_t> criticalParty, criticalEnemy;
    std::vector<uint8_t> rewardDigitTiles;
    std::string effectSpritesKey, backgroundSpritesKey, foregroundSpritesKey;
    std::string uiTilesKey, digitTilesKey, iconsFile;
};
} // namespace tt
