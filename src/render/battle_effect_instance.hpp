#pragma once
#include "tt/original_battle_view.hpp"

namespace tt {
class OriginalBattleView::EffectInstance {
public:
    explicit EffectInstance(OriginalBattleView& owner);
    void startEffect(const CombatSetup& setup,const Json& effect,unsigned skill,
                     const std::vector<unsigned>& selected,bool item,unsigned caster,bool summonPrepared=false);
    void startSummon(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& selected,unsigned caster);
    void beforeActors(const CombatSetup& setup,uint8_t raster,bool flicker=true);
    void afterActors();
    bool active() const;
    bool skillActive() const;
    bool summonActive() const;
    bool isSummonPlayback() const {return summonActive()||effectSummonPrepared;}
    bool impactReady() const {return !skillActive();}
    unsigned skillId(bool item) const;
    std::string effectSpriteGroup() const {
        if(summonActive()&&!skillEffectRunning)return "summon_prelude";
        return (effectIsItem?"item_":"skill_")+std::to_string(effectSkill);
    }
    void cancel() noexcept;

private:
    friend class OriginalBattleView;
    enum class Family {
        AlternatingVolley, CenteredSigils, ChargedGroup, ChargedProjectile, DrainStreams, DriftingImpact, EscapeSmoke,
        FallingImpacts, FallingSparks, FrostPulse, GroupHealing, HealingMotes, HeroDive, HeroFlare,
        HorizontalGusts, IceQueen, IceVeil, Inspection, MonkScene, PoisonMist, Revival,
        RisingFlare, RisingShower, RockVolley, RowStorm, SerpentScene, SevenOrbs, SkyFigure,
        SnowField, StaggeredImpacts, StaggeredTempest, StatOrbits, SummonPortrait, SummonScene, SustainedQuake,
        SweepingRider, SwordServant, TargetBurst, WindField, WindPortrait, CureSparkles, RecoveryOrbits
    };
    static Family effectFamily(const Json& effect);
    using Update=void (EffectInstance::*)(const CombatSetup&,uint8_t);
    OriginalBattleView& view;
    const Json* definition=nullptr;
    Family family=Family::CureSparkles;
    Update update=nullptr;
    std::array<uint16_t,64> initialPalette;
    std::string initialBackgroundOverride;
    std::array<int,8> initialX,initialY;
    struct ForegroundLayer {
        enum class Mode { None, Image, SkyRows, Inspection };
        Mode mode=Mode::None;
        std::string frameKey;
        unsigned clipLeft=0,clipRight=512;
        bool tileRepeat=false,invertClip=false;
        bool fillRightSolid=false;
        std::string rightSolidKey;
        std::array<std::string,32> rowKeys{};
        struct InspectGlyph { unsigned x=0; std::string key; };
        std::vector<InspectGlyph> inspectGlyphs;
        std::vector<uint16_t> inspectTextTiles;
        void clear(){
            mode=Mode::None;frameKey.clear();clipLeft=0;clipRight=512;
            tileRepeat=false;invertClip=false;fillRightSolid=false;rightSolidKey.clear();rowKeys={};
            inspectGlyphs.clear();inspectTextTiles.clear();
        }
        bool active() const {return mode!=Mode::None;}
    };
    struct Particle {
        std::string library;
        unsigned frame=0,index=0,ticks=0,delay=0;
        unsigned motion=0,period=0,countdown=0;
        bool stopped=false,active=false,recolor=false,blink=false,hidden=false;
        int x=0,y=0,depth=0,originX=0,originY=0;
        uint16_t angle=0;
        OriginalEffectLine line;
        OriginalEffectPath path;
    };
    std::array<Particle,43> particles{};
    unsigned effectSkill=0,effectTicks=0,effectCaster=8,effectCasterId=0;
    bool effectCasterHidden=false;
    bool skillEffectRunning=false,effectSpritesRunning=false,effectIsItem=false,effectLinesRunning=false,effectPathsRunning=false;
    enum class SkillStage {
        Particles, GroupFade, GroupFlash, ReviveDarken, ReviveAnimation, RevivePulse,
        ReviveRestore, ItemDarken, ItemOrbit, ItemRestore, ImpactDarken, ImpactMotion,
        ImpactRestore, BurstDarken, BurstAnimation, BurstRestore, GustDarken, GustMotion,
        GustRestore, MeteorDarken, MeteorAnimation, MeteorRestore, FallDarken, FallAnimation,
        FallRestore, UtilityDarken, UtilityOrbit, UtilityPulse, UtilityRestore, SmokeDarken,
        SmokeAnimation, SmokeRestore, VolleyDarken, VolleyAnimation, VolleyRestore, ChargedDarken,
        ChargedWindup, ChargedTravel, ChargedImpact, ChargedRestore, TempestDarken, TempestAnimation,
        TempestWait, TempestRestore, SparksStart, SparksFall, SparksRestore, QuakeDarken,
        QuakeShake, QuakeRestore, PoisonDarken, PoisonParticles, PoisonFadeSprites, PoisonRestore,
        InspectDarken, InspectClones, InspectInfo, InspectWait, InspectRestore, DrainDarken,
        DrainWait, DrainStreams, DrainFinish, DrainHold, DrainRestore, FrostDarken,
        FrostPulse, FrostHold, FrostRestore, ChargedGroupTravel, ChargedGroupWait, RiderDarken,
        RiderBrighten, RiderExit, RiderSweep, RiderImpacts, RiderRestore, ShowerDarken,
        ShowerRise, ShowerFall, ShowerFinish, ShowerRestore, FlareDarken, FlareWindup,
        FlareImpact, FlareRestore, OrbsDarken, OrbsMotion, OrbsFinish, OrbsRestore,
        WindDarken, WindTravel, WindHold, WindRestore, SnowDarken, SnowImpacts,
        SnowRestore, DiveDarken, DiveTint, DiveRise, DiveFall, DiveKnock,
        DiveReturn, DiveRestore, SceneDarken, SceneReveal, SceneWait, SceneBrighten,
        SceneFrames, SceneFinish, SceneRebuild, SceneRestore, PortraitDarken, PortraitReveal,
        PortraitImpacts, PortraitSlide, IceBrighten, IceReveal, IceSavedTint, IceWait,
        IceCover, IceFall, IceFinish, RockDarken, RockMoving, RockWait,
        RockRestore, StormDarken, StormPaths, StormRow, StormReveal, StormBrightenWait,
        StormField, StormPulse, StormPulseStop, StormWhiteExit, StormRestore, SkyDarken,
        SkyDescend, SkyRows, SkyBrightenWait, SkySlide, SkyTrails, MonkBrighten,
        MonkReveal, MonkRise, MonkHold, MonkFall, MonkPaths, MonkParticleWhite,
        MonkSceneWhite, MonkRestore, WindPortraitDarken, WindPortraitReveal, WindPortraitMotes, WindPortraitBlack,
        WindPortraitWhite, WindPortraitRestore, QueenDarken, QueenApproach, QueenWhite, QueenSlide,
        QueenRestore, SwordDarken, SwordReveal, SwordFall, SwordHide, SerpentReveal,
        SerpentEffectRestore, SerpentRise, SerpentBrighten, SerpentRestore
    };
    SkillStage skillStage=SkillStage::Particles;
    OriginalTargetShake targetShake;
    OriginalLineScroll foregroundScroll,backgroundScroll;
    OriginalWindowFlash windowFlash;
    OriginalLineReveal lineReveal;
    std::array<int,144> foregroundWipe{};
    ForegroundLayer fg;
    bool backgroundRepeat=false,fadeToSaved=false,rowShearActive=false;
    int foregroundVertical=0;
    std::array<int,16> backgroundColumns{};
    bool columnScrollActive=false;
    bool skyTrailsClosing=false;
    OriginalPaletteFade paletteFade;
    OriginalPaletteFlash paletteFlash;
    OriginalPaletteBurst paletteBurst;
    OriginalPaletteCycle paletteCycle;
    OriginalPaletteAlternation palettePulse;
    std::array<uint16_t,64> effectBasePalette{},effectScenePalette{};
    std::array<uint16_t,16> effectRestoreColors{};
    enum class SummonStage {Inactive,Loading,Loaded,Descending,LandAnimation,Motes,Brighten,Rise,Exit,PrepareSkill,LoadSkill,PrepareForm,LoadForm,FinishPrepare,Ready};
    SummonStage summonStage=SummonStage::Inactive;
    unsigned summonSkillId=0;
    std::vector<unsigned> summonTargets;
    std::array<uint16_t,16> preparedEffectPalette{};
    bool effectSummonPrepared=false;
    std::array<bool,8> partyHidden{};
    std::array<bool,8> effectTint{};
    std::array<int,8> effectDepth{};
    std::vector<unsigned> effectTargets;
    unsigned pulseCount=0;
    bool pulseOn=false;
    bool flickerEnabled=true;
    int effectAnchorX=0,effectAnchorY=0;
    void setForegroundImage(std::string key,unsigned clipL=0,unsigned clipR=512);
    void stepSummonPrelude(const CombatSetup& setup);
    void stepSceneEffect(const CombatSetup& setup,uint8_t raster);
    void stepParticles(const CombatSetup&,uint8_t);
    void stepGroupHealing(const CombatSetup&,uint8_t);
    void stepRevival(const CombatSetup&,uint8_t);
    void stepRecoveryOrbit(const CombatSetup&,uint8_t);
    void advanceParticles();
    void inspectPanel(const CombatSetup& setup,const Json& effect);
};
}
