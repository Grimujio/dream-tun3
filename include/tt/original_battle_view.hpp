#pragma once
#include "tt/audio/requests.hpp"
#include "tt/battle/presentation.hpp"
#include "tt/original_combat.hpp"
#include "tt/original_inventory.hpp"
#include "tt/original_palette.hpp"
#include "tt/original_effect_motion.hpp"
#include "tt/original_character_resources.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/render/battle_overlays.hpp"
#include <algorithm>
namespace tt {
enum class BattleNotice {Victory,Experience,Gold,Level,Learned,Defeat,EscapeAttempt,EscapeFailed,Escaped,EnemyDeparture};
class OriginalBattleView : public BattlePresentationDriver {
public:
    explicit OriginalBattleView(const Content& content);
    ~OriginalBattleView() override;
    void begin(const CombatSetup& setup);
    void end() noexcept;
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
    void popup(const CombatSetup& setup,unsigned slot,uint64_t amount,unsigned kind);
    unsigned popupKind(unsigned slot)const{
        const auto* popup=overlays.popup(slot);
        return popup?popup->kind:0;
    }
    void castNotice(unsigned identity,bool item,bool enemy);
    void criticalNotice(bool enemy);
    void clearNotice(){bannerKind=-1;}
    void resultNotice(BattleNotice notice,unsigned actor=0,uint64_t value=0,unsigned skill=0,bool enemy=false);
    void resultLoot(const LootLine& reward);
    const std::optional<LootLine>& lootNotice() const {return currentLoot;}
    void fadeOut();
    bool skillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster=8);
    bool summonedSkillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster);
    bool summonPreludeActive()const;
    bool itemEffect(const CombatSetup& setup,unsigned item,unsigned target);
    unsigned activeSkillEffect()const;
    unsigned activeItemEffect()const;
    void ko(unsigned slot){koPending.at(slot)=true;}
    std::vector<SoundId> soundRequests;
    SoundId attackSound(const CombatSetup& setup,unsigned slot)const;
    const std::string& frameLibrary(unsigned slot) const {return frameLibraries.at(slot);}
    const std::vector<uint8_t>& tileAtlas() const {return atlas;}
    const std::array<uint16_t,64>& colors() const {return palette;}
    std::vector<uint16_t> partyColors() const {auto result=sharedPartyPalette;if(result.size()>=16)std::copy_n(palette.begin(),16,result.begin());return result;}
    void setPartyColor(unsigned index,uint16_t color){if(index>=sharedPartyPalette.size()||(color&~0xeeeu))throw std::runtime_error("Invalid shared party color");if(index<16)palette[index]=color;else sharedPartyPalette[index]=color;}
    std::array<int,2> targetCursorPosition(const CombatSetup& setup,unsigned slot)const;
    unsigned windowPosition()const;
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
    bool skillEffectActive() const;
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
    std::array<Effect,8> effects;
    BattleOverlays overlays;
    class EffectInstance;
    std::unique_ptr<EffectInstance> skillPlayback;
    std::array<uint16_t,91> orbitSine{};
    bool startEffect(const CombatSetup& setup,unsigned identity,const std::vector<unsigned>& targets,bool item,unsigned caster=8);
    std::vector<uint16_t> background;
    int bannerKind=-1;
    void loadBank(const std::string& key,unsigned tile);
    void loadNameGlyph(unsigned glyph,unsigned tile,unsigned ink,unsigned paper);
    void actionNotice(const Json& glyphs,bool enemy);
    const Json& animation(const CombatSetup& setup,unsigned slot) const;
    std::array<int,4> bounds(const CombatSetup& setup,unsigned slot)const;
};
}
