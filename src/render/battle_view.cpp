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
    return false;
}
} // namespace
BattleView::BattleView(const Content& c)
    : content(c), art(c.battleArtCatalog()), characterResources(c.characterResources()), overlays(art->overlays()) {
    orbitSine = art->orbitSine();
    for(const auto& item : art->parties()) {
        const auto& character = item.second;
        characterBanks.emplace(character.library, SpriteBank(*characterResources, character.file));
        characterLibraries.emplace(character.id, character.library);
        characterHitKinds.emplace(character.id, character.hitKind);
        attackClipCompletion.emplace(character.id, character.finishAttackClip);
        characterLevelNames.emplace(character.id, character.levelName);
        std::vector<BattleTraitArt::WeaponRecolor> recolors;
        for(const auto& trait : character.traits) {
            if(trait.second.weaponRecolor) recolors.push_back(*trait.second.weaponRecolor);
            if(trait.second.comboClip) comboClipTraits.emplace(character.id, trait.first);
            if(trait.second.retryClip) retryClipTraits.emplace(character.id, trait.first);
            if(trait.second.itemCast) itemCastTraits.emplace(character.id, trait.first);
        }
        if(!recolors.empty()) weaponRecolors.emplace(character.id, std::move(recolors));
    }
    for(unsigned kind = 0; kind < art->hits().size(); ++kind)
        if(!art->hits()[kind].library.empty()) hitLibraries.emplace(kind, art->hits()[kind].library);
    banners = art->banners();
    partyBasePalette = art->partyPalette();
    enemyBasePalette = art->enemyPalette();
    defaultTargetShake = art->targetShake();
    enemyKoColors = art->enemyKoColors();
    uiTilesKey = art->uiTiles();
    digitTilesKey = art->digitTiles();
    battleBackgrounds.reserve(art->backgrounds().size());
    for(const auto& bg : art->backgrounds()) {
        BattleBackground entry{};
        entry.valid = bg.valid;
        entry.palette = bg.palette;
        battleBackgrounds.push_back(entry);
    }
    for(const auto& item : art->enemies()) {
        const auto& e = item.second;
        enemyVisuals.emplace(item.first,
                             EnemyVisual{ e.width, e.height, e.sprite, e.authored, e.paletteOffset, e.palette });
        if(!characterBanks.count(e.sprite)) characterBanks.emplace(e.sprite, SpriteBank(*characterResources, e.sprite));
    }
    effectSpritesLibrary = art->effectSprites();
    characterBanks.emplace(effectSpritesLibrary, SpriteBank(*characterResources, effectSpritesLibrary));
    backgroundBank.emplace(*characterResources, art->backgroundSprites());
    foregroundBank.emplace(*characterResources, art->foregroundSprites());
    const auto iconsFile = art->statusIconsFile();
    if(!iconsFile.empty()) traitStatusBank.emplace(*characterResources, iconsFile);
}
unsigned BattleView::normalHitKind(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    if(!unit.ally)return 8;
    return characterHitKinds.at(setup.party.at(slot).id);
}
bool BattleView::finishesAttackClip(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    return unit.ally && attackClipCompletion.at(setup.party.at(slot).id);
}
void BattleView::loadBank(const std::string& key,unsigned tile){
    const auto& bank = art->imageBank(key);
    if(!bankCache.count(key)) bankCache[key] = characterResources->bytes(bank.file);
    const auto& bytes=*bankCache.at(key);
    if(bytes.size() != bank.bytes) throw std::runtime_error("Invalid battle image bank " + key);
    const auto decoded = TileAtlas::load(std::vector<uint8_t>(bytes.begin(), bytes.end()), key);
    if(tile * tilePixelCount + decoded.pixels.size() > atlas.size())
        throw std::runtime_error("Invalid battle image bank " + key);
    std::copy(decoded.pixels.begin(), decoded.pixels.end(), atlas.begin() + tile * tilePixelCount);
}
const BattleClip& BattleView::animation(const CombatSetup& setup, unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    if(!unit.ally)throw std::runtime_error("Enemy pose has no multi-frame animation");
    const auto* character = art->party(setup.party.at(slot).id);
    if(!character) throw std::runtime_error("Battle party art missing");
    return character->clips.at(modes.at(slot));
}
void BattleView::pose(const CombatSetup& setup,unsigned slot,const std::string& name){
    const auto& unit=setup.units.at(slot);if(!unit.ally&&name!="idle")throw std::runtime_error("Enemy pose has no imported clip");
    if(name=="retreat"||name=="ko")attackWeaponElement.at(slot)=0;
    else if(name=="attack"||name=="combo"){
        if(unit.ally&&!attackWeaponElement.at(slot))
            if(const auto mem=setup.traitsFor(slot).storedTacticMemory())attackWeaponElement.at(slot)=mem->element;
    }
    modes[slot]=name;standingTicks[slot]=name=="standing"?1:0;
    frameIndices[slot]=signalCounts[slot]=0;stopped[slot]=false;
    if(!unit.ally){
        frameLibraries[slot]=enemyVisuals.at(unit.enemyId).sprite;
        frameIds[slot]=unit.enemyId;
        ticks[slot]=255;
        return;
    }
    frameLibraries[slot]=characterLibraries.at(setup.party.at(slot).id);
    const auto& frames = animation(setup, slot).frames;
    if(frames.empty()) throw std::runtime_error("Empty combat pose");
    frameIds[slot] = frames.at(0).frame;
    ticks[slot] = frames.at(0).ticks;
}
void BattleView::begin(const CombatSetup& setup){
    end();
    overlays.begin();
    openingActive=false;
    motions={};
    standingTicks={};
    clearNonBlockingVfx();
    soundRequests.clear();
    std::fill(atlas.begin(),atlas.end(),0);palette={};frameIds={};frameLibraries={};frameIndices={};ticks={};stopped={};signalCounts={};
    partyBrightness=0;
    bannerKind=-1;currentLoot.reset();offsetX={};offsetY={};flash={};flashWhite={};hurtTicks={};koTicks={};hurtPending={};hurtLanded={};koPending={};recoil={};effects={};modes.fill("idle");
    animPauseTicks={};activeAttackFollowThrough={};activeDash={};guardLeaps={};guardCounterHit={};attackWeaponElement={};
    if(setup.kind >= battleBackgrounds.size() || !battleBackgrounds[setup.kind].valid)
        throw std::runtime_error("Battle background unresolved");
    activeBackgroundKind=setup.kind;
    backgroundOverrideKey.clear();
    loadBank(uiTilesKey,0x100);loadBank(digitTilesKey,0x7c0);
    // Palette rows: party, background, then the enemy row (shared colors, then each enemy's colors).
    const auto& bgPal=battleBackgrounds[setup.kind].palette;
    for(unsigned i=0;i<16;++i){palette[i]=partyBasePalette[i];palette[16+i]=bgPal[i];}
    for(unsigned i=0;i<10;++i)palette[32+i]=enemyBasePalette[i];
    for(unsigned i=0;i<setup.clock.enemyCount;++i){
        const auto& entry=enemyVisuals.at(setup.units[i+4].enemyId);
        for(size_t j=0;j<entry.palette.size();++j)palette.at(32+entry.paletteOffset+j)=entry.palette[j];
    }
    for(unsigned slot=0;slot<8;++slot)if(setup.units[slot].active)pose(setup,slot,"idle");
}
std::array<int,4> BattleView::bounds(const CombatSetup& setup,unsigned slot)const{
    const auto& unit=setup.units.at(slot);const auto* enemy=unit.ally?nullptr:&enemyVisuals.at(unit.enemyId);
    return {int(setup.x[slot]),int(setup.y[slot]),unit.ally?32:int(enemy->width),unit.ally?40:int(enemy->height)};
}
std::array<int,2> BattleView::targetCursorPosition(const CombatSetup& setup,unsigned slot)const{
    const auto box=bounds(setup,slot);
    if(setup.units.at(slot).ally)
        return { box[0] + offsetX[slot] + recoil[slot] - 12, box[1] + offsetY[slot] + box[3] - 16 };
    return { box[0] + (box[2] >> 1) + 4, box[1] + (box[3] >> 1) - 8 };
}
void BattleView::hurt(const CombatSetup&,unsigned slot,bool landed){hurtPending.at(slot)=true;hurtLanded.at(slot)=landed;}
void BattleView::hit(const CombatSetup& setup,unsigned slot,unsigned kind){
    if(!kind || kind >= art->hits().size()) throw std::runtime_error("Unknown hit effect");
    const auto& entry = art->hits().at(kind);
    for(unsigned i = 0; i < entry.palette.size(); ++i) palette.at(51 + i) = entry.palette.at(i);
    auto box=bounds(setup,slot);auto& effect=effects.at(slot);effect={};effect.active=true;effect.kind=kind;
    effect.library=hitLibraries.count(kind)?hitLibraries.at(kind):effectSpritesLibrary;
    effect.x = box[0] + offsetX[slot] + byteSigned(unsigned(box[2] / 2 - entry.x));
    effect.y = box[1] + offsetY[slot] + byteSigned(unsigned(box[3] / 2 - entry.y));
    effect.depth = box[1] + offsetY[slot] + (box[3] + 1);
    const auto& frames = entry.animation.frames;
    effect.frame = frames.at(0).frame;
    effect.ticks = frames.at(0).ticks;
}
BattleView::~BattleView()=default;

void BattleView::end() noexcept{
    overlays.end();
    clearNonBlockingVfx();
    if(skillPlayback){
        skillPlayback->cancel();
        skillPlayback.reset();
    }
    soundRequests.clear();
}

bool BattleView::summonPreludeActive() const{return skillPlayback&&skillPlayback->summonActive();}
bool BattleView::skillEffectActive() const{return skillPlayback&&skillPlayback->skillActive();}
unsigned BattleView::activeSkillEffect() const{return skillPlayback?skillPlayback->skillId(false):0;}
unsigned BattleView::activeItemEffect() const{return skillPlayback?skillPlayback->skillId(true):0;}
unsigned BattleView::windowPosition() const{return skillPlayback?skillPlayback->windowFlash.position():144;}

void BattleView::popup(const CombatSetup& setup,unsigned slot,uint64_t amount,unsigned kind){
    auto box=bounds(setup,slot);
    box[1]+=offsetY.at(slot);
    overlays.showPopup(slot,amount,kind,effects.at(slot).active,box,palette);
}
void BattleView::staggeredPopup(const CombatSetup& setup,unsigned slot,uint64_t amount,unsigned kind,
                                        unsigned delayFrames,int offsetX,int offsetY){
    auto box=bounds(setup,slot);
    box[1]+=this->offsetY.at(slot);
    overlays.showStaggeredPopup(slot,amount,kind,delayFrames,offsetX,offsetY,box,palette,true);
}
void BattleView::startAfterimage(unsigned slot,unsigned layers,unsigned lagFrames,std::vector<uint8_t> alphas,
                                         unsigned fadeFrames,std::array<uint8_t,3> tintRgb){
    auto& state=afterimages.at(slot);
    state={};
    state.active=layers>0&&lagFrames>0;
    state.layers=layers;
    state.lagFrames=lagFrames;
    state.fadeFrames=std::max(1u,fadeFrames);
    state.alphas=std::move(alphas);
    state.tintRgb=tintRgb;
}
void BattleView::stopAfterimage(unsigned slot,bool immediate){
    auto& state=afterimages.at(slot);
    if(immediate){state={};return;}
    if(state.active){
        state.active=false;
        state.fading=true;
        state.fadeRemaining=state.fadeFrames;
    }
}
void BattleView::triggerBattleShake(unsigned amplitude,unsigned frames){
    if(!amplitude||!frames)return;
    battleShake.amplitude=amplitude;
    battleShake.ticks=frames;
    battleShake.offsetY=int(amplitude);
}
void BattleView::triggerTargetFlash(unsigned slot,unsigned frames,uint32_t rgbColor,uint8_t alpha){
    if(!frames)return;
    targetFlashes.at(slot)={frames,rgbColor,alpha};
}
void BattleView::spawnTransientVfx(TransientVfxSpec spec){
    if(spec.duration)transientVfx.push_back({std::move(spec),0});
}
void BattleView::showEnemyTraitNotice(const std::vector<unsigned>& glyphIds,unsigned durationFrames){
    if(!durationFrames)return;
    enemyTraitFlash.ticks=durationFrames;
    enemyTraitFlash.count=unsigned(std::min<size_t>(4,glyphIds.size()));
    enemyTraitFlash.label.clear();
    enemyTraitFlash.glyphs.fill(0x3000);
    for(size_t i = 0; i < enemyTraitFlash.count; ++i) enemyTraitFlash.glyphs[i] = glyphIds[i] ? glyphIds[i] : 0x3000;
}
void BattleView::showEnemyTraitNotice(const std::string& utf8Name,unsigned durationFrames){
    if(!durationFrames)return;
    std::vector<unsigned> glyphs;
    for(size_t i=0;i<utf8Name.size()&&glyphs.size()<4;){
        const uint8_t b0=uint8_t(utf8Name[i]);
        uint32_t cp=0x3000;
        if((b0&0x80u)==0){cp=b0;i+=1;}
        else if((b0&0xe0u)==0xc0u&&i+1<utf8Name.size()){cp=((b0&0x1fu)<<6)|(uint8_t(utf8Name[i+1])&0x3fu);i+=2;}
        else if((b0&0xf0u)==0xe0u&&i+2<utf8Name.size()){cp=((b0&0x0fu)<<12)|((uint8_t(utf8Name[i+1])&0x3fu)<<6)|(uint8_t(utf8Name[i+2])&0x3fu);i+=3;}
        else if((b0&0xf8u)==0xf0u&&i+3<utf8Name.size()){cp=((b0&0x07u)<<18)|((uint8_t(utf8Name[i+1])&0x3fu)<<12)|((uint8_t(utf8Name[i+2])&0x3fu)<<6)|(uint8_t(utf8Name[i+3])&0x3fu);i+=4;}
        else {++i;continue;}
        glyphs.push_back(cp);
    }
    showEnemyTraitNotice(glyphs,durationFrames);
    enemyTraitFlash.label=utf8Name;
}
void BattleView::clearNonBlockingVfx() noexcept{
    afterimages={};
    battleShake={};
    targetFlashes={};
    transientVfx.clear();
    enemyTraitFlash={};
    lastInspectTraits.clear();
    weaponBreathTicks=0;
    animPauseTicks={};
    activeAttackFollowThrough={};
    activeDash={};
    guardLeaps={};
    guardCounterHit={};
    attackWeaponElement={};
}
void BattleView::stepNonBlockingVfx(const CombatSetup& setup){
    ++weaponBreathTicks;
    if(battleShake.ticks){
        --battleShake.ticks;
        if(!battleShake.ticks)battleShake.offsetY=0;
        else {
            const int sign=(battleShake.ticks&1)?-1:1;
            const int decay=int((battleShake.amplitude*battleShake.ticks+battleShake.amplitude)/std::max(1u,battleShake.ticks+1));
            battleShake.offsetY=sign*std::clamp(decay,1,int(battleShake.amplitude));
        }
    }
    for(unsigned slot=0;slot<8;++slot){
        if(targetFlashes[slot].ticks)--targetFlashes[slot].ticks;
        auto& ai=afterimages[slot];
        if(ai.active){
            const auto& unit=setup.units[slot];
            const unsigned height=unit.ally?40u:enemyVisuals.at(unit.enemyId).height;
            const int x=int(setup.x[slot])+offsetX[slot]+recoil[slot];
            const int y=int(setup.y[slot])+offsetY[slot];
            const int depth=int(uint16_t(y+height));
            ai.history.push_back({frameIds[slot],x,y,depth,frameLibraries[slot]});
            const size_t cap=size_t(ai.layers*ai.lagFrames)+4;
            if(ai.history.size()>cap)ai.history.erase(ai.history.begin(),ai.history.begin()+ptrdiff_t(ai.history.size()-cap));
        }else if(ai.fading){
            if(ai.fadeRemaining)--ai.fadeRemaining;
            if(!ai.fadeRemaining){ai.fading=false;ai.history.clear();}
        }
    }
    for(auto it=transientVfx.begin();it!=transientVfx.end();){
        if(it->spec.delay){--it->spec.delay;++it;continue;}
        if(++it->age>=it->spec.duration)it=transientVfx.erase(it);
        else ++it;
    }
    if(enemyTraitFlash.ticks)--enemyTraitFlash.ticks;
}
void BattleView::castNotice(unsigned identity,bool item,bool enemy){
    actionNotice(item ? art->itemNameGlyphs(identity) : art->skillNameGlyphs(identity), enemy);
}
void BattleView::criticalNotice(bool enemy) { actionNotice(art->criticalNotice(enemy), enemy); }
void BattleView::actionNotice(const std::vector<uint32_t>& glyphs, bool enemy) {
    bannerKind=enemy?1:0;
    for(unsigned i=0;i<4;++i)loadNameGlyph(glyphs.at(i),0x41b+i*4,2,11);
}
void BattleView::loadNameGlyph(unsigned glyph,unsigned tile,unsigned ink,unsigned paper){
    const auto& rows = content.dialogueGlyph(glyph ? glyph : 0x3000);
    for(unsigned t = 0; t < 4; ++t)
        for(unsigned y = 0; y < 8; ++y) {
            unsigned bits = rows[(t / 2) * 8 + y];
            for(unsigned x = 0; x < 8; ++x) {
                unsigned shift = 15 - ((t % 2) * 8 + x);
                atlas.at((tile + t) * tilePixelCount + y * 8 + x) = uint8_t((bits & (1u << shift)) ? ink : paper);
            }
        }
}
PsgCommand BattleView::attackSound(const CombatSetup& setup, unsigned slot) const {
    if(!setup.units.at(slot).ally) return content.soundCommand(SoundSignal::EnemyAttack);
    const auto* character = art->party(setup.party.at(slot).id);
    if(!character) throw std::runtime_error("Battle party art missing");
    return PsgCommand{ uint16_t(character->attackSound) };
}
bool BattleView::busy()const{
    if((skillPlayback&&skillPlayback->active())||overlays.hasPopups())return true;
    for(unsigned i=0;i<8;++i){
        if(effects[i].active||hurtPending[i]||hurtTicks[i]||koPending[i]||koTicks[i])return true;
        if(guardLeaps[i].phase!=GuardLeapState::Phase::Inactive&&(guardLeaps[i].pendingCounter||guardLeaps[i].phase==GuardLeapState::Phase::Counter))return true;
    }
    return false;
}
BattleFeedback BattleView::feedback(BattleCue cue,const CombatSetup& setup,unsigned actor) const{
    bool reached=false;
    switch(cue){
    case BattleCue::AttackSound:reached=signalCounts.at(actor)>0;break;
    case BattleCue::AttackContact:
        if(signalCounts.at(actor)&&(finishesAttackClip(setup,actor)||activeAttackFollowThrough.at(actor)))return BattleFeedback::FollowThrough;
        reached=signalCounts.at(actor)>0;
        break;
    case BattleCue::AttackClipComplete:
        // A hit reaction can replace the attack pose before its last frame.
        if(modes.at(actor)!="attack")return BattleFeedback::Interrupted;
        reached=stopped.at(actor);
        break;
    case BattleCue::RecoilComplete:reached=!hurtPending.at(actor)&&!hurtTicks.at(actor);break;
    case BattleCue::SkillImpact:reached=!skillEffectActive();break;
    case BattleCue::EffectsComplete:reached=!busy();break;
    }
    return reached?BattleFeedback::Reached:BattleFeedback::Pending;
}
BattleMotionProgress BattleView::advanceMotion(BattleMotion motion,const CombatSetup& setup,unsigned actor){
    auto& state=motions.at(actor);
    if(state.kind!=motion)state={motion,0};
    auto complete=[&]{state={};return BattleMotionProgress::Complete;};
    switch(motion){
    case BattleMotion::Leap:{
        if(activeDash[actor].active){
            if(state.elapsed>=activeDash[actor].frames){
                activeDash[actor].active=false;
                stopAfterimage(actor,false);
                return complete();
            }
            offsetX[actor]+=activeDash[actor].stepX;
            ++state.elapsed;
            break;
        }
        const auto& leap = art->partyLeapY();
        if(state.elapsed==leap.size())return complete();
        offsetX[actor]-=2;
        offsetY[actor] += leap.at(state.elapsed++);
        break;
    }
    case BattleMotion::EnemyStrike:
        if(++state.elapsed%4==0)flash[actor]=!flash[actor];
        if(state.elapsed==32){flash[actor]=false;return complete();}
        break;
    case BattleMotion::CastApproach:
        if(guardLeaps[actor].phase!=GuardLeapState::Phase::Inactive){guardLeaps[actor]={};offsetX[actor]=offsetY[actor]=0;}
        --offsetX[actor];
        if(++state.elapsed==28)return complete();
        break;
    case BattleMotion::EnemyCast:
        if(state.elapsed==29){flash[actor]=flashWhite[actor]=false;return complete();}
        if(state.elapsed++%4==0)flash[actor]=!flash[actor];
        break;
    case BattleMotion::Retreat:
        ++offsetX[actor];
        if(++state.elapsed==28){offsetX[actor]=offsetY[actor]=0;return complete();}
        break;
    case BattleMotion::EnemyDeparture:
        if(state.elapsed++%5==0)offsetX[actor]-=3;
        if(state.elapsed==21)return complete();
        break;
    case BattleMotion::EscapeRecoil:
        offsetX[actor]+=(setup.units[actor].ally?3:-3)*(state.elapsed<4?1:-1);
        if(++state.elapsed==8)return complete();
        break;
    }
    return BattleMotionProgress::Moving;
}
void BattleView::cancelMotion(unsigned actor,bool returnToStart){
    motions.at(actor)={};
    if(returnToStart)offsetX[actor]=offsetY[actor]=0;
    flash[actor]=flashWhite[actor]=false;
    animPauseTicks.at(actor)=0;
    activeAttackFollowThrough.at(actor)=false;
    activeDash.at(actor)={};
    guardLeaps.at(actor)={};
    guardCounterHit.at(actor)=false;
    attackWeaponElement.at(actor)=0;
}
void BattleView::resetCastPosition(unsigned actor){
    motions.at(actor)={};
    offsetX[actor]=0;
}
void BattleView::walkOff(const CombatSetup& setup){
    for(unsigned i=0;i<setup.clock.allyCount;++i)
        if(!setup.units[i].outOfFight())offsetX[i]+=3;
}
const BattleTraitArt* BattleView::findTraitSpec(const CombatSetup& setup, unsigned slot, const char* key,
                                                uint16_t* traitIdOut) const {
    if(slot>=8||!setup.units[slot].ally)return nullptr;
    const unsigned charId=setup.party[slot].id;
    for(const uint16_t tid:setup.traitsFor(slot).bindings()){
        if(const auto* spec = art->trait(charId, tid)) {
            if(spec->silent) continue;
            if(traitHas(*spec, key)) {
                if(traitIdOut)*traitIdOut=tid;
                return spec;
            }
        }
    }
    return nullptr;
}
void BattleView::attackImpact(const CombatSetup& setup,unsigned actor,unsigned target){
    hit(setup,target,normalHitKind(setup,actor));
}
void BattleView::splashImpact(const CombatSetup& setup,unsigned actor,unsigned target){
    if(!setup.units.at(actor).ally){attackImpact(setup,actor,target);return;}
    const unsigned charId=setup.party[actor].id;
    for(const uint16_t tid:setup.traitsFor(actor).bindings()){
        if(const auto* spec = art->trait(charId, tid)) {
            if(!spec->silent) {
                attackImpact(setup, actor, target);
                return;
            }
        }
    }
}
void BattleView::healPopup(const CombatSetup& setup,unsigned caster,unsigned target,uint64_t totalAmount,
                                     uint64_t baseRestored,uint64_t bonusRestored,bool boostedByTrait){
    if(boostedByTrait){
        if(const auto* spec=findTraitSpec(setup,caster,"dual_popup")){
            const auto& dp = *spec->dualPopup;
            const uint64_t primary=(baseRestored||bonusRestored)?baseRestored:totalAmount;
            popup(setup,target,primary,2);
            if(bonusRestored>0){
                staggeredPopup(setup, target, bonusRestored, 2, dp.delayFrames, dp.offsetX, dp.offsetY);
            }
            return;
        }
    }
    popup(setup,target,totalAmount,2);
}
bool BattleView::hasDualPopupTrait(const CombatSetup& setup,unsigned slot) const{
    return findTraitSpec(setup,slot,"dual_popup")!=nullptr;
}
bool BattleView::hasComboClip(const CombatSetup& setup,unsigned slot) const{
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=comboClipTraits.find(setup.party[slot].id);
    if(found==comboClipTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(),bindings.end(),found->second)!=bindings.end();
}
bool BattleView::hasRetryClip(const CombatSetup& setup,unsigned slot) const{
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=retryClipTraits.find(setup.party[slot].id);
    if(found==retryClipTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(),bindings.end(),found->second)!=bindings.end();
}
bool BattleView::beginItemCast(const CombatSetup& setup,unsigned slot){
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=itemCastTraits.find(setup.party[slot].id);
    if(found==itemCastTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    if(std::find(bindings.begin(),bindings.end(),found->second)==bindings.end())return false;
    const auto* spec = art->trait(setup.party[slot].id, found->second);
    if(!spec || !spec->itemCast) return false;
    pose(setup,slot,"item_cast");
    if(spec->itemCastTintFrames) triggerTargetFlash(slot, spec->itemCastTintFrames, spec->itemCastTintColor, 180);
    return true;
}
void BattleView::beginAttackLeap(const CombatSetup& setup,unsigned actor,bool openingStrike,unsigned targetSlot){
    activeDash.at(actor)={};
    if(actor<8&&guardLeaps[actor].phase!=GuardLeapState::Phase::Inactive){guardLeaps[actor]={};offsetX[actor]=offsetY[actor]=0;}
    if(actor>=8||!setup.units[actor].ally)return;
    if(const auto mem=setup.traitsFor(actor).storedTacticMemory())attackWeaponElement.at(actor)=mem->element;
    const auto* spec=findTraitSpec(setup,actor,"dash");
    if(!spec)return;
    const bool hasAtbBonus=targetSlot<8&&setup.units[targetSlot].active&&setup.clock.meters[targetSlot]<CombatClock::fullMeter;
    if(!openingStrike&&!hasAtbBonus)return;
    const auto& ds = *spec->dash;
    activeDash.at(actor) = { true, ds.frames, ds.stepX };
    startAfterimage(actor, ds.layers, ds.lagFrames, ds.alphas, ds.fadeFrames, ds.tintRgb);
}
void BattleView::beginGuardLeap(const CombatSetup& setup,unsigned guardSlot,unsigned guardedSlot){
    if(guardSlot>=8||guardedSlot>=8||!setup.units[guardSlot].ally||guardSlot==guardedSlot)return;
    const auto* spec=findTraitSpec(setup,guardSlot,"guard_leap");
    if(!spec)return;
    const auto& gl = *spec->guardLeap;
    const size_t distIdx=size_t(std::clamp<int>(std::abs(int(guardSlot)-int(guardedSlot))-1,0,2));
    auto& st=guardLeaps.at(guardSlot);
    st={};
    st.phase=GuardLeapState::Phase::Windup;
    st.duration = gl.durationsByDistance.at(distIdx);
    st.deltaX=int(setup.x[guardedSlot])-28-int(setup.x[guardSlot]);
    st.deltaY=int(setup.y[guardedSlot])-int(setup.y[guardSlot]);
    st.windupFrame = gl.windupFrame;
    st.guardFrame = gl.guardFrame;
    st.approachFrames = gl.approachFrames;
    st.retreatFrames = gl.retreatFrames;
    st.counterFrames = gl.counterFrames;
    frameIds[guardSlot]=st.windupFrame;
}
void BattleView::triggerGuardCounter(const CombatSetup&,unsigned guardSlot){
    if(guardSlot>=8)return;
    auto& st=guardLeaps.at(guardSlot);
    if(st.phase==GuardLeapState::Phase::Inactive||st.counterFrames.empty())return;
    st.pendingCounter=true;
}
bool BattleView::consumeGuardCounterHit(unsigned guardSlot){
    if(guardSlot>=8||!guardCounterHit[guardSlot])return false;
    guardCounterHit[guardSlot]=false;
    return true;
}
void BattleView::beginTraitAttack(const CombatSetup& setup,unsigned actor,bool bonusTriggered){
    activeAttackFollowThrough.at(actor)=false;
    if(!bonusTriggered||actor>=8||!setup.units[actor].ally)return;
    const auto* ringSpec=findTraitSpec(setup,actor,"charge_ring");
    if(findTraitSpec(setup,actor,"hitstop_frames")||findTraitSpec(setup,actor,"spark_burst"))
        activeAttackFollowThrough.at(actor)=true;
    if(ringSpec){
        const auto& cr = *ringSpec->chargeRing;
        const unsigned pause = cr.pauseFrames;
        animPauseTicks.at(actor)=pause;
        const auto box=bounds(setup,actor);
        TransientVfxSpec vfx;
        vfx.kind=TransientVfxSpec::Kind::ChargeRing;
        vfx.x=box[0]+offsetX[actor]+box[2]/2;
        vfx.y=box[1]+offsetY[actor]+box[3]/2;
        vfx.depth = box[1] + (box[3] + 1);
        vfx.delay=0;
        vfx.duration=pause;
        vfx.colorPrimary = cr.color;
        vfx.colorSecondary=0xffffff;
        vfx.radiusStart = cr.radiusStart;
        vfx.radiusEnd = cr.radiusEnd;
        spawnTransientVfx(std::move(vfx));
    }
}
void BattleView::attackTraitAftermath(const CombatSetup& setup,unsigned actor,unsigned target,
                                                unsigned traitBonusElement,uint64_t traitBonusDamage,
                                                bool executed,bool weaknessHit,bool criticalPierceTriggered){
    if(criticalPierceTriggered){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "pierce_beam") {
                const auto box=bounds(setup,target);
                const auto& pal = ob.palette;
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::PierceBeam;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary = pal.at(0);
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
                spawnTransientVfx(std::move(vfx));
            }
        }
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(weaknessHit){
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(traitBonusElement>0&&traitBonusDamage>0){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "impact_tint" && !ob.frames.empty()) {
                const auto box=bounds(setup,target);
                uint32_t elemColor = ob.palette.at(0);
                if(const auto* wrSpec=findTraitSpec(setup,actor,"weapon_recolor")){
                    const auto& recolor = *wrSpec->weaponRecolor;
                    if(traitBonusElement < 6 && recolor.elementPresent[traitBonusElement])
                        elemColor = recolor.elementPalettes[traitBonusElement].back();
                }
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::ImpactTint;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary=elemColor;
                vfx.colorSecondary=0xffffff;
                vfx.library=frameLibraries.at(actor);
                vfx.frames = ob.frames;
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    const bool triggered=(traitBonusDamage>0)||executed;
    if(!triggered){
        activeAttackFollowThrough.at(actor)=false;
        return;
    }
    if(const auto* hs = findTraitSpec(setup, actor, "hitstop_frames")) animPauseTicks.at(actor) = hs->hitstopFrames;
    if(executed){
        if(const auto* ks=findTraitSpec(setup,actor,"kill_shake")){
            const auto& sk = *ks->killShake;
            triggerBattleShake(sk.amplitude, sk.frames);
        }else if(const auto* ss=findTraitSpec(setup,actor,"screen_shake")){
            const auto& sk = *ss->screenShake;
            triggerBattleShake(sk.amplitude, sk.frames);
        }
        if(const auto* kf=findTraitSpec(setup,actor,"kill_flash_frames"))
            triggerTargetFlash(target, kf->killFlashFrames, 0xffffff, 220);
    }else if(const auto* ss=findTraitSpec(setup,actor,"screen_shake")){
        const auto& sk = *ss->screenShake;
        triggerBattleShake(sk.amplitude, sk.frames);
    }
    if(const auto* sbSpec=findTraitSpec(setup,actor,"spark_burst")){
        const auto& sb = *sbSpec->sparkBurst;
        const auto box=bounds(setup,target);
        const auto& pal = executed ? sb.killPalette : sb.normalPalette;
        TransientVfxSpec vfx;
        vfx.kind=TransientVfxSpec::Kind::SparkBurst;
        vfx.x=box[0]+box[2]/2;
        vfx.y=box[1]+box[3]/2;
        vfx.depth = box[1] + (box[3] + 1);
        vfx.delay = sb.delayFrames;
        vfx.duration = sb.durationFrames;
        vfx.colorPrimary = pal.at(0);
        vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
        spawnTransientVfx(std::move(vfx));
    }
    if(traitBonusDamage>0){
        if(const auto* dpSpec=findTraitSpec(setup,actor,"dual_popup")){
            const auto& dp = *dpSpec->dualPopup;
            staggeredPopup(setup, target, traitBonusDamage, 0 + 1, dp.delayFrames, dp.offsetX, dp.offsetY);
        }
    }
}
void BattleView::skillTraitAftermath(const CombatSetup& setup,unsigned actor,
                                               bool,unsigned element,
                                               std::optional<unsigned> markedTarget,
                                               unsigned target,uint64_t traitBonusDamage,bool weaknessHit){
    if(markedTarget&&*markedTarget==target){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob = *obSpec->overlayBurst;
            if(ob.kind == "star_spark") {
                const auto box=bounds(setup,target);
                const auto& pal = ob.palette;
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::StarSpark;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth = box[1] + (box[3] + 1);
                vfx.delay = ob.delayFrames;
                vfx.duration = ob.durationFrames;
                vfx.colorPrimary = pal.at(0);
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1) : 0xffffff;
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    if(weaknessHit){
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf = *tfSpec->targetFlash;
            triggerTargetFlash(target, tf.frames, tf.color, uint8_t(tf.alpha));
        }
    }
    if(traitBonusDamage>0){
        if(element>0&&findTraitSpec(setup,actor,"weapon_recolor")){
            const auto box=bounds(setup,target);
            TransientVfxSpec vfx;
            vfx.kind=TransientVfxSpec::Kind::SwordQi;
            vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
            vfx.depth = box[1] + (box[3] + 1);
            vfx.delay=9;
            vfx.duration=7;
            vfx.colorPrimary = 0xffff92;
            vfx.colorSecondary = 0xffffff;
            spawnTransientVfx(std::move(vfx));
        }
        if(const auto* dpSpec=findTraitSpec(setup,actor,"dual_popup")){
            const auto& dp = *dpSpec->dualPopup;
            staggeredPopup(setup, target, traitBonusDamage, 1, dp.delayFrames, dp.offsetX, dp.offsetY);
        }
    }
}
void BattleView::step(const CombatSetup& setup,uint8_t raster){
    signalCounts={};
    soundRequests.clear();
    if(skillPlayback) skillPlayback->windowFlash.step();
    if(skillPlayback)skillPlayback->beforeActors(setup,raster);
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];
        if(standingTicks[slot]&&!--standingTicks[slot])pose(setup,slot,"idle");
        if(unit.active&&(!frameIds[slot]||(modes[slot]=="ko"&&!unit.outOfFight())||(modes[slot]=="guard"&&!unit.guarding)))pose(setup,slot,"idle");
        if(hurtPending[slot]){hurtPending[slot]=false;hurtTicks[slot]=unit.ally&&hurtLanded[slot]&&!unit.guarding?20:10;recoil[slot]=guardLeaps[slot].phase!=GuardLeapState::Phase::Inactive?0:(unit.ally?16:-16);if(hurtTicks[slot]==20&&guardLeaps[slot].phase==GuardLeapState::Phase::Inactive)pose(setup,slot,"hurt");}
        else if(hurtTicks[slot]&&!--hurtTicks[slot]){recoil[slot]=0;if(modes[slot]=="hurt")pose(setup,slot,"idle");}
        if(guardLeaps[slot].phase!=GuardLeapState::Phase::Inactive){
            auto& gl=guardLeaps[slot];
            if(unit.outOfFight()){gl={};offsetX[slot]=0;offsetY[slot]=0;}
            else{
                switch(gl.phase){
                case GuardLeapState::Phase::Windup:
                    if(++gl.elapsed>=2){gl.phase=GuardLeapState::Phase::Approach;gl.elapsed=0;}
                    break;
                case GuardLeapState::Phase::Approach:{
                    ++gl.elapsed;
                    const int t=int(gl.elapsed),d=int(std::max(1u,gl.duration));
                    const int forwardBow=18+std::abs(gl.deltaY)/6;
                    const int bow=(forwardBow*4*t*(d-t))/std::max(1,d*d);
                    const int lift=(24*4*t*(d-t))/std::max(1,d*d);
                    offsetX[slot]=gl.deltaX*t/d-bow;
                    offsetY[slot]=gl.deltaY*t/d-lift;
                    if(gl.elapsed>=gl.duration){
                        offsetX[slot]=gl.deltaX;offsetY[slot]=gl.deltaY;
                        frameIds[slot]=gl.guardFrame;
                        gl.phase=GuardLeapState::Phase::Holding;gl.elapsed=0;
                    }else if(!gl.approachFrames.empty()){
                        frameIds[slot]=gl.approachFrames.at(std::min(gl.approachFrames.size()-1,size_t(gl.elapsed)*gl.approachFrames.size()/gl.duration));
                    }
                    break;
                }
                case GuardLeapState::Phase::Holding:{
                    frameIds[slot]=gl.guardFrame;
                    const bool takingHit=effects[slot].active||overlays.hasActiveTrack(slot)||hurtPending[slot]||hurtTicks[slot];
                    if(takingHit)gl.impactSeen=true;
                    if((gl.impactSeen&&!takingHit)||++gl.elapsed>=120){
                        if(gl.pendingCounter&&!gl.counterFrames.empty()){
                            gl.pendingCounter=false;
                            gl.phase=GuardLeapState::Phase::Counter;
                            gl.counterIdx=0;
                            gl.counterTicks=gl.counterFrames[0][1];
                            frameIds[slot]=gl.counterFrames[0][0];
                        }else{
                            gl.phase=GuardLeapState::Phase::Retreat;
                            gl.elapsed=0;
                        }
                    }
                    break;
                }
                case GuardLeapState::Phase::Counter:
                    if(gl.counterTicks&&--gl.counterTicks==0){
                        if(++gl.counterIdx>=gl.counterFrames.size()){gl.phase=GuardLeapState::Phase::Retreat;gl.elapsed=0;}
                        else{
                            gl.counterTicks=gl.counterFrames[gl.counterIdx][1];
                            frameIds[slot]=gl.counterFrames[gl.counterIdx][0];
                            if(gl.counterIdx+1==gl.counterFrames.size())guardCounterHit[slot]=true;
                        }
                    }
                    break;
                case GuardLeapState::Phase::Retreat:{
                    ++gl.elapsed;
                    const int rem=int(gl.duration-std::min(gl.elapsed,gl.duration)),d=int(std::max(1u,gl.duration));
                    const int t=int(gl.elapsed);
                    const int forwardBow=18+std::abs(gl.deltaY)/6;
                    const int bow=(forwardBow*4*t*(d-t))/std::max(1,d*d);
                    const int lift=(24*4*t*(d-t))/std::max(1,d*d);
                    offsetX[slot]=gl.deltaX*rem/d-bow;
                    offsetY[slot]=gl.deltaY*rem/d-lift;
                    if(gl.elapsed>=gl.duration){
                        offsetX[slot]=0;offsetY[slot]=0;
                        gl={};
                        pose(setup,slot,"idle");
                    }else if(!gl.retreatFrames.empty()){
                        frameIds[slot]=gl.retreatFrames.at(std::min(gl.retreatFrames.size()-1,size_t(gl.elapsed)*gl.retreatFrames.size()/gl.duration));
                    }
                    break;
                }
                case GuardLeapState::Phase::Inactive:break;
                }
            }
        }else if(unit.active&&!unit.ailment.has(CombatStatus::Sleep)){
            if(animPauseTicks[slot])--animPauseTicks[slot];
            else if(unit.ally)signalCounts[slot]=advanceBattleAnimation(animation(setup,slot),frameIndices[slot],ticks[slot],frameIds[slot],stopped[slot]);
        }
        overlays.stepIcon(slot,unit.active&&!unit.outOfFight()?unit.ailment.icon():0);
        auto& effect = effects[slot];
        if(effect.active) {
            const auto& clip = art->hits().at(effect.kind).animation;
            if(advanceBattleAnimation(clip, effect.index, effect.ticks, effect.frame, effect.stopped))
                effect.active = false;
        }
        if(overlays.hasActiveTrack(slot)){
            auto box=bounds(setup,slot);
            box[1]+=offsetY[slot];
            overlays.stepPopup(slot,effect.active,box,palette);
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
    if(skillPlayback){
        skillPlayback->afterActors();
        if(skillPlayback->active()&&skillPlayback->isSummonPlayback()&&!skillPlayback->impactReady()){
            skillPlayback->beforeActors(setup,raster,false);
            skillPlayback->afterActors();
        }
        if(!skillPlayback->active())skillPlayback.reset();
    }
    stepNonBlockingVfx(setup);
}
bool BattleView::summonedSkillEffect(const CombatSetup& setup,unsigned skill,
                                            const std::vector<unsigned>& selected,unsigned caster){
    if(!art->summonForm(skill) || selected.empty() || caster >= 8 || !setup.units[caster].active) return false;
    if(busy()||(setup.units[caster].ally&&caster>=setup.clock.allyCount))
        throw std::runtime_error("Invalid summon caster or overlapping effect");
    auto candidate=std::make_unique<EffectInstance>(*this);
    try{
        candidate->startSummon(setup,skill,selected,caster);
    }catch(...){
        candidate->cancel();
        throw;
    }
    skillPlayback=std::move(candidate);
    return true;
}

bool BattleView::skillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster){
    return startEffect(setup,skill,targets,false,caster);
}

bool BattleView::itemEffect(const CombatSetup& setup,unsigned item,unsigned target){
    return startEffect(setup,item,{target},true);
}

bool BattleView::startEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,bool item,unsigned caster){
    const auto* effect = item ? art->itemEffect(skill) : art->skillEffect(skill);
    if(targets.empty() || !effect) return false;
    if(skillPlayback&&skillPlayback->active())throw std::runtime_error("Overlapping skill presentations");
    auto candidate=std::make_unique<EffectInstance>(*this);
    try{
        candidate->startEffect(setup,*effect,skill,targets,item,caster);
    }catch(...){
        candidate->cancel();
        throw;
    }
    skillPlayback=std::move(candidate);
    return true;
}
}
