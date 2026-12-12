#pragma once
#include "battle_render_common.hpp"
#include "tt/render/battle_view.hpp"

namespace tt {
class BattleView::EffectInstance {
public:
    explicit EffectInstance(BattleView& owner);
    void startEffect(const CombatSetup& setup, const BattleEffectDef& effect, unsigned skill,
                     const std::vector<unsigned>& selected, bool item, unsigned caster, bool summonPrepared = false);
    void startSummon(const CombatSetup& setup, unsigned skill, const std::vector<unsigned>& selected, unsigned caster);
    void beforeActors(const CombatSetup& setup, uint8_t raster, bool flicker = true);
    void afterActors();
    bool active() const;
    bool skillActive() const;
    bool summonActive() const;
    bool isSummonPlayback() const { return summonActive() || effectSummonPrepared; }
    bool impactReady() const { return !skillActive(); }
    unsigned skillId(bool item) const;
    std::string effectSpriteGroup() const {
        if(summonActive() && !skillEffectRunning) return "summon_prelude";
        return (effectIsItem ? "item_" : "skill_") + std::to_string(effectSkill);
    }
    void cancel() noexcept;

private:
    friend class BattleView;
    using Family = BattleEffectFamily;
    using Update = void (EffectInstance::*)(const CombatSetup&, uint8_t);
    BattleView& view;
    const BattleEffectDef* definition = nullptr;
    Family family = Family::CureSparkles;
    Update update = nullptr;
    Palette initialPalette;
    std::string initialBackgroundOverride;
    std::array<int, 8> initialX, initialY;
    struct ForegroundLayer {
        enum class Mode { None, Image, SkyRows, Inspection };
        Mode mode = Mode::None;
        std::string frameKey;
        unsigned clipLeft = 0, clipRight = 512;
        bool tileRepeat = false, invertClip = false;
        bool fillRightSolid = false;
        std::string rightSolidKey;
        std::array<std::string, 32> rowKeys{};
        struct InspectGlyph {
            unsigned x = 0;
            std::string key;
        };
        std::vector<InspectGlyph> inspectGlyphs;
        std::vector<TileCell> inspectTextTiles;
        std::array<std::array<uint32_t, inspectionNumberHeight>, inspectionNumberLeft.size()> inspectNumberRows{};
        void clear() {
            mode = Mode::None;
            frameKey.clear();
            clipLeft = 0;
            clipRight = 512;
            tileRepeat = false;
            invertClip = false;
            fillRightSolid = false;
            rightSolidKey.clear();
            rowKeys = {};
            inspectGlyphs.clear();
            inspectTextTiles.clear();
            inspectNumberRows = {};
        }
        bool active() const { return mode != Mode::None; }
    };
    struct Particle {
        std::string library;
        unsigned frame = 0, index = 0, ticks = 0, delay = 0;
        unsigned motion = 0, period = 0, countdown = 0;
        bool stopped = false, active = false, recolor = false, blink = false, hidden = false;
        int x = 0, y = 0, depth = 0, originX = 0, originY = 0;
        uint16_t angle = 0;
        EffectLine line;
        EffectPath path;
    };
    std::array<Particle, 43> particles{};
    unsigned effectSkill = 0, effectTicks = 0, effectCaster = 8, effectCasterId = 0;
    bool effectCasterHidden = false;
    bool skillEffectRunning = false, effectSpritesRunning = false, effectIsItem = false, effectLinesRunning = false,
         effectPathsRunning = false;
    enum class SkillStage {
        Particles,
        GroupFade,
        GroupFlash,
        ReviveDarken,
        ReviveAnimation,
        RevivePulse,
        ReviveRestore,
        ItemDarken,
        ItemOrbit,
        ItemRestore,
        ImpactDarken,
        ImpactMotion,
        ImpactRestore,
        BurstDarken,
        BurstAnimation,
        BurstRestore,
        GustDarken,
        GustMotion,
        GustRestore,
        MeteorDarken,
        MeteorAnimation,
        MeteorRestore,
        FallDarken,
        FallAnimation,
        FallRestore,
        UtilityDarken,
        UtilityOrbit,
        UtilityPulse,
        UtilityRestore,
        SmokeDarken,
        SmokeAnimation,
        SmokeRestore,
        VolleyDarken,
        VolleyAnimation,
        VolleyRestore,
        ChargedDarken,
        ChargedWindup,
        ChargedTravel,
        ChargedImpact,
        ChargedRestore,
        TempestDarken,
        TempestAnimation,
        TempestWait,
        TempestRestore,
        SparksStart,
        SparksFall,
        SparksRestore,
        QuakeDarken,
        QuakeShake,
        QuakeRestore,
        PoisonDarken,
        PoisonParticles,
        PoisonFadeSprites,
        PoisonRestore,
        InspectDarken,
        InspectClones,
        InspectInfo,
        InspectWait,
        InspectRestore,
        DrainDarken,
        DrainWait,
        DrainStreams,
        DrainFinish,
        DrainHold,
        DrainRestore,
        FrostDarken,
        FrostPulse,
        FrostHold,
        FrostRestore,
        ChargedGroupTravel,
        ChargedGroupWait,
        RiderDarken,
        RiderBrighten,
        RiderExit,
        RiderSweep,
        RiderImpacts,
        RiderRestore,
        ShowerDarken,
        ShowerRise,
        ShowerFall,
        ShowerFinish,
        ShowerRestore,
        FlareDarken,
        FlareWindup,
        FlareImpact,
        FlareRestore,
        OrbsDarken,
        OrbsMotion,
        OrbsFinish,
        OrbsRestore,
        WindDarken,
        WindTravel,
        WindHold,
        WindRestore,
        SnowDarken,
        SnowImpacts,
        SnowRestore,
        DiveDarken,
        DiveTint,
        DiveRise,
        DiveFall,
        DiveKnock,
        DiveReturn,
        DiveRestore,
        SceneDarken,
        SceneReveal,
        SceneWait,
        SceneBrighten,
        SceneFrames,
        SceneFinish,
        SceneRebuild,
        SceneRestore,
        PortraitDarken,
        PortraitReveal,
        PortraitImpacts,
        PortraitSlide,
        IceBrighten,
        IceReveal,
        IceSavedTint,
        IceWait,
        IceCover,
        IceFall,
        IceFinish,
        RockDarken,
        RockMoving,
        RockWait,
        RockRestore,
        StormDarken,
        StormPaths,
        StormRow,
        StormReveal,
        StormBrightenWait,
        StormField,
        StormPulse,
        StormPulseStop,
        StormWhiteExit,
        StormRestore,
        SkyDarken,
        SkyDescend,
        SkyRows,
        SkyBrightenWait,
        SkySlide,
        SkyTrails,
        MonkBrighten,
        MonkReveal,
        MonkRise,
        MonkHold,
        MonkFall,
        MonkPaths,
        MonkParticleWhite,
        MonkSceneWhite,
        MonkRestore,
        WindPortraitDarken,
        WindPortraitReveal,
        WindPortraitMotes,
        WindPortraitBlack,
        WindPortraitWhite,
        WindPortraitRestore,
        QueenDarken,
        QueenApproach,
        QueenWhite,
        QueenSlide,
        QueenRestore,
        SwordDarken,
        SwordReveal,
        SwordFall,
        SwordHide,
        SerpentReveal,
        SerpentEffectRestore,
        SerpentRise,
        SerpentBrighten,
        SerpentRestore
    };
    SkillStage skillStage = SkillStage::Particles;
    TargetShake targetShake;
    LineScroll foregroundScroll, backgroundScroll;
    WindowFlash windowFlash;
    LineReveal lineReveal;
    std::array<int, 144> foregroundWipe{};
    ForegroundLayer fg;
    bool backgroundRepeat = false, fadeToSaved = false, rowShearActive = false;
    int foregroundVertical = 0;
    std::array<int, 16> backgroundColumns{};
    bool columnScrollActive = false;
    bool skyTrailsClosing = false;
    PaletteFade paletteFade;
    PaletteFlash paletteFlash;
    PaletteBurst paletteBurst;
    PaletteCycle paletteCycle;
    PaletteAlternation palettePulse;
    Palette effectBasePalette{}, effectScenePalette{};
    std::array<uint32_t, 16> effectRestoreColors{};
    enum class SummonStage {
        Inactive,
        Loading,
        Loaded,
        Descending,
        LandAnimation,
        Motes,
        Brighten,
        Rise,
        Exit,
        PrepareSkill,
        LoadSkill,
        PrepareForm,
        LoadForm,
        FinishPrepare,
        Ready
    };
    SummonStage summonStage = SummonStage::Inactive;
    unsigned summonSkillId = 0;
    std::vector<unsigned> summonTargets;
    std::array<uint32_t, 16> preparedEffectPalette{};
    bool effectSummonPrepared = false;
    std::array<bool, 8> partyHidden{};
    std::array<bool, 8> effectTint{};
    std::array<int, 8> effectDepth{};
    std::vector<unsigned> effectTargets;
    unsigned pulseCount = 0;
    bool pulseOn = false;
    bool flickerEnabled = true;
    int effectAnchorX = 0, effectAnchorY = 0;
    void setForegroundImage(std::string key, unsigned clipL = 0, unsigned clipR = 512);
    void startSupportEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                            const std::vector<unsigned>& selected, unsigned caster);
    void startProjectileEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                               const std::vector<unsigned>& selected, unsigned caster);
    void startImpactsEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                            const std::vector<unsigned>& selected);
    void startElementEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                            const std::vector<unsigned>& selected, bool summonPrepared);
    void startStatusEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                           const std::vector<unsigned>& selected);
    void startSummonEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                           const std::vector<unsigned>& selected);
    void startPortraitsEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                              const std::vector<unsigned>& selected);
    void startScenesEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                           const std::vector<unsigned>& selected, unsigned caster);
    void startHeroesEffect(const CombatSetup& setup, const BattleEffectDef& effect,
                           const std::vector<unsigned>& selected, unsigned caster);
    void stepSummonPrelude(const CombatSetup& setup);
    void stepSceneEffect(const CombatSetup& setup, uint8_t raster);
    bool stepSupportEffect(const CombatSetup& setup, uint8_t raster);
    bool stepProjectileEffect(const CombatSetup& setup, uint8_t raster);
    bool stepImpactsEffect(const CombatSetup& setup, uint8_t raster);
    bool stepElementEffect(const CombatSetup& setup, uint8_t raster);
    bool stepStatusEffect(const CombatSetup& setup, uint8_t raster);
    bool stepSummonEffect(const CombatSetup& setup, uint8_t raster);
    bool stepPortraitsEffect(const CombatSetup& setup, uint8_t raster);
    bool stepScenesEffect(const CombatSetup& setup, uint8_t raster);
    bool stepHeroesEffect(const CombatSetup& setup, uint8_t raster);
    void stepParticles(const CombatSetup&, uint8_t);
    void stepGroupHealing(const CombatSetup&, uint8_t);
    void stepRevival(const CombatSetup&, uint8_t);
    void stepRecoveryOrbit(const CombatSetup&, uint8_t);
    void advanceParticles();
    void inspectPanel(const CombatSetup& setup, const BattleEffectDef& effect);
};
}
