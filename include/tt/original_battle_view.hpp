#pragma once
#include "tt/battle/presentation.hpp"
#include "tt/original_combat.hpp"
#include "tt/original_inventory.hpp"
#include "tt/original_palette.hpp"
#include "tt/original_effect_motion.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include <deque>
#include <algorithm>
namespace tt {
enum class BattleNotice {Victory,Experience,Gold,Level,Learned,Defeat,EscapeAttempt,EscapeFailed,Escaped,EnemyDeparture};
class OriginalBattleView : public BattlePresentationDriver {
public:
    explicit OriginalBattleView(const Content& content);
    void begin(const CombatSetup& setup);
    void beginOpening();
    bool stepOpening();
    void step(const CombatSetup& setup,uint8_t raster=0);
    std::vector<uint32_t> render(const CombatSetup& setup) const;
    BattleMotionProgress advanceMotion(BattleMotion motion,const CombatSetup& setup,unsigned actor) override;
    BattleFeedback feedback(BattleCue cue,const CombatSetup& setup,unsigned actor) const override;
    void cancelMotion(unsigned actor,bool returnToStart);
    void resetCastPosition(unsigned actor);
    void markEnemyCaster(unsigned actor){flashWhite.at(actor)=true;}
    void walkOff(const CombatSetup& setup);
    void pose(const CombatSetup& setup,unsigned slot,const std::string& name);
    void hurt(const CombatSetup& setup,unsigned slot,bool landed);
    void hit(const CombatSetup& setup,unsigned slot,unsigned kind);
    void attackImpact(const CombatSetup& setup,unsigned actor,unsigned target);
    void popup(const CombatSetup& setup,unsigned slot,unsigned amount,unsigned kind);
    unsigned popupKind(unsigned slot)const{return popups.at(slot).active?popups.at(slot).kind:0;}
    void castNotice(unsigned identity,bool item,bool enemy);
    void clearNotice(){bannerKind=-1;}
    void resultNotice(BattleNotice notice,unsigned actor=0,unsigned value=0,unsigned skill=0,bool enemy=false);
    void resultLoot(const LootLine& reward);
    const std::optional<LootLine>& lootNotice() const {return currentLoot;}
    void fadeOut();
    bool skillEffect(const CombatSetup& setup,unsigned skill,unsigned target,unsigned caster=8);
    bool skillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster=8);
    bool summonedSkillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster);
    void summonPrelude(const CombatSetup& setup,unsigned caster);
    bool summonPreludeActive()const{return summonStage!=SummonStage::Inactive;}
    bool itemEffect(const CombatSetup& setup,unsigned item,unsigned target);
    unsigned activeSkillEffect()const{return skillEffectRunning&&!effectIsItem?effectSkill:0;}
    unsigned activeItemEffect()const{return skillEffectRunning&&effectIsItem?effectSkill:0;}
    void ko(unsigned slot){koPending.at(slot)=true;}
    std::vector<uint16_t> soundRequests;
    unsigned attackSound(const CombatSetup& setup,unsigned slot)const;
    const std::string& frameLibrary(unsigned slot) const {return frameLibraries.at(slot);}
    const std::vector<uint8_t>& tileAtlas() const {return atlas;}
    const std::array<uint16_t,64>& colors() const {return palette;}
    std::vector<uint16_t> partyColors() const {auto result=sharedPartyPalette;if(result.size()>=16)std::copy_n(palette.begin(),16,result.begin());return result;}
    void setPartyColor(unsigned index,uint16_t color){if(index>=sharedPartyPalette.size()||(color&~0xeeeu))throw std::runtime_error("Invalid shared party color");if(index<16)palette[index]=color;else sharedPartyPalette[index]=color;}
    std::array<int,2> targetCursorPosition(const CombatSetup& setup,unsigned slot)const;
    unsigned windowPosition()const{return windowFlash.position();}
    const auto& actorFrames() const {return frameIds;}
    const auto& actorOffsetX() const {return offsetX;}
    const auto& actorOffsetY() const {return offsetY;}
    const auto& actorFlashes() const {return flash;}
    const auto& actorWhiteFlashes() const {return flashWhite;}
private:
    std::array<unsigned,8> frameIds{};
    std::array<int,8> offsetX{},offsetY{};
    std::array<bool,8> flash{},flashWhite{};
    struct MotionState { std::optional<BattleMotion> kind; unsigned elapsed=0; };
    std::array<MotionState,8> motions{};
    bool skillEffectActive() const {return skillEffectRunning||(summonSkillId&&summonPreludeActive());}
    bool busy() const;
    bool finishesAttackClip(const CombatSetup& setup,unsigned slot) const;
    unsigned normalHitKind(const CombatSetup& setup,unsigned slot) const;
    const Content& content;Json definitions;
    std::optional<LootLine> currentLoot;
    std::shared_ptr<const OriginalCharacterResources> characterResources;
    std::map<std::string,SpriteBank> characterBanks;
    std::map<unsigned,std::string> characterLibraries,hitLibraries;
    std::map<unsigned,unsigned> characterHitKinds;
    std::map<unsigned,bool> attackClipCompletion;
    std::map<unsigned,Json> characterLevelNames;
    std::array<std::string,8> frameLibraries;
    std::vector<uint16_t> sharedPartyPalette,sharedPartyBase,sharedPartyOpening;
    uint16_t partyColor(unsigned index) const {return index<16?palette.at(index):sharedPartyPalette.at(index);}
    std::vector<uint8_t> atlas=std::vector<uint8_t>(65536,0);
    std::map<std::string,std::shared_ptr<const std::string>> bankCache;
    std::array<uint16_t,64> palette{};
    std::array<uint16_t,64> openingPalette{};
    std::array<uint16_t,72> openingLines{};
    std::array<uint8_t,36> openingDelays{};
    unsigned openingTicks=0;
    bool openingActive=false;
    std::array<unsigned,8> frameIndices{},ticks{},signalCounts{},hurtTicks{},koTicks{},standingTicks{};
    std::array<bool,8> stopped{},hurtPending{},hurtLanded{},koPending{};
    std::array<int,8> recoil{};
    std::array<std::string,8> modes;
    struct Effect {bool active=false,stopped=false;unsigned kind=0,index=0,ticks=0,frame=0;int x=0,y=0,depth=0;std::string library;};
    struct Popup {bool active=false,pending=false;unsigned kind=0,amount=0,index=0,hold=6;int x=0,y=0,depth=0;};
    struct StatusIcon {unsigned source=0,index=0,ticks=0,frame=0;bool stopped=false;};
    std::array<StatusIcon,8> statusIcons{};
    std::array<Effect,8> effects;
    std::array<Popup,8> popups;
    std::array<std::deque<Popup>,8> popupQueues;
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
    enum class SkillStage {Particles,GroupFade,GroupFlash,ReviveDarken,ReviveAnimation,RevivePulse,ReviveRestore,ItemDarken,ItemOrbit,ItemRestore,ImpactDarken,ImpactMotion,ImpactRestore,BurstDarken,BurstAnimation,BurstRestore,GustDarken,GustMotion,GustRestore,MeteorDarken,MeteorAnimation,MeteorRestore,FallDarken,FallAnimation,FallRestore,UtilityDarken,UtilityOrbit,UtilityPulse,UtilityRestore,SmokeDarken,SmokeAnimation,SmokeRestore,VolleyDarken,VolleyAnimation,VolleyRestore,ChargedDarken,ChargedWindup,ChargedTravel,ChargedImpact,ChargedRestore,TempestDarken,TempestAnimation,TempestWait,TempestRestore,SparksStart,SparksFall,SparksRestore,QuakeDarken,QuakeShake,QuakeRestore,PoisonDarken,PoisonParticles,PoisonFadeSprites,PoisonRestore,InspectDarken,InspectClones,InspectInfo,InspectWait,InspectRestore,DrainDarken,DrainWait,DrainStreams,DrainFinish,DrainHold,DrainRestore,FrostDarken,FrostPulse,FrostHold,FrostRestore,ChargedGroupTravel,ChargedGroupWait,RiderDarken,RiderBrighten,RiderExit,RiderSweep,RiderImpacts,RiderRestore,ShowerDarken,ShowerRise,ShowerFall,ShowerFinish,ShowerRestore,FlareDarken,FlareWindup,FlareImpact,FlareRestore,OrbsDarken,OrbsMotion,OrbsFinish,OrbsRestore,WindDarken,WindTravel,WindHold,WindRestore,SnowDarken,SnowImpacts,SnowRestore,DiveDarken,DiveTint,DiveRise,DiveFall,DiveKnock,DiveReturn,DiveRestore,SceneDarken,SceneReveal,SceneWait,SceneBrighten,SceneFrames,SceneFinish,SceneRebuild,SceneRestore,PortraitDarken,PortraitReveal,PortraitImpacts,PortraitSlide,IceBrighten,IceReveal,IceSavedTint,IceWait,IceCover,IceFall,IceFinish,RockDarken,RockMoving,RockWait,RockRestore,StormDarken,StormPaths,StormRow,StormReveal,StormBrightenWait,StormField,StormPulse,StormPulseStop,StormWhiteExit,StormRestore,SkyDarken,SkyDescend,SkyRows,SkyBrightenWait,SkySlide,SkyTrails,MonkBrighten,MonkReveal,MonkRise,MonkHold,MonkFall,MonkPaths,MonkParticleWhite,MonkSceneWhite,MonkRestore,WindPortraitDarken,WindPortraitReveal,WindPortraitMotes,WindPortraitBlack,WindPortraitWhite,WindPortraitRestore,QueenDarken,QueenApproach,QueenWhite,QueenSlide,QueenRestore,SwordDarken,SwordReveal,SwordFall,SwordHide,SerpentReveal,SerpentEffectRestore,SerpentRise,SerpentBrighten,SerpentRestore};
    SkillStage skillStage=SkillStage::Particles;
    OriginalTargetShake targetShake;
    OriginalLineScroll foregroundScroll,backgroundScroll;
    OriginalWindowFlash windowFlash;
    OriginalLineReveal lineReveal;
    std::array<int,144> foregroundWipe{};
    std::vector<uint16_t> foreground,effectBaseBackground;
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
    std::array<uint16_t,91> orbitSine{};
    std::array<uint16_t,64> effectBasePalette{},effectScenePalette{};
    std::array<uint16_t,16> effectRestoreColors{};
    enum class SummonStage {Inactive,Loading,Loaded,Descending,LandAnimation,Motes,Brighten,Rise,Exit,PrepareSkill,LoadSkill,PrepareForm,LoadForm,FinishPrepare,Ready};
    SummonStage summonStage=SummonStage::Inactive;
    unsigned summonSkillId=0;
    std::vector<unsigned> summonTargets;
    std::array<uint16_t,16> preparedEffectPalette{};
    bool effectSummonPrepared=false;
    bool stepSummonStream(const std::string& key,unsigned tile);
    size_t summonStreamOffset=0;
    bool summonStreamEnded=false;
    std::array<bool,8> partyHidden{};
    void stepSummonPrelude(const CombatSetup& setup);
    std::array<bool,8> effectTint{};
    std::array<int,8> effectDepth{};
    std::vector<unsigned> effectTargets;
    unsigned pulseCount=0;
    bool pulseOn=false;
    int effectAnchorX=0,effectAnchorY=0;
    bool startEffect(const CombatSetup& setup,unsigned identity,const std::vector<unsigned>& targets,bool item,unsigned caster=8,bool summonPrepared=false);
    void stepSkillEffect(const CombatSetup& setup,uint8_t raster);
    std::vector<uint16_t> background;
    int bannerKind=-1;
    void activatePopup(const CombatSetup& setup,unsigned slot);
    void loadBank(const std::string& key,unsigned tile);
    void loadNameGlyph(unsigned glyph,unsigned tile,unsigned ink,unsigned paper);
    void inspectPanel(const CombatSetup& setup,const Json& effect);
    void paintForeground(const Json& tiles,unsigned x,unsigned y,unsigned width,unsigned height,unsigned attribute);
    const Json& animation(const CombatSetup& setup,unsigned slot) const;
    std::array<int,4> bounds(const CombatSetup& setup,unsigned slot)const;
};
}
