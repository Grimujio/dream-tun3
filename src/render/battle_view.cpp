#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "tt/core/resource_bundle.hpp"
#include "battle_render_common.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <set>
namespace tt {
OriginalBattleView::OriginalBattleView(const Content& c)
    :content(c),definitions(ResourceBundle(c).json("original_battle_art.json")),characterResources(c.characterResources()),
     overlays(definitions.at("presentation")){
    orbitSine=definitions.at("presentation").at("orbit_sine").get<std::array<uint16_t,91>>();
    if(definitions.at("schema") != 6) throw std::runtime_error("Invalid battle art schema");
    // Menu lists and cast/result notices share the same current text source.
    // The presentation document retains its original layout and animation data.
    const ResourceBundle bundle(c);
    const auto skillsDoc=bundle.json("skills.json");
    for(const auto& row:skillsDoc.at("skills"))skillNameGlyphs.emplace(row.at("id").get<unsigned>(),row.at("name_glyphs"));
    const auto itemsDoc=bundle.json("items.json");
    for(const auto& row:itemsDoc.at("items"))itemNameGlyphs.emplace(row.at("id").get<unsigned>(),row.at("name_glyphs"));
    std::map<std::string,unsigned> customHits;
    const auto nameLayout=definitions.at("presentation").at("result_fonts").at("level_names").at(0);
    definitions["party"]=Json::object();
    for(const auto& character:characterResources->characters()){
        const unsigned characterId=character.at("id");
        const auto& presentation=*characterResources->forCharacter(characterId);
        const auto& resource=presentation.at("battle");
        const std::string characterKey=std::to_string(characterId);
        const std::string library=resource.at("library");
        auto bank=characterBanks.find(library);
            if(bank==characterBanks.end())bank=characterBanks.emplace(library,SpriteBank(*characterResources,resource.at("file"))).first;
        const auto& descriptor=bank->second.document();
        const auto validateClip=[&](const Json& clip){
            if(clip.at("frames").empty())throw std::runtime_error("Empty character animation");
            for(const auto& frame:clip.at("frames")){
                if(!descriptor.at("frames").contains(std::to_string(frame.at(0).get<unsigned>()))||!frame.at(1).is_number_integer()||frame.at(1).get<int>()<1||frame.at(1).get<int>()>255)
                    throw std::runtime_error("Invalid character animation frame/timing");
            }
        };
        for(const auto& clip:descriptor.at("clips"))if(clip.is_object())validateClip(clip);
        unsigned hit=resource.at("hit_kind");
        if(descriptor.contains("hit")){
            validateClip(descriptor.at("hit").at("animation"));
            if(customHits.count(library))hit=customHits.at(library);
            else {hit=unsigned(definitions.at("hits").size());definitions["hits"].push_back(descriptor.at("hit"));hitLibraries.emplace(hit,library);customHits.emplace(library,hit);}
        }
        definitions["party"][characterKey]=descriptor.at("clips");
        if(resource.contains("trait_effects")&&resource.at("trait_effects").is_object()){
            for(const auto& item:resource.at("trait_effects").items()){
                const uint16_t tid=uint16_t(std::stoul(item.key()));
                if(item.value().contains("combo_clip")){
                    Json combo=item.value().at("combo_clip");
                    combo["loop"]=false;
                    validateClip(combo);
                    definitions["party"][characterKey]["combo"]=std::move(combo);
                    comboClipTraits.emplace(characterId,tid);
                }
                if(item.value().contains("retry_clip")){
                    Json retry=item.value().at("retry_clip");
                    retry["loop"]=false;
                    validateClip(retry);
                    definitions["party"][characterKey]["retry"]=std::move(retry);
                    retryClipTraits.emplace(characterId,tid);
                }
                if(item.value().contains("item_cast")){
                    Json ic=item.value().at("item_cast");
                    ic["loop"]=false;
                    ic["signals"]=Json::array();
                    validateClip(ic);
                    definitions["party"][characterKey]["item_cast"]=std::move(ic);
                    itemCastTraits.emplace(characterId,tid);
                }
            }
        }
        characterLibraries.emplace(characterId,library);characterHitKinds.emplace(characterId,hit);
        attackClipCompletion.emplace(characterId,resource.at("finish_attack_clip").get<bool>());
        const auto& ui=presentation.at("ui");
        Json name=nameLayout;
        const auto& glyphs=ui.at("name_glyphs");
        if(glyphs.size()!=2)throw std::runtime_error("Character level name requires two glyphs");
        for(unsigned i=0;i<2;++i)name[i+1][0]=glyphs.at(i);
        characterLevelNames.emplace(characterId,std::move(name));
        // Weapon recolours are read once so the sprite loop never touches JSON.
        if(resource.contains("trait_effects")&&resource.at("trait_effects").is_object()){
            std::vector<WeaponRecolorSpec> recolors;
            for(const auto& item:resource.at("trait_effects").items()){
                if(!item.value().contains("weapon_recolor"))continue;
                const auto& source=item.value().at("weapon_recolor");
                WeaponRecolorSpec spec;
                const auto& crop=source.at("crop_rect");
                for(size_t i=0;i<4;++i)spec.cropRect[i]=crop.at(i).get<int>();
                if(source.contains("frame_rects"))for(const auto& frame:source.at("frame_rects").items()){
                    std::array<int,4> rect{};
                    for(size_t i=0;i<4;++i)rect[i]=frame.value().at(i).get<int>();
                    spec.frameRects.emplace(frame.key(),rect);
                }
                if(source.contains("element_palettes"))for(const auto& element:source.at("element_palettes").items()){
                    const unsigned index=elementIndex(element.key());
                    if(index==unsigned(-1))continue;
                    spec.elementPresent[index]=true;
                    for(const auto& word : element.value()) spec.elementPalettes[index].push_back(word.get<uint32_t>());
                }
                recolors.push_back(std::move(spec));
            }
            if(!recolors.empty())weaponRecolors.emplace(characterId,std::move(recolors));
        }
    }
    // Banners are read once so the frame loop never touches JSON.
    for(const auto& banner:definitions.at("presentation").at("banners")){
        BattleBannerSpec spec;
        spec.x=banner.at("x").get<unsigned>();
        spec.y=banner.at("y").get<unsigned>();
        spec.width=banner.at("width").get<unsigned>();
        spec.height=banner.at("height").get<unsigned>();
        for(const auto& value : banner.at("map")) {
            if(!value.is_array() || value.size() != 5) throw std::runtime_error("Invalid battle banner map");
            TileCell cell;
            if(!value.at(0).is_null()) cell.tile = uint16_t(value.at(0).get<unsigned>());
            cell.paletteBank = uint8_t(value.at(1).get<unsigned>());
            cell.flipX = value.at(2).get<bool>();
            cell.flipY = value.at(3).get<bool>();
            cell.foreground = value.at(4).get<bool>();
            spec.map.push_back(cell);
        }
        banners.push_back(std::move(spec));
    }
    for(unsigned i=0;i<16;++i)partyBasePalette[i]=definitions.at("party_palette").at(i);
    defaultTargetShake=definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>();
    for(unsigned i = 0; i < 4; ++i)
        enemyKoColors[i] = definitions.at("presentation").at("enemy_ko_colors").at(i).get<unsigned>();
    uiTilesKey=definitions.at("presentation").at("ui_tiles").get<std::string>();
    digitTilesKey=definitions.at("presentation").at("digit_tiles").get<std::string>();
    for(const auto& item:definitions.at("summon_forms").items()){
        std::array<uint32_t, 13> pal{};
        for(unsigned i=0;i<13;++i)pal[i]=item.value().at("palette").at(i);
        summonFormPalettes.emplace(unsigned(std::stoul(item.key())),pal);
    }
    battleBackgrounds.reserve(definitions.at("backgrounds").size());
    for(const auto& bg:definitions.at("backgrounds")){
        BattleBackground entry{};
        if(!bg.is_null()){
            entry.valid=true;
            for(unsigned i=0;i<16;++i)entry.palette[i]=bg.at("palette").at(i);
        }
        battleBackgrounds.push_back(entry);
    }
    for(unsigned i=0;i<10;++i)enemyBasePalette[i]=definitions.at("enemy_palette").at(i);
    for(const auto& item:definitions.at("enemies").items()){
        const unsigned eid=unsigned(std::stoul(item.key()));
        EnemyVisual entry{item.value().at("width"),item.value().at("height"),item.value().at("sprite"),false,0,{}};
        entry.authored=item.value().value("authored",false);
        entry.paletteOffset=item.value().at("palette_offset");
        const auto& palette=item.value().at("palette");
        if(palette.size()+entry.paletteOffset>16)throw std::runtime_error("Enemy palette outside the enemy palette row");
        entry.palette.resize(palette.size());
        for(size_t i=0;i<palette.size();++i)entry.palette[i]=palette.at(i);
        enemyVisuals.emplace(eid,entry);
        if(!characterBanks.count(entry.sprite))
            characterBanks.emplace(entry.sprite,SpriteBank(*characterResources,entry.sprite));
    }
    effectSpritesLibrary=definitions.at("effect_sprites").get<std::string>();
    characterBanks.emplace(effectSpritesLibrary,SpriteBank(*characterResources,effectSpritesLibrary));
    backgroundBank.emplace(*characterResources,definitions.at("background_sprites").get<std::string>());
    foregroundBank.emplace(*characterResources,definitions.at("foreground_sprites").get<std::string>());
    const auto iconsFile=characterResources->statusIconsFile();
    if(!iconsFile.empty())
        traitStatusBank.emplace(*characterResources,iconsFile);
}
unsigned OriginalBattleView::normalHitKind(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    if(!unit.ally)return 8;
    return characterHitKinds.at(setup.party.at(slot).id);
}
bool OriginalBattleView::finishesAttackClip(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    return unit.ally && attackClipCompletion.at(setup.party.at(slot).id);
}
void OriginalBattleView::loadBank(const std::string& key,unsigned tile){
    const auto& bank=definitions.at("banks").at(key);
    if(!bankCache.count(key))bankCache[key]=characterResources->bytes(bank.at("file").get<std::string>());
    const auto& bytes=*bankCache.at(key);
    if(bytes.size() != bank.at("bytes").get<size_t>()) throw std::runtime_error("Invalid battle image bank " + key);
    const auto decoded = TileAtlas::load(std::vector<uint8_t>(bytes.begin(), bytes.end()), key);
    if(tile * tilePixelCount + decoded.pixels.size() > atlas.size())
        throw std::runtime_error("Invalid battle image bank " + key);
    std::copy(decoded.pixels.begin(), decoded.pixels.end(), atlas.begin() + tile * tilePixelCount);
}
const Json& OriginalBattleView::animation(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    if(!unit.ally)throw std::runtime_error("Enemy pose has no multi-frame animation");
    return definitions.at("party").at(std::to_string(setup.party.at(slot).id)).at(modes.at(slot));
}
void OriginalBattleView::pose(const CombatSetup& setup,unsigned slot,const std::string& name){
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
    const auto& frames=animation(setup,slot).at("frames");if(frames.empty())throw std::runtime_error("Empty combat pose");
    frameIds[slot]=frames.at(0).at(0);ticks[slot]=frames.at(0).at(1);
}
void OriginalBattleView::begin(const CombatSetup& setup){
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
    if(setup.kind>=battleBackgrounds.size()||!battleBackgrounds[setup.kind].valid)throw std::runtime_error("Original battle background unresolved");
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
std::array<int,4> OriginalBattleView::bounds(const CombatSetup& setup,unsigned slot)const{
    const auto& unit=setup.units.at(slot);const auto* enemy=unit.ally?nullptr:&enemyVisuals.at(unit.enemyId);
    return {int(setup.x[slot]),int(setup.y[slot]),unit.ally?32:int(enemy->width),unit.ally?40:int(enemy->height)};
}
std::array<int,2> OriginalBattleView::targetCursorPosition(const CombatSetup& setup,unsigned slot)const{
    const auto box=bounds(setup,slot);
    if(setup.units.at(slot).ally)return {uint16_t(box[0]+offsetX[slot]+recoil[slot]-12),uint16_t(box[1]+offsetY[slot]+uint8_t(box[3]-16))};
    return {uint16_t(box[0]+(uint8_t(box[2])>>1)+4),uint16_t(box[1]+(uint8_t(box[3])>>1)-8)};
}
void OriginalBattleView::hurt(const CombatSetup&,unsigned slot,bool landed){hurtPending.at(slot)=true;hurtLanded.at(slot)=landed;}
void OriginalBattleView::hit(const CombatSetup& setup,unsigned slot,unsigned kind){
    if(!kind||kind>=definitions.at("hits").size())throw std::runtime_error("Unknown hit effect");
    const auto& entry=definitions.at("hits").at(kind);
    if(entry.contains("palette"))for(unsigned i=0;i<entry.at("palette").size();++i)palette.at(51+i)=entry.at("palette").at(i);
    auto box=bounds(setup,slot);auto& effect=effects.at(slot);effect={};effect.active=true;effect.kind=kind;
    effect.library=hitLibraries.count(kind)?hitLibraries.at(kind):effectSpritesLibrary;
    effect.x=box[0]+offsetX[slot]+byteSigned(unsigned(box[2]/2-entry.at("x").get<int>()));
    effect.y=box[1]+offsetY[slot]+byteSigned(unsigned(box[3]/2-entry.at("y").get<int>()));
    effect.depth=box[1]+offsetY[slot]+((box[3]+1)&255);
    const auto& frames=entry.at("animation").at("frames");effect.frame=frames.at(0).at(0);effect.ticks=frames.at(0).at(1);
}
OriginalBattleView::~OriginalBattleView()=default;

void OriginalBattleView::end() noexcept{
    overlays.end();
    clearNonBlockingVfx();
    if(skillPlayback){
        skillPlayback->cancel();
        skillPlayback.reset();
    }
    soundRequests.clear();
}

bool OriginalBattleView::summonPreludeActive() const{return skillPlayback&&skillPlayback->summonActive();}
bool OriginalBattleView::skillEffectActive() const{return skillPlayback&&skillPlayback->skillActive();}
unsigned OriginalBattleView::activeSkillEffect() const{return skillPlayback?skillPlayback->skillId(false):0;}
unsigned OriginalBattleView::activeItemEffect() const{return skillPlayback?skillPlayback->skillId(true):0;}
unsigned OriginalBattleView::windowPosition() const{return skillPlayback?skillPlayback->windowFlash.position():144;}

void OriginalBattleView::popup(const CombatSetup& setup,unsigned slot,uint64_t amount,unsigned kind){
    auto box=bounds(setup,slot);
    box[1]+=offsetY.at(slot);
    overlays.showPopup(slot,amount,kind,effects.at(slot).active,box,palette);
}
void OriginalBattleView::staggeredPopup(const CombatSetup& setup,unsigned slot,uint64_t amount,unsigned kind,
                                        unsigned delayFrames,int offsetX,int offsetY){
    auto box=bounds(setup,slot);
    box[1]+=this->offsetY.at(slot);
    overlays.showStaggeredPopup(slot,amount,kind,delayFrames,offsetX,offsetY,box,palette,true);
}
void OriginalBattleView::startAfterimage(unsigned slot,unsigned layers,unsigned lagFrames,std::vector<uint8_t> alphas,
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
void OriginalBattleView::stopAfterimage(unsigned slot,bool immediate){
    auto& state=afterimages.at(slot);
    if(immediate){state={};return;}
    if(state.active){
        state.active=false;
        state.fading=true;
        state.fadeRemaining=state.fadeFrames;
    }
}
void OriginalBattleView::triggerBattleShake(unsigned amplitude,unsigned frames){
    if(!amplitude||!frames)return;
    battleShake.amplitude=amplitude;
    battleShake.ticks=frames;
    battleShake.offsetY=int(amplitude);
}
void OriginalBattleView::triggerTargetFlash(unsigned slot,unsigned frames,uint32_t rgbColor,uint8_t alpha){
    if(!frames)return;
    targetFlashes.at(slot)={frames,rgbColor,alpha};
}
void OriginalBattleView::spawnTransientVfx(TransientVfxSpec spec){
    if(spec.duration)transientVfx.push_back({std::move(spec),0});
}
void OriginalBattleView::showEnemyTraitNotice(const std::vector<unsigned>& glyphIds,unsigned durationFrames){
    if(!durationFrames)return;
    enemyTraitFlash.ticks=durationFrames;
    enemyTraitFlash.count=unsigned(std::min<size_t>(4,glyphIds.size()));
    enemyTraitFlash.label.clear();
    enemyTraitFlash.glyphs.fill(0x13000);
    for(size_t i=0;i<enemyTraitFlash.count;++i)
        enemyTraitFlash.glyphs[i]=glyphIds[i]?glyphIds[i]:0x13000;
}
void OriginalBattleView::showEnemyTraitNotice(const std::string& utf8Name,unsigned durationFrames){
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
        glyphs.push_back(0x10000u+cp);
    }
    showEnemyTraitNotice(glyphs,durationFrames);
    enemyTraitFlash.label=utf8Name;
}
void OriginalBattleView::clearNonBlockingVfx() noexcept{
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
void OriginalBattleView::stepNonBlockingVfx(const CombatSetup& setup){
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
void OriginalBattleView::castNotice(unsigned identity,bool item,bool enemy){
    actionNotice((item?itemNameGlyphs:skillNameGlyphs).at(identity),enemy);
}
void OriginalBattleView::criticalNotice(bool enemy){
    const auto& labels=definitions.at("presentation").at("critical_notices");
    actionNotice(labels.at(enemy?"enemy":"party"),enemy);
}
void OriginalBattleView::actionNotice(const Json& glyphs,bool enemy){
    bannerKind=enemy?1:0;
    for(unsigned i=0;i<4;++i)loadNameGlyph(glyphs.at(i),0x41b+i*4,2,11);
}
void OriginalBattleView::loadNameGlyph(unsigned glyph,unsigned tile,unsigned ink,unsigned paper){
    const auto& rows=content.dialogueGlyph(glyph?glyph:0x13000);
    for(unsigned t = 0; t < 4; ++t)
        for(unsigned y = 0; y < 8; ++y) {
            unsigned bits = rows[(t / 2) * 8 + y];
            for(unsigned x = 0; x < 8; ++x) {
                unsigned shift = 15 - ((t % 2) * 8 + x);
                atlas.at((tile + t) * tilePixelCount + y * 8 + x) = uint8_t((bits & (1u << shift)) ? ink : paper);
            }
        }
}
SoundId OriginalBattleView::attackSound(const CombatSetup& setup,unsigned slot)const{
    if(!setup.units.at(slot).ally)return SoundId::EnemyAttack;
    return definitions.at("party").at(std::to_string(setup.party.at(slot).id)).at("attack_sound").get<SoundId>();
}
bool OriginalBattleView::busy()const{
    if((skillPlayback&&skillPlayback->active())||overlays.hasPopups())return true;
    for(unsigned i=0;i<8;++i){
        if(effects[i].active||hurtPending[i]||hurtTicks[i]||koPending[i]||koTicks[i])return true;
        if(guardLeaps[i].phase!=GuardLeapState::Phase::Inactive&&(guardLeaps[i].pendingCounter||guardLeaps[i].phase==GuardLeapState::Phase::Counter))return true;
    }
    return false;
}
BattleFeedback OriginalBattleView::feedback(BattleCue cue,const CombatSetup& setup,unsigned actor) const{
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
BattleMotionProgress OriginalBattleView::advanceMotion(BattleMotion motion,const CombatSetup& setup,unsigned actor){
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
        const auto& leap=definitions.at("presentation").at("party_leap_y");
        if(state.elapsed==leap.size())return complete();
        offsetX[actor]-=2;
        offsetY[actor]+=leap.at(state.elapsed++).get<int>();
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
void OriginalBattleView::cancelMotion(unsigned actor,bool returnToStart){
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
void OriginalBattleView::resetCastPosition(unsigned actor){
    motions.at(actor)={};
    offsetX[actor]=0;
}
void OriginalBattleView::walkOff(const CombatSetup& setup){
    for(unsigned i=0;i<setup.clock.allyCount;++i)
        if(!setup.units[i].outOfFight())offsetX[i]+=3;
}
const Json* OriginalBattleView::findTraitSpec(const CombatSetup& setup,unsigned slot,const char* key,uint16_t* traitIdOut) const{
    if(slot>=8||!setup.units[slot].ally)return nullptr;
    const unsigned charId=setup.party[slot].id;
    for(const uint16_t tid:setup.traitsFor(slot).bindings()){
        if(const auto* spec=characterResources->traitEffect(charId,tid)){
            if(spec->value("silent",false))continue;
            if(spec->contains(key)){
                if(traitIdOut)*traitIdOut=tid;
                return spec;
            }
        }
    }
    return nullptr;
}
void OriginalBattleView::attackImpact(const CombatSetup& setup,unsigned actor,unsigned target){
    hit(setup,target,normalHitKind(setup,actor));
}
void OriginalBattleView::splashImpact(const CombatSetup& setup,unsigned actor,unsigned target){
    if(!setup.units.at(actor).ally){attackImpact(setup,actor,target);return;}
    const unsigned charId=setup.party[actor].id;
    for(const uint16_t tid:setup.traitsFor(actor).bindings()){
        if(const auto* spec=characterResources->traitEffect(charId,tid)){
            if(!spec->value("silent",false)){attackImpact(setup,actor,target);return;}
        }
    }
}
void OriginalBattleView::healPopup(const CombatSetup& setup,unsigned caster,unsigned target,uint64_t totalAmount,
                                     uint64_t baseRestored,uint64_t bonusRestored,bool boostedByTrait){
    if(boostedByTrait){
        if(const auto* spec=findTraitSpec(setup,caster,"dual_popup")){
            const auto& dp=spec->at("dual_popup");
            const uint64_t primary=(baseRestored||bonusRestored)?baseRestored:totalAmount;
            popup(setup,target,primary,2);
            if(bonusRestored>0){
                staggeredPopup(setup,target,bonusRestored,2,dp.at("delay_frames").get<unsigned>(),
                               dp.at("offset_x").get<int>(),dp.at("offset_y").get<int>());
            }
            return;
        }
    }
    popup(setup,target,totalAmount,2);
}
bool OriginalBattleView::hasDualPopupTrait(const CombatSetup& setup,unsigned slot) const{
    return findTraitSpec(setup,slot,"dual_popup")!=nullptr;
}
bool OriginalBattleView::hasComboClip(const CombatSetup& setup,unsigned slot) const{
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=comboClipTraits.find(setup.party[slot].id);
    if(found==comboClipTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(),bindings.end(),found->second)!=bindings.end();
}
bool OriginalBattleView::hasRetryClip(const CombatSetup& setup,unsigned slot) const{
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=retryClipTraits.find(setup.party[slot].id);
    if(found==retryClipTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    return std::find(bindings.begin(),bindings.end(),found->second)!=bindings.end();
}
bool OriginalBattleView::beginItemCast(const CombatSetup& setup,unsigned slot){
    if(slot>=8||!setup.units[slot].ally)return false;
    const auto found=itemCastTraits.find(setup.party[slot].id);
    if(found==itemCastTraits.end())return false;
    const auto& bindings=setup.traitsFor(slot).bindings();
    if(std::find(bindings.begin(),bindings.end(),found->second)==bindings.end())return false;
    const auto* spec=characterResources->traitEffect(setup.party[slot].id,found->second);
    if(!spec||!spec->contains("item_cast"))return false;
    pose(setup,slot,"item_cast");
    const auto& ic=spec->at("item_cast");
    const unsigned tintFrames=ic.at("tint_frames").get<unsigned>();
    if(tintFrames) triggerTargetFlash(slot, tintFrames, ic.at("tint_color").get<unsigned>(), 180);
    return true;
}
void OriginalBattleView::beginAttackLeap(const CombatSetup& setup,unsigned actor,bool openingStrike,unsigned targetSlot){
    activeDash.at(actor)={};
    if(actor<8&&guardLeaps[actor].phase!=GuardLeapState::Phase::Inactive){guardLeaps[actor]={};offsetX[actor]=offsetY[actor]=0;}
    if(actor>=8||!setup.units[actor].ally)return;
    if(const auto mem=setup.traitsFor(actor).storedTacticMemory())attackWeaponElement.at(actor)=mem->element;
    const auto* spec=findTraitSpec(setup,actor,"dash");
    if(!spec)return;
    const bool hasAtbBonus=targetSlot<8&&setup.units[targetSlot].active&&setup.clock.meters[targetSlot]<CombatClock::fullMeter;
    if(!openingStrike&&!hasAtbBonus)return;
    const auto& ds=spec->at("dash");
    activeDash.at(actor)={true,ds.at("frames").get<unsigned>(),ds.at("step_x").get<int>()};
    const auto& ai=ds.at("afterimage");
    std::vector<uint8_t> alphas;
    for(const auto& a:ai.at("alphas"))alphas.push_back(uint8_t(a.get<unsigned>()));
    const auto& tr=ai.at("tint_rgb");
    startAfterimage(actor,ai.at("layers").get<unsigned>(),ai.at("lag_frames").get<unsigned>(),
                    std::move(alphas),ai.at("fade_frames").get<unsigned>(),
                    {uint8_t(tr.at(0).get<unsigned>()),uint8_t(tr.at(1).get<unsigned>()),uint8_t(tr.at(2).get<unsigned>())});
}
void OriginalBattleView::beginGuardLeap(const CombatSetup& setup,unsigned guardSlot,unsigned guardedSlot){
    if(guardSlot>=8||guardedSlot>=8||!setup.units[guardSlot].ally||guardSlot==guardedSlot)return;
    const auto* spec=findTraitSpec(setup,guardSlot,"guard_leap");
    if(!spec)return;
    const auto& gl=spec->at("guard_leap");
    const size_t distIdx=size_t(std::clamp<int>(std::abs(int(guardSlot)-int(guardedSlot))-1,0,2));
    auto& st=guardLeaps.at(guardSlot);
    st={};
    st.phase=GuardLeapState::Phase::Windup;
    st.duration=gl.at("durations_by_distance").at(distIdx).get<unsigned>();
    st.deltaX=int(setup.x[guardedSlot])-28-int(setup.x[guardSlot]);
    st.deltaY=int(setup.y[guardedSlot])-int(setup.y[guardSlot]);
    st.windupFrame=gl.at("windup_frame").get<unsigned>();
    st.guardFrame=gl.at("guard_frame").get<unsigned>();
    for(const auto& f:gl.at("approach_frames"))st.approachFrames.push_back(f.get<unsigned>());
    for(const auto& f:gl.at("retreat_frames"))st.retreatFrames.push_back(f.get<unsigned>());
    for(const auto& row:gl.at("counter_frames"))
        st.counterFrames.push_back({row.at(0).get<unsigned>(),row.at(1).get<unsigned>()});
    frameIds[guardSlot]=st.windupFrame;
}
void OriginalBattleView::triggerGuardCounter(const CombatSetup&,unsigned guardSlot){
    if(guardSlot>=8)return;
    auto& st=guardLeaps.at(guardSlot);
    if(st.phase==GuardLeapState::Phase::Inactive||st.counterFrames.empty())return;
    st.pendingCounter=true;
}
bool OriginalBattleView::consumeGuardCounterHit(unsigned guardSlot){
    if(guardSlot>=8||!guardCounterHit[guardSlot])return false;
    guardCounterHit[guardSlot]=false;
    return true;
}
void OriginalBattleView::beginTraitAttack(const CombatSetup& setup,unsigned actor,bool bonusTriggered){
    activeAttackFollowThrough.at(actor)=false;
    if(!bonusTriggered||actor>=8||!setup.units[actor].ally)return;
    const auto* ringSpec=findTraitSpec(setup,actor,"charge_ring");
    if(findTraitSpec(setup,actor,"hitstop_frames")||findTraitSpec(setup,actor,"spark_burst"))
        activeAttackFollowThrough.at(actor)=true;
    if(ringSpec){
        const auto& cr=ringSpec->at("charge_ring");
        const unsigned pause=cr.at("pause_frames").get<unsigned>();
        animPauseTicks.at(actor)=pause;
        const auto box=bounds(setup,actor);
        TransientVfxSpec vfx;
        vfx.kind=TransientVfxSpec::Kind::ChargeRing;
        vfx.x=box[0]+offsetX[actor]+box[2]/2;
        vfx.y=box[1]+offsetY[actor]+box[3]/2;
        vfx.depth=box[1]+((box[3]+1)&255);
        vfx.delay=0;
        vfx.duration=pause;
        vfx.colorPrimary = cr.at("color").get<unsigned>();
        vfx.colorSecondary=0xffffff;
        vfx.radiusStart=cr.at("radius_start").get<int>();
        vfx.radiusEnd=cr.at("radius_end").get<int>();
        spawnTransientVfx(std::move(vfx));
    }
}
void OriginalBattleView::attackTraitAftermath(const CombatSetup& setup,unsigned actor,unsigned target,
                                                unsigned traitBonusElement,uint64_t traitBonusDamage,
                                                bool executed,bool weaknessHit,bool criticalPierceTriggered){
    if(criticalPierceTriggered){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob=obSpec->at("overlay_burst");
            if(ob.at("kind")=="pierce_beam"){
                const auto box=bounds(setup,target);
                const auto& pal=ob.at("palette");
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::PierceBeam;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth=box[1]+((box[3]+1)&255);
                vfx.delay=ob.value("delay_frames",0u);
                vfx.duration=ob.at("duration_frames").get<unsigned>();
                vfx.colorPrimary = pal.at(0).get<unsigned>();
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1).get<unsigned>() : 0xffffff;
                spawnTransientVfx(std::move(vfx));
            }
        }
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf=tfSpec->at("target_flash");
            triggerTargetFlash(target, tf.at("frames").get<unsigned>(), tf.at("color").get<unsigned>(),
                               uint8_t(tf.at("alpha").get<unsigned>()));
        }
    }
    if(weaknessHit){
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf=tfSpec->at("target_flash");
            triggerTargetFlash(target, tf.at("frames").get<unsigned>(), tf.at("color").get<unsigned>(),
                               uint8_t(tf.at("alpha").get<unsigned>()));
        }
    }
    if(traitBonusElement>0&&traitBonusDamage>0){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob=obSpec->at("overlay_burst");
            if(ob.at("kind")=="impact_tint"&&ob.contains("frames")){
                const auto box=bounds(setup,target);
                uint32_t elemColor = ob.at("palette").at(0).get<unsigned>();
                if(const auto* wrSpec=findTraitSpec(setup,actor,"weapon_recolor")){
                    const auto& ep=wrSpec->at("weapon_recolor").at("element_palettes");
                    const auto ekey=elementName(traitBonusElement);
                    if(ep.contains(ekey)) elemColor = ep.at(ekey).back().get<unsigned>();
                }
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::ImpactTint;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth=box[1]+((box[3]+1)&255);
                vfx.delay=ob.value("delay_frames",0u);
                vfx.duration=ob.at("duration_frames").get<unsigned>();
                vfx.colorPrimary=elemColor;
                vfx.colorSecondary=0xffffff;
                vfx.library=frameLibraries.at(actor);
                for(const auto& fid:ob.at("frames"))vfx.frames.push_back(fid.get<unsigned>());
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    const bool triggered=(traitBonusDamage>0)||executed;
    if(!triggered){
        activeAttackFollowThrough.at(actor)=false;
        return;
    }
    if(const auto* hs=findTraitSpec(setup,actor,"hitstop_frames"))
        animPauseTicks.at(actor)=hs->at("hitstop_frames").get<unsigned>();
    if(executed){
        if(const auto* ks=findTraitSpec(setup,actor,"kill_shake")){
            const auto& sk=ks->at("kill_shake");
            triggerBattleShake(sk.at("amplitude").get<unsigned>(),sk.at("frames").get<unsigned>());
        }else if(const auto* ss=findTraitSpec(setup,actor,"screen_shake")){
            const auto& sk=ss->at("screen_shake");
            triggerBattleShake(sk.at("amplitude").get<unsigned>(),sk.at("frames").get<unsigned>());
        }
        if(const auto* kf=findTraitSpec(setup,actor,"kill_flash_frames"))
            triggerTargetFlash(target,kf->at("kill_flash_frames").get<unsigned>(),0xffffff,220);
    }else if(const auto* ss=findTraitSpec(setup,actor,"screen_shake")){
        const auto& sk=ss->at("screen_shake");
        triggerBattleShake(sk.at("amplitude").get<unsigned>(),sk.at("frames").get<unsigned>());
    }
    if(const auto* sbSpec=findTraitSpec(setup,actor,"spark_burst")){
        const auto& sb=sbSpec->at("spark_burst");
        const auto box=bounds(setup,target);
        const auto& pal=sb.at(executed?"kill_palette":"normal_palette");
        TransientVfxSpec vfx;
        vfx.kind=TransientVfxSpec::Kind::SparkBurst;
        vfx.x=box[0]+box[2]/2;
        vfx.y=box[1]+box[3]/2;
        vfx.depth=box[1]+((box[3]+1)&255);
        vfx.delay=sb.at("delay_frames").get<unsigned>();
        vfx.duration=sb.at("duration_frames").get<unsigned>();
        vfx.colorPrimary = pal.at(0).get<unsigned>();
        vfx.colorSecondary = pal.size() > 1 ? pal.at(1).get<unsigned>() : 0xffffff;
        spawnTransientVfx(std::move(vfx));
    }
    if(traitBonusDamage>0){
        if(const auto* dpSpec=findTraitSpec(setup,actor,"dual_popup")){
            const auto& dp=dpSpec->at("dual_popup");
            staggeredPopup(setup,target,traitBonusDamage,0+1,dp.at("delay_frames").get<unsigned>(),
                           dp.at("offset_x").get<int>(),dp.at("offset_y").get<int>());
        }
    }
}
void OriginalBattleView::skillTraitAftermath(const CombatSetup& setup,unsigned actor,
                                               bool,unsigned element,
                                               std::optional<unsigned> markedTarget,
                                               unsigned target,uint64_t traitBonusDamage,bool weaknessHit){
    if(markedTarget&&*markedTarget==target){
        if(const auto* obSpec=findTraitSpec(setup,actor,"overlay_burst")){
            const auto& ob=obSpec->at("overlay_burst");
            if(ob.at("kind")=="star_spark"){
                const auto box=bounds(setup,target);
                const auto& pal=ob.at("palette");
                TransientVfxSpec vfx;
                vfx.kind=TransientVfxSpec::Kind::StarSpark;
                vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
                vfx.depth=box[1]+((box[3]+1)&255);
                vfx.delay=ob.value("delay_frames",0u);
                vfx.duration=ob.at("duration_frames").get<unsigned>();
                vfx.colorPrimary = pal.at(0).get<unsigned>();
                vfx.colorSecondary = pal.size() > 1 ? pal.at(1).get<unsigned>() : 0xffffff;
                spawnTransientVfx(std::move(vfx));
            }
        }
    }
    if(weaknessHit){
        if(const auto* tfSpec=findTraitSpec(setup,actor,"target_flash")){
            const auto& tf=tfSpec->at("target_flash");
            triggerTargetFlash(target, tf.at("frames").get<unsigned>(), tf.at("color").get<unsigned>(),
                               uint8_t(tf.at("alpha").get<unsigned>()));
        }
    }
    if(traitBonusDamage>0){
        if(element>0&&findTraitSpec(setup,actor,"weapon_recolor")){
            const auto box=bounds(setup,target);
            TransientVfxSpec vfx;
            vfx.kind=TransientVfxSpec::Kind::SwordQi;
            vfx.x=box[0]+box[2]/2;vfx.y=box[1]+box[3]/2;
            vfx.depth=box[1]+((box[3]+1)&255);
            vfx.delay=9;
            vfx.duration=7;
            vfx.colorPrimary = 0xffff92;
            vfx.colorSecondary = 0xffffff;
            spawnTransientVfx(std::move(vfx));
        }
        if(const auto* dpSpec=findTraitSpec(setup,actor,"dual_popup")){
            const auto& dp=dpSpec->at("dual_popup");
            staggeredPopup(setup,target,traitBonusDamage,1,dp.at("delay_frames").get<unsigned>(),
                           dp.at("offset_x").get<int>(),dp.at("offset_y").get<int>());
        }
    }
}
void OriginalBattleView::step(const CombatSetup& setup,uint8_t raster){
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
        auto& effect=effects[slot];if(effect.active){const auto& clip=definitions.at("hits").at(effect.kind).at("animation");if(advanceBattleAnimation(clip,effect.index,effect.ticks,effect.frame,effect.stopped))effect.active=false;}
        if(overlays.hasActiveTrack(slot)){
            auto box=bounds(setup,slot);
            box[1]+=offsetY[slot];
            overlays.stepPopup(slot,effect.active,box,palette);
        }
        if(koPending[slot]&&!overlays.hasPopup(slot)){koPending[slot]=false;hurtTicks[slot]=0;hurtPending[slot]=false;recoil[slot]=0;if(unit.ally)pose(setup,slot,"ko");else {koTicks[slot]=49;soundRequests.push_back(SoundId::EnemyDefeated);}}
        else if(koTicks[slot])--koTicks[slot];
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
bool OriginalBattleView::summonedSkillEffect(const CombatSetup& setup,unsigned skill,
                                            const std::vector<unsigned>& selected,unsigned caster){
    const auto key=std::to_string(skill);
    if(!summonFormPalettes.count(skill)||selected.empty()||caster>=8||!setup.units[caster].active)return false;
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

bool OriginalBattleView::skillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,unsigned caster){
    return startEffect(setup,skill,targets,false,caster);
}

bool OriginalBattleView::itemEffect(const CombatSetup& setup,unsigned item,unsigned target){
    return startEffect(setup,item,{target},true);
}

bool OriginalBattleView::startEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& targets,bool item,unsigned caster){
    const auto& table=definitions.at(item?"item_effects":"skill_effects");
    const auto effect=table.find(std::to_string(skill));
    if(targets.empty()||effect==table.end())return false;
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
