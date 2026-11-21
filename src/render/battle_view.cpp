#include "tt/original_battle_view.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <set>
namespace tt {
namespace {
uint32_t rgb(unsigned c){auto expand=[](unsigned v){return (v<<5)|(v<<2)|(v>>1);};return (expand((c>>1)&7)<<16)|(expand((c>>5)&7)<<8)|expand((c>>9)&7);}
unsigned advance(const Json& clip,unsigned& index,unsigned& tick,unsigned& frame,bool& stopped){
    if(stopped)return 0;
    tick=(tick-1)&255;if(tick)return 0;
    unsigned next=index+1,signals=0;for(auto at:clip.at("signals"))if(at==next)++signals;
    const auto& frames=clip.at("frames");
    if(next>=frames.size()){if(!clip.at("loop").get<bool>()){stopped=true;return signals;}next=0;}
    index=next;frame=frames.at(index).at(0);tick=frames.at(index).at(1);return signals;
}
int byteSigned(unsigned n){return int(int8_t(uint8_t(n)));}
}
OriginalBattleView::OriginalBattleView(const Content& c)
    :content(c),definitions(ResourceBundle(c).json("original_battle_art.json")),characterResources(c.characterResources()){
    orbitSine=definitions.at("presentation").at("orbit_sine").get<std::array<uint16_t,91>>();
    if(definitions.at("schema")!=3)throw std::runtime_error("Invalid battle art schema");
    // Menu lists and cast/result notices share the same current text source.
    // The presentation document retains its original layout and animation data.
    const auto interface=ResourceBundle(c).json("original_interface.json");
    const auto& text=interface.at("battle");
    for(const char* field:{"skill_names","item_names"}){
        const auto& names=text.at(field);auto& target=definitions["presentation"][field];target=Json::array();
        if(!names.is_array()||names.size()%4)throw std::runtime_error("Incomplete battle text names");
        for(size_t row=0;row<names.size()/4;++row){Json name=Json::array();for(size_t column=0;column<4;++column)name.push_back(names.at(row*4+column));target.push_back(std::move(name));}
    }
    sharedPartyBase=definitions.at("party_palette").get<std::vector<uint16_t>>();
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
        characterLibraries.emplace(characterId,library);characterHitKinds.emplace(characterId,hit);
        attackClipCompletion.emplace(characterId,resource.at("finish_attack_clip").get<bool>());
        const auto& ui=presentation.at("ui");
        Json name=nameLayout;
        const auto& glyphs=ui.at("name_glyphs");
        if(glyphs.size()!=2)throw std::runtime_error("Character level name requires two glyphs");
        for(unsigned i=0;i<2;++i)name[i+1][0]=glyphs.at(i);
        characterLevelNames.emplace(characterId,std::move(name));
    }
    const auto shared=characterResources->json("assets/shared_party_palette.json");
    const auto& colors=shared->at("colors");
    if(shared->at("schema")!=1||shared->at("original_count")!=16||!colors.is_array()||colors.size()<16||colors.size()>256)
        throw std::runtime_error("Invalid character effect palette");
    for(size_t i=0;i<colors.size();++i){
        if(!colors[i].is_number_integer()||colors[i].get<int64_t>()<0||(colors[i].get<uint64_t>()&~0xeeeu))throw std::runtime_error("Invalid character effect color");
        if(i<16&&colors[i]!=definitions.at("party_palette").at(i))throw std::runtime_error("Character effect palette changes original color roles");
    }
    sharedPartyBase=colors.get<std::vector<uint16_t>>();
    sharedPartyPalette=sharedPartyBase;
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
    if(bytes.size()!=bank.at("bytes").get<size_t>()||tile*32+bytes.size()>atlas.size())throw std::runtime_error("Invalid battle image bank "+key);
    std::copy(bytes.begin(),bytes.end(),atlas.begin()+tile*32);
}
const Json& OriginalBattleView::animation(const CombatSetup& setup,unsigned slot) const {
    const auto& unit=setup.units.at(slot);
    return definitions.at(unit.ally?"party":"enemies").at(std::to_string(unit.ally?setup.party.at(slot).id:unit.enemyId)).at(unit.ally?modes.at(slot):"idle");
}
void OriginalBattleView::pose(const CombatSetup& setup,unsigned slot,const std::string& name){
    const auto& unit=setup.units.at(slot);if(!unit.ally&&name!="idle")throw std::runtime_error("Enemy pose has no imported clip");
    modes[slot]=name;standingTicks[slot]=name=="standing"?1:0;
    frameLibraries[slot]=unit.ally?characterLibraries.at(setup.party.at(slot).id):std::string{};
    const auto& frames=animation(setup,slot).at("frames");if(frames.empty())throw std::runtime_error("Empty combat pose");
    frameIndices[slot]=signalCounts[slot]=0;stopped[slot]=false;frameIds[slot]=frames.at(0).at(0);ticks[slot]=frames.at(0).at(1);
}
void OriginalBattleView::begin(const CombatSetup& setup){
    openingActive=false;
    motions={};
    foreground.clear();foregroundScroll.clear();foregroundWipe={};foregroundVertical=0;backgroundColumns={};columnScrollActive=false;skyTrailsClosing=false;windowFlash.clear();lineReveal.clear();
    backgroundScroll.clear();backgroundRepeat=false;fadeToSaved=rowShearActive=false;
    summonStage=SummonStage::Inactive;summonSkillId=0;partyHidden={};
    standingTicks={};effectRestoreColors={};effectCaster=8;effectCasterId=0;effectCasterHidden=false;targetShake.clear();statusIcons={};popupQueues={};paletteFade.clear();paletteBurst.clear();paletteFlash.clear();paletteCycle.clear();palettePulse.clear();effectIsItem=false;effectTint={};effectDepth={};effectTargets.clear();skillStage=SkillStage::Particles;
    particles={};effectSkill=effectTicks=0;skillEffectRunning=effectSpritesRunning=effectLinesRunning=effectPathsRunning=false;soundRequests.clear();
    std::fill(atlas.begin(),atlas.end(),0);palette={};frameIds={};frameLibraries={};frameIndices={};ticks={};stopped={};signalCounts={};
    bannerKind=-1;currentLoot.reset();offsetX={};offsetY={};flash={};flashWhite={};hurtTicks={};koTicks={};hurtPending={};hurtLanded={};koPending={};recoil={};effects={};popups={};modes.fill("idle");
    const auto& bg=definitions.at("backgrounds").at(setup.kind);if(bg.is_null())throw std::runtime_error("Original battle background unresolved");
    background=bg.at("map").get<std::vector<uint16_t>>();loadBank(bg.at("tiles"),0x2fb);
    loadBank(definitions.at("presentation").at("ui_tiles"),0x100);loadBank(definitions.at("presentation").at("digit_tiles"),0x7c0);
    sharedPartyPalette=sharedPartyBase;
    for(unsigned i=0;i<16;++i){palette[i]=sharedPartyBase[i];palette[16+i]=bg.at("palette").at(i);}
    for(unsigned i=0;i<10;++i)palette[32+i]=definitions.at("enemy_palette").at(i);
    for(unsigned i=0;i<setup.clock.enemyCount;++i)if(setup.loadEnemyArt[i]){
        const auto& entry=definitions.at("enemies").at(std::to_string(setup.units[i+4].enemyId));loadBank(entry.at("tiles"),entry.at("tile_base"));unsigned offset=entry.at("palette_offset");
        for(unsigned j=0;j<entry.at("palette").size();++j)palette.at(32+offset+j)=entry.at("palette").at(j);
    }
    for(unsigned slot=0;slot<8;++slot)if(setup.units[slot].active)pose(setup,slot,"idle");
}
std::array<int,4> OriginalBattleView::bounds(const CombatSetup& setup,unsigned slot)const{
    const auto& unit=setup.units.at(slot);const auto* enemy=unit.ally?nullptr:&definitions.at("enemies").at(std::to_string(unit.enemyId));
    return {int(setup.x[slot]),int(setup.y[slot]),unit.ally?32:enemy->at("width").get<int>(),unit.ally?40:enemy->at("height").get<int>()};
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
    if(!hitLibraries.count(kind))loadBank(entry.at("tiles"),0x41b);
    if(entry.contains("palette"))for(unsigned i=0;i<entry.at("palette").size();++i)palette.at(51+i)=entry.at("palette").at(i);
    auto box=bounds(setup,slot);auto& effect=effects.at(slot);effect={};effect.active=true;effect.kind=kind;
    if(hitLibraries.count(kind))effect.library=hitLibraries.at(kind);
    effect.x=box[0]+byteSigned(unsigned(box[2]/2-entry.at("x").get<int>()));effect.y=box[1]+byteSigned(unsigned(box[3]/2-entry.at("y").get<int>()));effect.depth=box[1]+((box[3]+1)&255);
    const auto& frames=entry.at("animation").at("frames");effect.frame=frames.at(0).at(0);effect.ticks=frames.at(0).at(1);
}
void OriginalBattleView::popup(const CombatSetup& setup,unsigned slot,unsigned amount,unsigned kind){
    if(kind<1||kind>5)throw std::runtime_error("Unknown popup kind");
    Popup requested;requested.kind=kind;requested.amount=amount;
    auto& popup=popups.at(slot);
    if(popup.active||popup.pending||!popupQueues.at(slot).empty()){popupQueues.at(slot).push_back(requested);return;}
    popup=requested;
    if(effects.at(slot).active)popup.pending=true;else activatePopup(setup,slot);
}
void OriginalBattleView::activatePopup(const CombatSetup& setup,unsigned slot){
    auto box=bounds(setup,slot);auto& popup=popups.at(slot);popup.pending=false;popup.active=true;
    unsigned digits=unsigned(std::to_string(popup.amount).size());int offset=popup.kind==5?20:int(digits*4);
    popup.x=byteSigned(unsigned(box[2]/2-offset));popup.depth=box[1]+((box[3]+1)&255);popup.y=popup.depth-9;
    if(popup.kind<5){palette[49]=0;palette[50]=definitions.at("presentation").at("popup_colors").at(popup.kind);}
}
void OriginalBattleView::castNotice(unsigned identity,bool item,bool enemy){
    const auto& names=definitions.at("presentation").at(item?"item_names":"skill_names");
    const auto& name=names.at(identity);bannerKind=enemy?1:0;
    for(unsigned glyph=0;glyph<4;++glyph){const unsigned id=name.at(glyph);loadNameGlyph(id,0x41b+glyph*4,2,11);}
}
void OriginalBattleView::loadNameGlyph(unsigned glyph,unsigned tile,unsigned ink,unsigned paper){
    const auto& rows=content.dialogueGlyphRows(glyph?glyph:0x13000);
    for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){unsigned bits=unsigned(std::stoul(rows.at((t/2)*8+y).get<std::string>(),nullptr,16));for(unsigned x=0;x<8;x+=2){unsigned shift=15-((t%2)*8+x);atlas.at((tile+t)*32+y*4+x/2)=uint8_t(((bits&(1u<<shift))?ink:paper)<<4|((bits&(1u<<(shift-1)))?ink:paper));}}
}
void OriginalBattleView::paintForeground(const Json& tiles,unsigned x,unsigned y,unsigned width,unsigned height,unsigned attribute){
    if(x+width>64||y+height>32||tiles.size()!=width*height)throw std::runtime_error("Invalid foreground rectangle");
    foreground.assign(64*32,0);
    for(unsigned row=0;row<height;++row)for(unsigned col=0;col<width;++col)foreground[(row+y)*64+x+col]=uint16_t(attribute|tiles.at(row*width+col).get<unsigned>());
}
void OriginalBattleView::inspectPanel(const CombatSetup& setup,const Json& effect){
    const auto& unit=setup.units.at(effectTargets.front());
    for(const auto& entry:effect.at("panel_fonts"))loadNameGlyph(entry.at(0),entry.at(1),2,0);
    loadNameGlyph(effect.at("elements").at(unit.type),0x518,2,0);
    foreground.assign(64*32,0);
    for(unsigned y=0;y<2;++y)for(unsigned x=0;x<25;++x)foreground[(y+1)*64+x+6]=uint16_t(0x8000|effect.at("panel_tiles").at(y*25+x).get<unsigned>());
    const auto& hidden=effect.at("hidden_enemies");bool secret=std::find(hidden.begin(),hidden.end(),Json(unit.enemyId))!=hidden.end();
    for(unsigned field=0;field<2;++field){unsigned value=field?unit.mp:unit.hp,x=field?20:11;
        for(unsigned digit=0,divisor=100;digit<3;++digit,divisor/=10){
            unsigned tile=secret||value>999?effect.at("unavailable_digits").at(digit).get<unsigned>():0x4a2+((value/divisor)%10)*2;
            foreground[64+x+digit]=uint16_t(0x8000|tile);foreground[128+x+digit]=uint16_t(0x8000|(secret||value>999?effect.at("unavailable_digits").at(3+digit).get<unsigned>():tile+1));
        }
    }
}
unsigned OriginalBattleView::attackSound(const CombatSetup& setup,unsigned slot)const{return setup.units.at(slot).ally?definitions.at("party").at(std::to_string(setup.party.at(slot).id)).at("attack_sound").get<unsigned>():0x805e;}
bool OriginalBattleView::busy()const{
    if(summonPreludeActive()||skillEffectRunning||targetShake.active()||effectLinesRunning||effectPathsRunning)return true;
    for(unsigned i=0;i<8;++i)if(effects[i].active||popups[i].active||popups[i].pending||hurtPending[i]||hurtTicks[i]||koPending[i]||koTicks[i]||!popupQueues[i].empty())return true;
    return false;
}
BattleFeedback OriginalBattleView::feedback(BattleCue cue,const CombatSetup& setup,unsigned actor) const{
    bool reached=false;
    switch(cue){
    case BattleCue::AttackSound:reached=signalCounts.at(actor)>0;break;
    case BattleCue::AttackContact:
        if(signalCounts.at(actor)&&finishesAttackClip(setup,actor))return BattleFeedback::FollowThrough;
        reached=signalCounts.at(actor)>0;
        break;
    case BattleCue::AttackClipComplete:reached=stopped.at(actor);break;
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
}
void OriginalBattleView::resetCastPosition(unsigned actor){
    motions.at(actor)={};
    offsetX[actor]=0;
}
void OriginalBattleView::walkOff(const CombatSetup& setup){
    for(unsigned i=0;i<setup.clock.allyCount;++i)
        if(!setup.units[i].outOfFight())offsetX[i]+=3;
}
void OriginalBattleView::attackImpact(const CombatSetup& setup,unsigned actor,unsigned target){
    hit(setup,target,normalHitKind(setup,actor));
}
void OriginalBattleView::step(const CombatSetup& setup,uint8_t raster){
    signalCounts={};soundRequests.clear();windowFlash.step();
    paletteFlash.step(palette);paletteCycle.step(palette);if(summonPreludeActive())stepSummonPrelude(setup);else stepSkillEffect(setup,raster);
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];
        if(standingTicks[slot]&&!--standingTicks[slot])pose(setup,slot,"idle");
        if(unit.active&&(!frameIds[slot]||(modes[slot]=="ko"&&!unit.outOfFight())||(modes[slot]=="guard"&&!unit.guarding)))pose(setup,slot,"idle");
        if(hurtPending[slot]){hurtPending[slot]=false;hurtTicks[slot]=unit.ally&&hurtLanded[slot]&&!unit.guarding?20:10;recoil[slot]=unit.ally?16:-16;if(hurtTicks[slot]==20)pose(setup,slot,"hurt");}
        else if(hurtTicks[slot]&&!--hurtTicks[slot]){recoil[slot]=0;if(modes[slot]=="hurt")pose(setup,slot,"idle");}
        if(unit.active&&!unit.ailment.has(CombatStatus::Sleep))signalCounts[slot]=advance(animation(setup,slot),frameIndices[slot],ticks[slot],frameIds[slot],stopped[slot]);
        auto& icon=statusIcons[slot];
        if(!unit.active||!unit.ailment.icon()||unit.outOfFight())icon={};
        else for(const auto& clip:definitions.at("presentation").at("status_animations"))if(clip.at("frames").at(0).at(0)==unit.ailment.icon()){
            if(icon.source!=unit.ailment.icon()){icon={};icon.source=unit.ailment.icon();icon.frame=unit.ailment.icon();icon.ticks=clip.at("frames").at(0).at(1);}
            advance(clip,icon.index,icon.ticks,icon.frame,icon.stopped);break;
        }
        auto& effect=effects[slot];if(effect.active){const auto& clip=definitions.at("hits").at(effect.kind).at("animation");if(advance(clip,effect.index,effect.ticks,effect.frame,effect.stopped))effect.active=false;}
        auto& popup=popups[slot];
        if(!popup.active&&!popup.pending&&!popupQueues[slot].empty()){popup=popupQueues[slot].front();popupQueues[slot].pop_front();activatePopup(setup,slot);}
        else if(popup.pending&&!effect.active){activatePopup(setup,slot);}
        else if(popup.active){const auto& path=definitions.at("presentation").at("popup_y");if(popup.index<path.size())popup.y+=path.at(popup.index++).get<int>();else if(popup.hold)--popup.hold;else popup.active=false;}
        if(koPending[slot]&&!popup.active&&!popup.pending&&popupQueues[slot].empty()){koPending[slot]=false;hurtTicks[slot]=0;hurtPending[slot]=false;recoil[slot]=0;if(unit.ally)pose(setup,slot,"ko");else {koTicks[slot]=49;soundRequests.push_back(0x807c);}}
        else if(koTicks[slot])--koTicks[slot];
    }
    if(lineReveal.active()){lineReveal.step();for(unsigned i=0;i<144;++i)foregroundWipe[i]=lineReveal.values()[i];}
    paletteFade.step(fadeToSaved?effectScenePalette:palette);
    backgroundScroll.step();
    auto shakeDelta=targetShake.step();for(auto slot:effectTargets){offsetX[slot]+=shakeDelta[0];offsetY[slot]+=shakeDelta[1];}
    paletteBurst.step(palette,paletteFade);
    palettePulse.step(palette,paletteFade);
    foregroundScroll.step();
    bool paths=false;for(auto& p:particles)if(p.path.active()&&p.frame){paths=true;bool present=true;p.path.step(p.x,p.y,present,p.hidden);if(!present)p.frame=0;}effectPathsRunning=paths;
    bool moving=false;for(auto& p:particles)if(p.line.active()){if(p.frame)moving=true;p.line.step(p.x,p.y,p.depth,p.frame!=0);}effectLinesRunning=moving;
}
std::vector<uint32_t> OriginalBattleView::render(const CombatSetup& setup) const {
    std::vector<uint32_t> pixels(320*224,0);std::vector<bool> priority(256*224,false),occupied(256*224,false);
    auto sample=[&](unsigned tile,unsigned x,unsigned y){if(tile>=2048)throw std::runtime_error("Battle tile outside atlas");unsigned byte=atlas.at(tile*32+y*4+x/2);return x&1?byte&15:byte>>4;};
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
        unsigned index=0;
        if(y<144&&windowFlash.position()!=0){
            int horizontal=backgroundScroll.active()?(y==0&&targetShake.active()?targetShake.displacement()[0]:int(backgroundScroll.values()[y])):targetShake.displacement()[0];
            unsigned bx=unsigned(int(x)-horizontal)&511,by=unsigned(int(y)+targetShake.displacement()[1]+(columnScrollActive?backgroundColumns[x/16]:0))&255;if(backgroundRepeat)bx&=255;
            unsigned attr=bx<256&&by<144?background.at((by/8)*32+bx/8):0,sx=bx&7,sy=by&7;
            if(attr&0x800)sx=7-sx;
            if(attr&0x1000)sy=7-sy;
            unsigned color=sample(attr&2047,sx,sy);if(color)index=((attr>>13)&3)*16+color;
            priority[y*256+x]=bool(color&&(attr&0x8000));
            if(!foreground.empty()){
                unsigned ax=unsigned(int(x)-foregroundScroll.values()[y]-foregroundWipe[y])&511;
                unsigned ay=unsigned(int(y)+foregroundVertical)&255;
                unsigned front=foreground.at((ay/8)*64+ax/8),px=ax&7,py=ay&7;
                if(front&0x800)px=7-px;
                if(front&0x1000)py=7-py;
                unsigned value=sample(front&2047,px,py);
                if(value&&(!priority[y*256+x]||(front&0x8000))){index=((front>>13)&3)*16+value;priority[y*256+x]=bool(front&0x8000);}
            }
        }
        if(openingActive&&y<144){unsigned scroll=openingLines[y/2],source=(x+(y&1?scroll:0-scroll))&511;if(source<256){index=1;priority[y*256+x]=true;}}
        pixels[y*320+x+32]=rgb(palette[index]);
    }
    if(bannerKind>=0){const auto& banner=definitions.at("presentation").at("banners").at(unsigned(bannerKind));
        unsigned bx=banner.at("x").get<unsigned>()*8,by=banner.at("y").get<unsigned>()*8,w=banner.at("width").get<unsigned>(),h=banner.at("height").get<unsigned>();
        for(unsigned y=0;y<h*8;++y)for(unsigned x=0;x<w*8;++x){unsigned dx=bx+x,dy=by+y;if(dx>=256||dy>=224)continue;
            unsigned attr=banner.at("map").at((y/8)*w+x/8),sx=x&7,sy=y&7;if(attr&0x800)sx=7-sx;
            if(attr&0x1000)sy=7-sy;
            unsigned color=sample(attr&2047,sx,sy),at=dy*256+dx;if(color&&(!priority[at]||(attr&0x8000))){pixels[dy*320+dx+32]=rgb(palette[((attr>>13)&3)*16+color]);priority[at]=bool(attr&0x8000);}}
    }
    struct Sprite{unsigned frame=0,delta=0;int x=0,y=0,depth=0;bool silhouette=false,dying=false;unsigned age=0;int popup=-1;bool white=false,recolor=false;std::string library{};};std::vector<Sprite> sprites;
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];bool ghost=koPending[slot]||koTicks[slot];if((!unit.active&&!ghost)||!frameIds[slot]||partyHidden[slot]||(effectCasterHidden&&slot==effectCaster))continue;unsigned age=koTicks[slot]?49-koTicks[slot]:0;if(koTicks[slot]&&(age>=48||(age>=28&&((((age-28)/2)&1)==0))))continue;
        if(!frameLibraries[slot].empty()){sprites.push_back({frameIds[slot],0,int(setup.x[slot])+offsetX[slot]+recoil[slot],int(setup.y[slot])+offsetY[slot],effectDepth[slot]?effectDepth[slot]:int(setup.y[slot])+offsetY[slot]+40,flash[slot]||bool(koTicks[slot]),bool(koTicks[slot]),age,-1,flashWhite[slot],effectTint[slot],frameLibraries[slot]});continue;}
        unsigned height=unit.ally?40u:definitions.at("enemies").at(std::to_string(unit.enemyId)).at("height").get<unsigned>();const auto& frame=definitions.at("frames").at(std::to_string(frameIds[slot]));
        unsigned delta=frame.at("group").get<unsigned>()?(slot-4)*50+frame.at("tile_offset").get<unsigned>():0;
        sprites.push_back({frameIds[slot],delta,int(setup.x[slot])+offsetX[slot]+recoil[slot],int(setup.y[slot])+offsetY[slot],effectDepth[slot]?effectDepth[slot]:int(uint16_t(setup.y[slot]+offsetY[slot]+height)),flash[slot]||bool(koTicks[slot]),bool(koTicks[slot]),age,-1,flashWhite[slot],effectTint[slot]});
    }
    for(unsigned slot=0;slot<8;++slot){const auto& p=popups[slot];if(p.active)sprites.push_back({p.kind==5?101u:0u,0,int(setup.x[slot])+offsetX[slot]+recoil[slot]+p.x,p.y,p.depth,false,false,0,int(slot)});}
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];if(!unit.active||!unit.ailment.icon()||unit.outOfFight())continue;
        unsigned icon=unit.ailment.icon();
        bool known=false;for(const auto& clip:definitions.at("presentation").at("status_animations"))if(clip.at("frames").at(0).at(0)==icon){known=true;break;}
        if(!known)continue;
        if(statusIcons[slot].source==unit.ailment.icon())icon=statusIcons[slot].frame;
        auto b=bounds(setup,slot);sprites.push_back({icon,0,int(setup.x[slot])+b[2]/2,int(setup.y[slot])-16,int(setup.y[slot])+((b[3]+1)&255),false,false,0,-1});
    }
    for(const auto& effect:effects)if(effect.active)sprites.push_back({effect.frame,0,effect.x,effect.y,effect.depth,false,false,0,-1,false,false,effect.library});
    for(const auto& particle:particles)if(particle.frame&&!particle.delay&&!particle.hidden)sprites.push_back({particle.frame,!particle.library.empty()?0:definitions.at("frames").at(std::to_string(particle.frame)).at("group").get<unsigned>()?definitions.at("frames").at(std::to_string(particle.frame)).at("tile_offset").get<unsigned>():0,particle.x,particle.y,particle.depth,false,false,0,-1,false,particle.recolor,particle.library});
    std::stable_sort(sprites.begin(),sprites.end(),[](const Sprite& a,const Sprite& b){return a.depth>b.depth;});
    unsigned publishedParts=0;
    auto part=[&](const Sprite& sprite,unsigned attr,int px,int py,unsigned width,unsigned height){
        if(sprite.silhouette||sprite.recolor)attr=(attr&0x9fff)|0x6000;
        unsigned sx0=uint16_t(sprite.x+px),sy0=uint16_t(sprite.y+py);if(sx0<=0x60||sx0>=0x180||sy0<=0x60||sy0>=0x170)return;if(publishedParts>=80)return;++publishedParts;int left=int(sx0&511)-128,top=int(sy0&511)-128;
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int dx=left+int(x),dy=top+int(y);if(dx<0||dx>=256||dy<0||dy>=224)continue;unsigned sx=attr&0x800?width-1-x:x,sy=attr&0x1000?height-1-y:y,color=sample((attr&2047)+(sx/8)*(height/8)+sy/8,sx&7,sy&7),at=unsigned(dy)*256+unsigned(dx);if(!color||occupied[at])continue;occupied[at]=true;if(priority[at]&&!(attr&0x8000))continue;
            unsigned bank=(attr>>13)&3,value=bank?palette[bank*16+color]:partyColor(color);if(sprite.silhouette)value=sprite.dying&&sprite.age==47?0:sprite.dying?definitions.at("presentation").at("enemy_ko_colors").at((2-((sprite.age+1)/2))&3).get<unsigned>():sprite.white?0xeee:0;
            pixels[unsigned(dy)*320+unsigned(dx)+32]=rgb(value);
        }
    };
    for(const auto& sprite:sprites){
        if(!sprite.library.empty()){
            const auto& images=characterBanks.at(sprite.library);
            std::vector<uint32_t> colors(320,0);for(unsigned i=0;i<sharedPartyPalette.size();++i)colors[i]=rgb(partyColor(i));
            for(unsigned i=0;i<64;++i)colors[256+i]=rgb(palette[i]);
            for(const auto& part:images.frame(std::to_string(sprite.frame)).at("parts")){
                const int px=part.at("x"),py=part.at("y");const bool wrap=part.at("wrap");
                const unsigned sx0=uint16_t(sprite.x+px),sy0=uint16_t(sprite.y+py);
                if(wrap&&(sx0<=0x60||sx0>=0x180||sy0<=0x60||sy0>=0x170))continue;
                if(publishedParts>=80)break;
                publishedParts+=part.at("cost").get<unsigned>();
                const int left=wrap?int(sx0&511)-128:sprite.x+px-128,top=wrap?int(sy0&511)-128:sprite.y+py-128;
                for(unsigned y=0;y<part.at("height").get<unsigned>();++y)for(unsigned x=0;x<part.at("width").get<unsigned>();++x){
                    const int dx=left+int(x),dy=top+int(y);if(dx<0||dx>=256||dy<0||dy>=224||!(images.rgba(part,x,y)>>24))continue;
                    const unsigned at=unsigned(dy)*256+unsigned(dx);if(occupied[at])continue;occupied[at]=true;
                    if(priority[at]&&!part.at("priority").get<bool>())continue;
                    uint32_t value=images.color(part,x,y,colors);
                    if(sprite.recolor){
                        const unsigned binding=images.binding(part,x,y);unsigned match=(binding>>10)&15;
                        if(binding&0x4000){unsigned distance=~0u;match=1;
                            for(unsigned i=1;i<16;++i){unsigned d=0;for(unsigned c=0;c<3;++c){const int level=int(((value>>(16-c*8))&255)*7+127)/255;
                                const int delta=level-int((definitions.at("party_palette").at(i).get<unsigned>()>>(1+c*4))&7);d+=unsigned(delta*delta);}if(d<distance){distance=d;match=i;}}
                            unsigned transformed=0;for(unsigned c=0;c<3;++c){const unsigned shift=1+c*4;const int base=int(((value>>(16-c*8))&255)*7+127)/255;
                                const int channel=base+int((palette[48+match]>>shift)&7)-int((definitions.at("party_palette").at(match).get<unsigned>()>>shift)&7);
                                transformed|=unsigned(std::clamp(channel,0,7))<<shift;}value=rgb(transformed);
                        }else value=rgb(palette[48+match]);
                    }
                    if(sprite.silhouette)value=sprite.dying?rgb(sprite.age==47?0:definitions.at("presentation").at("enemy_ko_colors").at((2-((sprite.age+1)/2))&3).get<unsigned>()):sprite.white?0xffffff:0;
                    auto& target=pixels[unsigned(dy)*320+unsigned(dx)+32];
                    target=SpriteBank::blend(target,value,images.rgba(part,x,y)>>24);
                }
            }
            continue;
        }
        if(sprite.popup>=0&&popups[unsigned(sprite.popup)].kind!=5){auto digits=std::to_string(popups[unsigned(sprite.popup)].amount);for(unsigned i=0;i<digits.size();++i)part(sprite,0x67d0+unsigned(digits[i]-'0'),int(i*8),0,8,8);}
        else for(const auto& p:definitions.at("frames").at(std::to_string(sprite.frame)).at("parts"))part(sprite,(p.at("attribute").get<unsigned>()+sprite.delta)&65535,p.at("x"),p.at("y"),p.at("width"),p.at("height"));
    }
    return pixels;
}

void OriginalBattleView::summonPrelude(const CombatSetup& setup,unsigned caster){
    if(caster>=setup.clock.allyCount||!setup.units[caster].active||busy())throw std::runtime_error("Invalid summon prelude caster or overlap");
    summonSkillId=0;effectCaster=caster;particles={};effectTint={};effectTint[caster]=true;summonStreamOffset=0;summonStreamEnded=false;effectSpritesRunning=false;
    const auto& colors=definitions.at("party_palette");for(unsigned i=0;i<16;++i)palette[48+i]=colors.at(i);
    summonStage=SummonStage::Loading;
}
bool OriginalBattleView::summonedSkillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& selected,unsigned caster){
    if(skill<65||skill>74||selected.empty()||caster>=8||!setup.units[caster].active)return false;
    if(setup.units[caster].ally)summonPrelude(setup,caster);
    else {if(busy())throw std::runtime_error("Overlapping summon preparation");effectCaster=caster;summonStage=SummonStage::PrepareSkill;}
    summonSkillId=skill;summonTargets=selected;return true;
}
bool OriginalBattleView::stepSummonStream(const std::string& key,unsigned tile){
    if(summonStreamEnded)return true;
    const auto& bank=definitions.at("banks").at(key);
    if(!bankCache.count(key))bankCache[key]=ResourceBundle(content).byteData(bank.at("file").get<std::string>());
    const auto& bytes=*bankCache.at(key);if(bytes.size()!=bank.at("bytes").get<size_t>()||tile*32+bytes.size()>atlas.size())throw std::runtime_error("Invalid summon image bank");
    size_t count=std::min(size_t(20*32),bytes.size()-summonStreamOffset);std::copy_n(bytes.begin()+summonStreamOffset,count,atlas.begin()+tile*32+summonStreamOffset);summonStreamOffset+=count;if(count<20*32)summonStreamEnded=true;return false;
}
void OriginalBattleView::stepSummonPrelude(const CombatSetup& setup){
    const auto& prelude=definitions.at("summon_prelude");
    auto animate=[&]{
        bool any=false;for(unsigned i=0;i<8;++i){auto& p=particles[i];if(!p.active)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}
            const auto& clip=prelude.at(i?"mote_animation":summonStage==SummonStage::Exit?"exit_animation":"drop_animation");
            advance(clip,p.index,p.ticks,p.frame,p.stopped);if(p.stopped){p.active=false;if(clip.at("terminal")==251)p.frame=0;}
        }effectSpritesRunning=any;
    };
    if(summonStage>=SummonStage::PrepareSkill){
        const auto& effect=definitions.at("skill_effects").at(std::to_string(summonSkillId));
        const auto& form=definitions.at("summon_forms").at(std::to_string(summonSkillId));
        if(summonStage==SummonStage::PrepareSkill){
            preparedEffectPalette={};for(unsigned i=0;i<13;++i)preparedEffectPalette[3+i]=effect.at("palette").at(i);
            summonStreamOffset=0;summonStreamEnded=false;summonStage=SummonStage::LoadSkill;return;
        }
        if(summonStage==SummonStage::LoadSkill){if(stepSummonStream(effect.at("tiles"),0x41b))summonStage=SummonStage::PrepareForm;return;}
        if(summonStage==SummonStage::PrepareForm){
            palette[48]=palette[49]=palette[50]=0;for(unsigned i=0;i<13;++i)palette[51+i]=form.at("palette").at(i);
            summonStreamOffset=0;summonStreamEnded=false;summonStage=SummonStage::LoadForm;return;
        }
        if(summonStage==SummonStage::LoadForm){if(stepSummonStream(form.at("tiles"),0x500))summonStage=SummonStage::FinishPrepare;return;}
        if(summonStage==SummonStage::FinishPrepare){summonStage=SummonStage::Ready;return;}
        unsigned skill=summonSkillId,caster=effectCaster;auto selected=summonTargets;summonStage=SummonStage::Inactive;summonSkillId=0;
        startEffect(setup,skill,selected,false,caster,true);return;
    }
    if(summonStage==SummonStage::Loading){if(stepSummonStream(prelude.at("tiles"),0x41b))summonStage=SummonStage::Loaded;return;}
    if(summonStage==SummonStage::Loaded){
        auto b=bounds(setup,effectCaster);auto& p=particles[0];p.x=int(setup.x[effectCaster])+offsetX[effectCaster]+recoil[effectCaster]+b[2]/2;p.y=128;p.depth=int(setup.y[effectCaster])+offsetY[effectCaster]+((b[3]+2)&255);
        const auto& first=prelude.at("drop_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);summonStage=SummonStage::Descending;return;
    }
    particles[0].hidden=!particles[0].hidden;
    if(summonStage==SummonStage::Descending){auto& p=particles[0];p.y+=12;if(p.y>=p.depth){p.y=p.depth;p.active=true;effectSpritesRunning=true;summonStage=SummonStage::LandAnimation;}else return;}
    else if(summonStage==SummonStage::LandAnimation&&!effectSpritesRunning){
        auto b=bounds(setup,effectCaster);int x=int(setup.x[effectCaster])+offsetX[effectCaster]+recoil[effectCaster]+b[2]/2,y=int(setup.y[effectCaster])+offsetY[effectCaster]+b[3]/2,z=int(setup.y[effectCaster])+offsetY[effectCaster]+((b[3]+2)&255);
        const auto& first=prelude.at("mote_animation").at("frames").at(0);
        for(unsigned i=0;i<7;++i){const auto& place=prelude.at("placements").at(i);auto& p=particles[i+1];p.x=x+place.at(0).get<int>();p.y=y+place.at(1).get<int>();p.depth=z+place.at(2).get<int>();p.hidden=true;p.active=true;p.delay=1+i*7;p.frame=first.at(0);p.ticks=first.at(1);}
        effectSpritesRunning=true;summonStage=SummonStage::Motes;
    }else if(summonStage==SummonStage::Motes){
        bool any=false;for(unsigned i=1;i<8;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.hidden)continue;p.y-=8;if(p.y<=120){p.frame=0;p.active=false;}}
        if(!any){paletteFade.begin(49,std::vector<uint16_t>(15,0xeee),2,10);summonStage=SummonStage::Brighten;}
    }else if(summonStage==SummonStage::Brighten){if(!paletteFade.active())summonStage=SummonStage::Rise;else {animate();return;}}
    if(summonStage==SummonStage::Rise){
        offsetY[effectCaster]-=16;if(int(setup.y[effectCaster])+offsetY[effectCaster]<=88){partyHidden[effectCaster]=true;offsetY[effectCaster]=0;auto& p=particles[0];const auto& first=prelude.at("exit_animation").at("frames").at(0);p.index=0;p.stopped=false;p.frame=first.at(0);p.ticks=first.at(1);p.active=true;effectSpritesRunning=true;summonStage=SummonStage::Exit;}
    }else if(summonStage==SummonStage::Exit&&!effectSpritesRunning){for(unsigned i=0;i<setup.clock.allyCount;++i)partyHidden[i]=true;summonStage=summonSkillId?SummonStage::PrepareSkill:SummonStage::Inactive;return;}
    animate();
}
bool OriginalBattleView::skillEffect(const CombatSetup& setup,unsigned skill,unsigned target,unsigned caster){return skillEffect(setup,skill,std::vector<unsigned>{target},caster);}
bool OriginalBattleView::skillEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& selected,unsigned caster){return startEffect(setup,skill,selected,false,caster);}
bool OriginalBattleView::itemEffect(const CombatSetup& setup,unsigned item,unsigned target){return startEffect(setup,item,{target},true);}
bool OriginalBattleView::startEffect(const CombatSetup& setup,unsigned skill,const std::vector<unsigned>& selected,bool item,unsigned caster,bool summonPrepared){
    if(selected.empty())return false;
    const unsigned target=selected.front();
    const auto key=std::to_string(skill);
    const auto& table=definitions.at(item?"item_effects":"skill_effects");
    if(!table.contains(key))return false;
    if(skillEffectRunning)throw std::runtime_error("Overlapping skill presentations");
    const auto& effect=table.at(key);effectIsItem=item;effectSummonPrepared=summonPrepared;
    foreground.clear();foregroundScroll.clear();foregroundWipe={};foregroundVertical=0;backgroundColumns={};columnScrollActive=false;skyTrailsClosing=false;windowFlash.clear();lineReveal.clear();
    effectBaseBackground=background;fadeToSaved=rowShearActive=false;effectBasePalette=palette;effectTint={};effectDepth={};effectTargets=selected;paletteFade.clear();paletteBurst.clear();paletteFlash.clear();paletteCycle.clear();palettePulse.clear();skillStage=SkillStage::Particles;
    if(!summonPrepared)loadBank(effect.at("tiles"),0x41b);
    if(!summonPrepared){palette[48]=palette[49]=palette[50]=0;for(unsigned i=0;i<13;++i)palette[51+i]=effect.at("palette").at(i);}
    auto box=bounds(setup,target);
    const int x=int(setup.x[target])+offsetX[target]+recoil[target]+box[2]/2;
    const int middle=int(setup.y[target])+offsetY[target]+box[3]/2;
    const int bottom=int(setup.y[target])+offsetY[target]+((box[3]+1)&255);
    particles={};effectLinesRunning=effectPathsRunning=false;effectSkill=skill;effectTicks=0;skillEffectRunning=effectSpritesRunning=true;
    if(item){
        skillStage=SkillStage::ItemDarken;effectAnchorX=x;effectAnchorY=int(setup.y[target])+offsetY[target]+box[3];
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="serpent_scene"){
        paintForeground(effect.at("portrait"),32,2,15,13,0);effectTicks=15;effectAnchorX=0;skillStage=SkillStage::SerpentReveal;return true;
    }
    if(effect.at("family")=="sword_servant"){
        skillStage=SkillStage::SwordDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="ice_queen"){
        auto colors=effect.at("white_colors").get<std::vector<uint16_t>>();colors.resize(15);skillStage=SkillStage::QueenDarken;paletteFade.begin(17,colors,5,2);return true;
    }
    if(effect.at("family")=="wind_portrait"){
        skillStage=SkillStage::WindPortraitDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="monk_scene"){
        auto colors=effect.at("bright_colors").get<std::vector<uint16_t>>();colors.resize(15);skillStage=SkillStage::MonkBrighten;paletteFade.begin(17,colors,5,2);return true;
    }
    if(effect.at("family")=="sky_figure"){
        skillStage=SkillStage::SkyDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="row_storm"){
        effectScenePalette=palette;if(summonPrepared)for(unsigned i=0;i<16;++i)effectScenePalette[48+i]=preparedEffectPalette[i];skillStage=SkillStage::StormDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="rock_volley"){
        int launch=setup.units[target].ally?128:256,destination=setup.units[target].ally?256:128;
        for(unsigned i=0;i<8;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=launch+place.at(0).get<int>();p.y=128;p.originX=destination+place.at(1).get<int>();p.depth=p.originY=place.at(2);p.frame=place.at(3);p.period=place.at(4);p.countdown=place.at(5);p.hidden=true;}
        skillStage=SkillStage::RockDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="ice_veil"){
        effectAnchorX=setup.units[target].ally?1:0;skillStage=SkillStage::IceBrighten;
        paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),6,8);return true;
    }
    if(effect.at("family")=="summon_portrait"){
        skillStage=SkillStage::PortraitDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,5);return true;
    }
    if(effect.at("family")=="summon_scene"){
        effectAnchorX=setup.units[target].ally?1:0;
        skillStage=SkillStage::SceneDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="hero_dive"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Hero dive requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectAnchorX=int(setup.x[caster])+offsetX[caster]+recoil[caster];effectAnchorY=offsetY[caster];
        auto& p=particles[0];p.originX=x;p.originY=bottom+1;
        skillStage=SkillStage::DiveDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="snow_field"){
        effectAnchorX=setup.units[target].ally?256:128;
        for(unsigned i=0;i<15;++i)palette[33+i]=palette[49+i];
        for(auto slot:selected)effectTint[slot]=true;
        paletteFlash.begin(effect.at("flash_colors").get<std::vector<uint16_t>>(),true);soundRequests.push_back(effect.at("sound").get<uint16_t>());
        skillStage=SkillStage::SnowDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="wind_field"){
        effectAnchorX=setup.units[target].ally?1:-1;
        for(unsigned i=0;i<20;++i){auto& p=particles[i];p.x=effectAnchorX>0?120:392;p.y=effect.at("placements").at(i).at(0);p.depth=352;p.delay=1+i*6;p.period=effect.at("placements").at(i).at(1);p.hidden=true;}
        unsigned used=20;for(auto slot:selected){auto b=bounds(setup,slot);for(unsigned i=0;i<3;++i){auto& p=particles.at(used++);p.x=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2-effectAnchorX*effect.at("slashes").at(i).at(0).get<int>();p.y=int(setup.y[slot])+offsetY[slot]+b[3]/2+effect.at("slashes").at(i).at(1).get<int>();p.depth=int(setup.y[slot])+offsetY[slot]+((b[3]+2)&255);p.period=80+i*10;p.countdown=16;p.hidden=true;}}
        effectTicks=used;skillStage=SkillStage::WindDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="seven_orbs"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Seven orbs requires an explicit party caster");
        auto b=bounds(setup,caster);effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        int cx=int(setup.x[caster])+offsetX[caster]+recoil[caster]+b[2]/2,cy=int(setup.y[caster])+offsetY[caster]+((b[3]+2)&255);
        for(unsigned i=0;i<7;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=cx+place.at(0).get<int>();p.y=cy;p.depth=cy+place.at(1).get<int>();p.delay=place.at(2);p.countdown=place.at(3);p.hidden=true;}
        skillStage=SkillStage::OrbsDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="hero_flare"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Hero flare requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectCasterHidden=false;
        auto b=bounds(setup,caster);auto& p=particles[0];p.x=int(setup.x[caster])+offsetX[caster]+recoil[caster];p.y=int(setup.y[caster])+offsetY[caster];p.depth=p.y+b[3];
        effectAnchorX=x;effectAnchorY=middle;effectTicks=16;particles[1].depth=bottom+1;
        skillStage=SkillStage::FlareDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,1);return true;
    }
    if(effect.at("family")=="rising_shower"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Shower requires an explicit party caster");
        auto b=bounds(setup,caster);effectAnchorX=int(setup.x[caster])+offsetX[caster]+recoil[caster]+b[2]/2;effectAnchorY=int(setup.y[caster])+offsetY[caster]+((b[3]+2)&255);
        skillStage=SkillStage::ShowerDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),10,2);return true;
    }
    if(effect.at("family")=="sweeping_rider"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Rider requires an explicit party caster");
        auto b=bounds(setup,caster);auto& p=particles[0];p.x=int(setup.x[caster])+offsetX[caster]+recoil[caster];p.y=int(setup.y[caster])+offsetY[caster]+b[3];p.depth=p.y+1;p.period=16;
        effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        skillStage=SkillStage::RiderDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),10,4);return true;
    }
    if(effect.at("family")=="frost_pulse"){
        effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        skillStage=SkillStage::FrostDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="drain_streams"){
        if(caster>=8||!setup.units[caster].active)throw std::runtime_error("Drain requires an explicit active caster");
        effectCaster=caster;auto b=bounds(setup,caster);
        effectAnchorX=int(setup.x[caster])+offsetX[caster]+recoil[caster]+b[2]/2;
        effectAnchorY=int(setup.y[caster])+offsetY[caster]+b[3]/2;
        for(unsigned i=0;i<3;++i){auto& p=particles[i*5];p.x=x+effect.at("placements").at(i).at(0).get<int>();p.y=middle+effect.at("placements").at(i).at(1).get<int>();p.depth=bottom+1;p.delay=1+i*12;p.hidden=true;}
        skillStage=SkillStage::DrainDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="inspection"){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Inspection requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;
        unsigned used=0;for(const auto& place:effect.at("placements")){auto& p=particles[used];p.x=x+place.at(0).get<int>();p.y=bottom+1+place.at(1).get<int>();p.library=characterLibraries.at(effectCasterId);p.frame=characterBanks.at(p.library).document().at("effect_frames").at("inspection").at(place.at(2).get<unsigned>());p.depth=bottom+1+place.at(3).get<int>();p.delay=1+6*used++;p.countdown=10;p.hidden=true;}
        skillStage=SkillStage::InspectDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,4);return true;
    }
    if(effect.at("family")=="poison_mist"){
        unsigned used=0;for(const auto& place:effect.at("placements")){auto& p=particles[used++];p.delay=place.at(0);p.x=place.at(1);p.y=p.depth=place.at(2);p.hidden=true;}
        effectTicks=used;foregroundScroll.begin(effect.at("line_scroll").get<std::vector<int>>());
        for(unsigned i=0;i<13;++i)effectRestoreColors[i]=palette[51+i];
        for(unsigned i=51;i<64;++i)palette[i]=0x20;
        skillStage=SkillStage::PoisonDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,8);return true;
    }
    if(effect.at("family")=="sustained_quake"){
        skillStage=SkillStage::QuakeDarken;
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="centered_sigils"){
        unsigned used=0;for(auto slot:selected){auto b=bounds(setup,slot);
            for(unsigned copy=0;copy<effect.at("copies").get<unsigned>();++copy){auto& p=particles[used++];
                p.x=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2;
                p.y=int(setup.y[slot])+offsetY[slot]+b[3]/2;p.depth=int(setup.y[slot])+offsetY[slot]+((b[3]+2)&255);
                if(effect.contains("delayed_sound_limit")){const auto& place=effect.at("placements").at(copy);p.x+=place.at(0).get<int>();p.y+=place.at(1).get<int>();p.delay=place.at(2);p.hidden=true;}
            }
        }
        effectTicks=used;skillStage=SkillStage::BurstDarken;
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,effect.at("restore_cycles").get<uint8_t>());return true;
    }
    if(effect.at("family")=="falling_sparks"){
        const bool group=effect.at("group");unsigned used=0;
        for(const auto& place:effect.at("placements")){auto& p=particles[used++];
            p.x=group?place.at(0).get<int>():x+place.at(0).get<int>();p.y=128;
            p.originY=group?place.at(1).get<int>():bottom+1+place.at(1).get<int>();
            p.delay=place.at(group?3:2);p.period=group?place.at(2).get<unsigned>():8;
            p.depth=group?p.originY:bottom+1+place.at(3).get<int>();p.frame=effect.at("frame");p.hidden=true;
        }
        effectTicks=used;skillStage=SkillStage::SparksStart;
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,group?3:2);return true;
    }
    if(effect.at("family")=="staggered_tempest"){
        const bool relative=effect.at("relative");unsigned used=0;
        for(const auto& place:effect.at("placements")){auto& p=particles[used++];p.delay=place.at(0);p.x=place.at(1).get<int>()+(relative?x:0);p.y=place.at(2).get<int>()+(relative?bottom+1:0);p.depth=relative?bottom+1+place.at(3).get<int>():p.y;}
        effectTicks=used;skillStage=SkillStage::TempestDarken;
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="charged_projectile"||effect.at("family")=="charged_group"){
        if(caster>=setup.clock.allyCount||!setup.units[caster].ally)throw std::runtime_error("Charged move requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectCasterHidden=false;
        auto b=bounds(setup,caster);auto& hero=particles[0];hero.x=int(setup.x[caster])+offsetX[caster]+recoil[caster];hero.y=int(setup.y[caster])+offsetY[caster];hero.depth=hero.y+b[3];
        auto& flight=particles[1];bool fixed=effect.at("fixed_depth");flight.x=hero.x+b[2]/2;flight.y=hero.y+(fixed?b[3]/2:((b[3]+2)&255));flight.depth=fixed?int(setup.y[target])+offsetY[target]+((box[3]+2)&255):flight.y;
        flight.originX=x;flight.originY=fixed?middle:int(setup.y[target])+offsetY[target]+((box[3]+2)&255);
        skillStage=SkillStage::ChargedDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,effect.at("family")=="charged_group"?3:2);return true;
    }
    if(effect.at("family")=="alternating_volley"){
        unsigned used=0;for(const auto& place:effect.at("placements")){auto& p=particles[used];p.x=int(setup.x[target])+offsetX[target]+recoil[target]+((used&1)?box[2]+16:-16);p.y=int(setup.y[target])+offsetY[target]-16;
            p.depth=int(setup.y[target])+offsetY[target]+((box[3]+2)&255);p.originX=x+place.at(1).get<int>();p.originY=middle+place.at(2).get<int>();p.delay=place.at(0);++used;}
        effectTicks=used;skillStage=SkillStage::VolleyDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="stat_orbits"){
        effectAnchorX=x;effectAnchorY=middle;particles[0].depth=particles[1].depth=particles[2].depth=particles[3].depth=int(setup.y[target])+offsetY[target]+((box[3]+2)&255);
        skillStage=SkillStage::UtilityDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),2,2);return true;
    }
    if(effect.at("family")=="escape_smoke"){
        unsigned used=0;for(const auto& place:effect.at("placements")){auto& p=particles[used++];p.delay=place.at(0);p.x=place.at(1);p.y=place.at(2);p.depth=place.at(3);}
        effectTicks=used;skillStage=SkillStage::SmokeDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,3);return true;
    }
    if(effect.at("family")=="staggered_impacts"||effect.at("family")=="falling_impacts"){
        bool falling=effect.at("family")=="falling_impacts";unsigned used=0;
        for(auto slot:selected){auto b=bounds(setup,slot);int px=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2,depth=int(setup.y[slot])+offsetY[slot]+((b[3]+2)&255);
            for(const auto& place:effect.at("placements")){auto& p=particles.at(used++);
                if(falling){p.x=px+place.at(0).get<int>();p.y=128;p.originY=depth+place.at(1).get<int>();p.delay=place.at(2);p.depth=depth+place.at(3).get<int>();}
                else {p.delay=place.at(0);p.x=px+place.at(1).get<int>();p.y=depth+place.at(2).get<int>();p.depth=depth+place.at(3).get<int>();}
            }}
        effectTicks=used;skillStage=falling?SkillStage::FallDarken:SkillStage::MeteorDarken;
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,falling?2:1);return true;
    }
    if(effect.at("family")=="horizontal_gusts"){
        effectAnchorX=setup.units[target].ally?112:400;
        skillStage=SkillStage::GustDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="target_burst"||effect.at("family")=="rising_flare"){
        const bool burst=effect.at("family")=="target_burst";unsigned used=0;
        for(auto slot:selected){auto b=bounds(setup,slot);int px=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2;
            int py=int(setup.y[slot])+offsetY[slot],depth=py+((b[3]+2)&255);
            if(burst)for(const auto& place:effect.at("placements")){auto& p=particles.at(used++);p.x=px+place.at(1).get<int>();p.y=py+b[3]/2+place.at(2).get<int>();p.depth=depth;p.delay=place.at(0);}
            else {auto& p=particles.at(used++);p.x=px;p.y=p.depth=depth;}}
        effectTicks=used;skillStage=SkillStage::BurstDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="drifting_impact"){
        for(unsigned i=0;i<selected.size();++i){unsigned slot=selected[i];auto b=bounds(setup,slot);auto& p=particles[i];
            p.x=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2;p.y=p.depth=int(setup.y[slot])+offsetY[slot]+((b[3]+2)&255);}
        skillStage=SkillStage::ImpactDarken;paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,2);return true;
    }
    if(effect.at("family")=="group_healing"){
        const unsigned first=setup.units[target].ally?0:4,count=first?setup.clock.enemyCount:setup.clock.allyCount;
        effectTargets.clear();unsigned used=0;
        for(unsigned slot=first;slot<first+count;++slot)if(setup.units[slot].active&&frameIds[slot]){
            effectTargets.push_back(slot);auto b=bounds(setup,slot);auto& p=particles[used++];p.frame=effect.at("frame");p.recolor=true;
            p.x=int(setup.x[slot])+offsetX[slot]+recoil[slot]+b[2]/2;p.y=int(setup.y[slot])+offsetY[slot]+b[3];p.depth=int(setup.y[slot])+offsetY[slot]+((b[3]-1)&255);
        }
        skillStage=SkillStage::GroupFade;paletteFade.begin(48,definitions.at("party_palette").get<std::vector<uint16_t>>(),12,8);return true;
    }
    if(effect.at("family")=="revival"){
        skillStage=SkillStage::ReviveDarken;effectAnchorX=x;effectAnchorY=int(setup.y[target])+offsetY[target]+((box[3]+2)&255);
        paletteFade.begin(17,effect.at("black_background").get<std::vector<uint16_t>>(),5,4);return true;
    }
    const bool healing=effect.at("family")=="healing_motes";
    const auto& frames=effect.at("animation").at("frames");
    for(unsigned i=0;i<effect.at("placements").size();++i){
        const auto& placement=effect.at("placements").at(i);auto& particle=particles[i];
        particle.active=true;particle.delay=placement.at(0);
        if(healing){particle.x=x;particle.y=int(setup.y[target])+offsetY[target]-16;
            particle.depth=bottom+placement.at(2).get<int>();particle.period=particle.countdown=placement.at(1);}
        else {particle.x=x+placement.at(1).get<int>();particle.y=middle+placement.at(2).get<int>();particle.depth=bottom;}
        particle.frame=frames.at(0).at(0);particle.ticks=frames.at(0).at(1);
    }
    soundRequests.push_back(effect.at("sound").get<uint16_t>());
    return true;
}
void OriginalBattleView::stepSkillEffect(const CombatSetup& setup,uint8_t raster){
    if(!skillEffectRunning)return;
    const auto& effect=definitions.at(effectIsItem?"item_effects":"skill_effects").at(std::to_string(effectSkill));
    if(skillStage==SkillStage::SerpentReveal){
        effectAnchorX-=8;foregroundWipe.fill(effectAnchorX);if(--effectTicks)return;
        paletteFade.begin(51,effectSummonPrepared?std::vector<uint16_t>(preparedEffectPalette.begin()+3,preparedEffectPalette.end()):std::vector<uint16_t>(palette.begin()+51,palette.end()),8,8);skillStage=SkillStage::SerpentEffectRestore;return;
    }
    if(skillStage==SkillStage::SerpentEffectRestore){
        if(paletteFade.active())return;
        columnScrollActive=true;backgroundColumns={};effectTicks=128;pulseCount=1;effectAnchorY=0;palette[0]=0x600;
        for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.y=p.originY=p.depth=place.at(1);p.frame=place.at(2);p.delay=place.at(3);p.period=place.at(4);p.hidden=true;}
        paletteFade.begin(16,effect.at("white_colors").get<std::vector<uint16_t>>(),10,3);skillStage=SkillStage::SerpentRise;soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
    }
    if(skillStage==SkillStage::SerpentRise||skillStage==SkillStage::SerpentBrighten){
        for(unsigned i=0;i<20;++i){auto& p=particles[i];if(p.delay){--p.delay;continue;}p.hidden=!p.hidden;p.y-=int(p.period);if(p.y<=128)p.y=p.originY;}
        if(!--pulseCount){pulseCount=3;const auto& wave=effect.at("column_wave");for(unsigned i=0;i<16;++i)backgroundColumns[i]=wave.at((effectAnchorY+int(i))%int(wave.size()));effectAnchorY=(effectAnchorY+1)%int(wave.size());}
        if(skillStage==SkillStage::SerpentRise&&!--effectTicks){paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),10,8);skillStage=SkillStage::SerpentBrighten;return;}
        if(skillStage==SkillStage::SerpentBrighten&&!paletteFade.active()){
            columnScrollActive=false;backgroundColumns={};palette[0]=0;foreground.clear();foregroundWipe={};particles={};for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
            auto colors=std::vector<uint16_t>(effectBasePalette.begin()+16,effectBasePalette.begin()+48);auto party=definitions.at("party_palette").get<std::vector<uint16_t>>();colors.insert(colors.end(),party.begin(),party.end());
            paletteFade.begin(16,colors,12,8);skillStage=SkillStage::SerpentRestore;
        }return;
    }
    if(skillStage==SkillStage::SerpentRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(skillStage==SkillStage::SwordDarken){
        if(paletteFade.active())return;
        paintForeground(effect.at("portrait"),48,1,16,14,0);effectTicks=0;skillStage=SkillStage::SwordReveal;return;
    }
    if(skillStage==SkillStage::SwordReveal){
        if(effectTicks<112){foregroundWipe[8+effectTicks++]=256;return;}
        for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.y=128;p.depth=p.originY=place.at(1);p.frame=478;p.delay=1+i*6;p.hidden=true;}
        skillStage=SkillStage::SwordFall;return;
    }
    if(skillStage==SkillStage::SwordFall){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.delay){if(--p.delay)continue;p.hidden=false;}
            if(!p.motion){p.y+=8;if(p.y<p.originY)continue;p.y=p.originY;++p.frame;p.motion=1;if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());}
            else if(p.motion==1){p.motion=2;++p.frame;}
            else if(p.motion==2){p.motion=3;p.active=true;const auto& first=effect.at("animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);effectSpritesRunning=true;sounded=true;
                if(!paletteBurst.active())for(unsigned color=0;color<15;++color)effectRestoreColors[color]=palette[17+color];
                paletteBurst.begin(17,effect.at("bright_colors").get<std::vector<uint16_t>>(),1,5);}
        }
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any){targetShake.requestStop();effectTicks=112;skillStage=SkillStage::SwordHide;return;}
    }
    if(skillStage==SkillStage::SwordHide){
        if(effectTicks){foregroundWipe[8+--effectTicks]=0;return;}
        foreground.clear();foregroundWipe={};for(unsigned i=49;i<64;++i)palette[i]=0xeee;effectTicks=1;skillStage=SkillStage::SceneRebuild;return;
    }
    if(skillStage==SkillStage::QueenDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<3;++i){auto& p=particles[i];p.x=384;p.y=144;p.depth=272;p.frame=525;p.delay=1+i*7;p.hidden=true;}skillStage=SkillStage::QueenApproach;return;
    }
    if(skillStage==SkillStage::QueenApproach){
        bool any=false;for(unsigned i=0;i<3;++i){auto& p=particles[i];if(p.motion)continue;any=true;if(p.delay){if(--p.delay)continue;p.hidden=false;}
            p.x-=4;if(p.x<=304){p.motion=1;if(i)p.frame=0;}else if(i)p.hidden=!p.hidden;}
        if(any)return;
        effectScenePalette=palette;
        paletteFade.begin(16,effect.at("white_colors").get<std::vector<uint16_t>>(),10,8);skillStage=SkillStage::QueenWhite;return;
    }
    if(skillStage==SkillStage::QueenWhite){
        if(paletteFade.active())return;
        foreground.assign(64*32,0);for(unsigned y=0;y<24;++y)for(unsigned x=0;x<64;++x)foreground[y*64+x]=uint16_t(0x8000|effect.at("portrait").at((y%8)*8+x%8).get<unsigned>());
        effectAnchorX=0;effectTicks=48;pulseCount=64;windowFlash.begin();paletteFade.begin(16,std::vector<uint16_t>(effectScenePalette.begin()+16,effectScenePalette.end()),8,8);skillStage=SkillStage::QueenSlide;soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
    }
    if(skillStage==SkillStage::QueenSlide){
        if(effectTicks){if(!--effectTicks)windowFlash.requestStop();}
        if(!effectTicks){effectAnchorX-=4;if(pulseCount&&!--pulseCount)paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),10,8);}
        effectAnchorX-=4;foregroundWipe.fill(effectAnchorX);
        if(paletteFade.active()||pulseCount)return;
        foreground.clear();foregroundWipe={};particles[0].frame=0;for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
        auto colors=std::vector<uint16_t>(effectBasePalette.begin()+16,effectBasePalette.begin()+48);for(unsigned i=0;i<16;++i)colors[i]=definitions.at("backgrounds").at(setup.kind).at("palette").at(i);
        auto party=definitions.at("party_palette").get<std::vector<uint16_t>>();colors.insert(colors.end(),party.begin(),party.end());
        paletteFade.begin(16,colors,8,8);skillStage=SkillStage::QueenRestore;return;
    }
    if(skillStage==SkillStage::QueenRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(skillStage==SkillStage::WindPortraitDarken){
        if(paletteFade.active())return;
        paintForeground(effect.at("portrait"),52,1,11,13,0x8000);effectTicks=1;pulseCount=0;skillStage=SkillStage::WindPortraitReveal;return;
    }
    if(skillStage==SkillStage::WindPortraitReveal){
        if(--effectTicks)return;
        effectTicks=4;bool any=false;
        for(unsigned i=0;i<104;++i){unsigned delay=i/8+1+i%8;if(pulseCount<delay){any=true;if(pulseCount+1==delay)foregroundWipe[8+i]=256;}}
        ++pulseCount;if(any)return;
        const auto& first=effect.at("animation").at("frames").at(0);const auto& path=effect.at("trajectory");
        for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.y=p.depth=place.at(1);p.delay=place.at(2);p.frame=first.at(0);p.ticks=first.at(1);p.active=p.hidden=true;
            OriginalEffectPath::Clip clip{path.at("steps").get<std::vector<std::array<int,2>>>(),path.at("repeats"),path.at("removes"),path.at("blink_from")};p.path.begin(std::move(clip),3,3,uint8_t(p.delay));}
        effectSpritesRunning=effectPathsRunning=true;skillStage=SkillStage::WindPortraitMotes;soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }
    if(skillStage==SkillStage::WindPortraitMotes&&!effectSpritesRunning&&!effectPathsRunning){
        skillStage=SkillStage::WindPortraitBlack;paletteFade.begin(16,std::vector<uint16_t>(32,0),6,4);return;
    }else if(skillStage==SkillStage::WindPortraitBlack&&!paletteFade.active()){
        skillStage=SkillStage::WindPortraitWhite;paletteFade.begin(16,std::vector<uint16_t>(48,0),6,8);return;
    }else if(skillStage==SkillStage::WindPortraitWhite&&!paletteFade.active()){
        foreground.clear();foregroundWipe={};for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
        auto colors=std::vector<uint16_t>(effectBasePalette.begin()+16,effectBasePalette.begin()+48);auto party=definitions.at("party_palette").get<std::vector<uint16_t>>();colors.insert(colors.end(),party.begin(),party.end());
        
        paletteFade.begin(16,colors,6,8);skillStage=SkillStage::WindPortraitRestore;return;
    }
    if(skillStage==SkillStage::WindPortraitRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(effect.at("family")=="monk_scene"&&lineReveal.active()){lineReveal.step();for(unsigned i=0;i<144;++i)foregroundWipe[i]=lineReveal.values()[i];}
    if(skillStage==SkillStage::MonkBrighten){
        if(paletteFade.active())return;
        paintForeground(effect.at("portrait"),47,0,17,12,0x8000);auto& p=particles[0];p.x=272;p.y=232;p.depth=272;p.frame=518;lineReveal.begin(96,16);skillStage=SkillStage::MonkReveal;return;
    }
    if(skillStage==SkillStage::MonkReveal){
        if(lineReveal.active())return;
        foregroundWipe.fill(256);foregroundVertical=0;effectTicks=4;skillStage=SkillStage::MonkRise;return;
    }
    if(skillStage==SkillStage::MonkRise){
        foregroundVertical-=8;if(--effectTicks)return;
        auto& p=particles[0];p.x=272;p.y=184;p.depth=272;p.frame=516;p.period=24;p.countdown=24;
        targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),uint8_t(6));skillStage=SkillStage::MonkHold;soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }
    if(skillStage==SkillStage::MonkHold){
        auto& p=particles[0];if(p.period){--p.period;return;}p.hidden=!p.hidden;if(--p.countdown)return;
        particles={};for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& particle=particles[i];particle.x=place.at(0);particle.y=128;particle.depth=particle.originY=place.at(1);particle.frame=517;particle.delay=place.at(2);particle.countdown=place.at(3);particle.hidden=true;}
        skillStage=SkillStage::MonkFall;return;
    }
    if(skillStage==SkillStage::MonkFall){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame||p.motion)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}p.y+=6;if(p.y<p.originY)continue;p.y=p.originY;p.motion=1;sounded=true;
            if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
            const auto& path=effect.at("trajectory");OriginalEffectPath::Clip clip{path.at("steps").get<std::vector<std::array<int,2>>>(),path.at("repeats"),path.at("removes"),path.at("blink_from")};p.path.begin(std::move(clip),2,2,0,bool(p.countdown&2),bool(p.countdown&1));effectPathsRunning=true;
        }
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any)skillStage=SkillStage::MonkPaths;
    }else if(skillStage==SkillStage::MonkPaths&&!effectPathsRunning){
        targetShake.requestStop();paletteFade.begin(51,std::vector<uint16_t>(13,0xeee),8,5);skillStage=SkillStage::MonkParticleWhite;return;
    }
    if(skillStage==SkillStage::MonkParticleWhite){
        if(paletteFade.active())return;
        paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),8,8);skillStage=SkillStage::MonkSceneWhite;return;
    }
    if(skillStage==SkillStage::MonkSceneWhite){
        if(paletteFade.active())return;
        foreground.clear();for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}auto colors=std::vector<uint16_t>(effectBasePalette.begin()+16,effectBasePalette.begin()+48);auto party=definitions.at("party_palette").get<std::vector<uint16_t>>();colors.insert(colors.end(),party.begin(),party.end());
        
        paletteFade.begin(16,colors,8,8);skillStage=SkillStage::MonkRestore;return;
    }
    if(skillStage==SkillStage::MonkRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(effect.at("family")=="sky_figure"&&skillStage!=SkillStage::SkyDarken){
        bool any=false;for(unsigned i=1;i<=30;++i){auto& p=particles[i];if(!p.frame)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}p.y-=8;
            if(p.y<=128){if(skyTrailsClosing)p.frame=0;else p.y=p.originY;}
        }
        if(skyTrailsClosing&&!any)pulseOn=true;
    }
    if(skillStage==SkillStage::SkyDarken){
        if(paletteFade.active())return;
        auto& main=particles[0];main.x=328;main.y=76;main.depth=240;main.frame=509;main.period=1;
        for(unsigned group=0;group<10;++group)for(unsigned copy=0;copy<3;++copy){const auto& place=effect.at("placements").at(group);auto& p=particles[1+group*3+copy];p.x=place.at(0);p.y=p.depth=p.originY=place.at(1);p.frame=place.at(2).get<unsigned>()+copy;p.delay=1+group*6+copy*6;p.hidden=true;}
        skillStage=SkillStage::SkyDescend;return;
    }
    if(skillStage==SkillStage::SkyDescend){
        auto& main=particles[0];if(--main.period)return;main.period=2;if(++main.y<192)return;main.y=192;main.period=1;main.countdown=35;main.motion=0;main.originX=31;
        effectScenePalette=palette;windowFlash.begin();paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),14,8);skillStage=SkillStage::SkyRows;soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
    }
    if(skillStage==SkillStage::SkyRows){
        auto& main=particles[0];if(!--main.period){
            if(!--main.countdown){main.frame=0;skillStage=SkillStage::SkyBrightenWait;return;}
            main.period=4;unsigned tile=0xe400|effect.at("row_pattern").at(main.motion++).get<unsigned>();
            if(foreground.empty())foreground.assign(64*32,0);
            for(unsigned x=0;x<32;++x)foreground[unsigned(main.originX)*64+x]=uint16_t(tile);
            main.originX=(main.originX+31)%32;
        }
        foregroundVertical=int16_t(uint16_t(foregroundVertical-2));return;
    }
    if(skillStage==SkillStage::SkyBrightenWait){
        if(paletteFade.active())return;
        const auto& picture=effect.at("portrait");foreground.assign(64*32,0);for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)foreground[y*64+x]=uint16_t(0x8000|picture.at((y%18)*32+x).get<unsigned>());
        foregroundVertical=0;effectTicks=64;pulseCount=0;pulseOn=false;skillStage=SkillStage::SkySlide;paletteFade.begin(16,std::vector<uint16_t>(effectScenePalette.begin()+16,effectScenePalette.end()),8,8);return;
    }
    if(skillStage==SkillStage::SkySlide){
        foregroundVertical=int16_t(uint16_t(foregroundVertical+12));if(--effectTicks)return;effectTicks=6;
        for(unsigned y=0;y<32;++y){foreground[y*64+pulseCount]=0;foreground[y*64+31-pulseCount]=0;}
        if(++pulseCount==16){skyTrailsClosing=true;skillStage=SkillStage::SkyTrails;}return;
    }
    if(skillStage==SkillStage::SkyTrails){
        if(!pulseOn)return;
        for(unsigned i=49;i<64;++i)palette[i]=0xeee;
        effectTicks=1;skillStage=SkillStage::SceneRebuild;return;
    }
    if(effect.at("family")=="row_storm"){
        if(rowShearActive)for(unsigned row=0;row<18;++row)for(unsigned line=0;line<8;++line)foregroundWipe[row*8+line]=uint16_t(foregroundWipe[row*8+line]+effect.at("row_deltas").at(row).get<int>());
        if(rowShearActive){bool sounded=false;for(unsigned i=0;i<28;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;sounded=true;}}if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());}
    }
    if(skillStage==SkillStage::StormDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<3;++i){auto& p=particles[i];p.x=352;p.y=76;p.depth=272;p.frame=500;const auto& path=effect.at("trajectories").at(i?1:0);OriginalEffectPath::Clip clip{path.at("steps").get<std::vector<std::array<int,2>>>(),path.at("repeats"),path.at("removes"),path.at("blink_from")};p.path.begin(std::move(clip),2,2,uint8_t(1+i*10),true,false);}
        effectPathsRunning=true;skillStage=SkillStage::StormPaths;return;
    }
    if(skillStage==SkillStage::StormPaths){
        if(effectPathsRunning)return;
        foreground.assign(64*32,0);effectTicks=15;pulseCount=2;skillStage=SkillStage::StormRow;
    }
    if(skillStage==SkillStage::StormRow){
        for(unsigned x=0;x<pulseCount;++x)foreground[9*64+effectTicks+x]=uint16_t(0x8000|effect.at("middle_tiles").at(x).get<unsigned>());
        pulseCount+=2;
        if(effectTicks--==0){
            for(unsigned y=0;y<18;++y)for(unsigned x=32;x<64;++x)foreground[y*64+x]=0xe41c;
            effectTicks=71;auto colors=effect.at("bright_colors").get<std::vector<uint16_t>>();colors.resize(32);paletteFade.begin(16,colors,9,8);skillStage=SkillStage::StormReveal;
        }return;
    }
    if(skillStage==SkillStage::StormReveal){
        foregroundWipe[effectTicks]=foregroundWipe[143-effectTicks]=256;
        if(effectTicks--==0){for(unsigned i=48;i<64;++i)palette[i]=0xeee;skillStage=SkillStage::StormBrightenWait;}return;
    }
    if(skillStage==SkillStage::StormBrightenWait){
        if(paletteFade.active())return;
        foreground.assign(64*32,0);for(unsigned y=0;y<18;++y)for(unsigned x=0;x<64;++x)foreground[y*64+x]=uint16_t(effect.at(y<9?"top_tiles":"bottom_tiles").at((y%9)*8+x%8).get<unsigned>());
        foregroundWipe={};rowShearActive=true;for(unsigned i=0;i<13;++i)palette[19+i]=effectSummonPrepared?definitions.at("summon_forms").at(std::to_string(effectSkill)).at("palette").at(i):effect.at("palette").at(i);
        particles={};for(unsigned i=0;i<28;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.y=p.depth=place.at(1);p.angle=place.at(2);p.delay=place.at(3);p.active=true;p.hidden=true;const auto& first=effect.at("animations").at(p.angle).at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);}
        effectSpritesRunning=true;effectTicks=96;skillStage=SkillStage::StormField;paletteFade.begin(32,std::vector<uint16_t>(effectScenePalette.begin()+32,effectScenePalette.end()),2,8);
    }else if(skillStage==SkillStage::StormField&&!paletteFade.active()){
        // The pulse retains these thirteen colors for the next effect too.
        // Loading a summon palette does not overwrite that retained history.
        for(unsigned i=0;i<13;++i)effectRestoreColors[i]=palette[51+i];
        palettePulse.begin(51,std::vector<uint16_t>(13,0xeee),1,6,6);skillStage=SkillStage::StormPulse;
    }else if(skillStage==SkillStage::StormPulse){
        if(!--effectTicks){palettePulse.requestStop();skillStage=SkillStage::StormPulseStop;}
    }else if(skillStage==SkillStage::StormPulseStop&&!palettePulse.active()){
        skillStage=SkillStage::StormWhiteExit;paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),10,8);
    }else if(skillStage==SkillStage::StormWhiteExit&&!paletteFade.active()&&!effectSpritesRunning){
        foreground.clear();foregroundWipe={};rowShearActive=false;effectTint={};partyHidden={};skillStage=SkillStage::StormRestore;
        paletteFade.begin(16,std::vector<uint16_t>(effectBasePalette.begin()+16,effectBasePalette.begin()+48),10,8);return;
    }
    if(skillStage==SkillStage::StormRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::RockDarken){if(!paletteFade.active())skillStage=SkillStage::RockMoving;return;}
    if(skillStage==SkillStage::RockMoving){
        unsigned finished=0;bool sounded=false;
        for(unsigned i=0;i<8;++i){auto& p=particles[i];
            if(p.motion==0){if(--p.period)continue;p.hidden=false;p.motion=1;p.line.begin(p.originX,p.originY,uint8_t(p.countdown),true);}
            if(p.motion==2){++finished;continue;}if(p.line.active())continue;
            p.motion=2;p.active=true;p.index=0;p.stopped=false;const auto& first=effect.at("animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);effectSpritesRunning=true;sounded=true;
            if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),uint8_t(5));
            for(unsigned copy=0;copy<4;++copy){const auto& place=effect.at("debris").at(copy);auto& debris=particles[8+(7-i)*4+copy];debris={};debris.x=p.originX+place.at(0).get<int>();debris.y=p.originY-1+place.at(1).get<int>();debris.depth=p.originY-1;debris.frame=256+place.at(2).get<unsigned>();debris.hidden=true;
                const auto& path=effect.at("trajectories").at(place.at(3).get<unsigned>());OriginalEffectPath::Clip clip{path.at("steps").get<std::vector<std::array<int,2>>>(),path.at("repeats"),path.at("removes"),path.at("blink_from")};unsigned flags=place.at(4);
                debris.path.begin(std::move(clip),2,2,place.at(5),bool(flags&2),bool(flags&1));effectPathsRunning=true;
            }
        }
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(finished==8)skillStage=SkillStage::RockWait;
    }else if(skillStage==SkillStage::RockWait&&!effectSpritesRunning&&!effectPathsRunning&&!targetShake.active()){
        skillStage=SkillStage::RockRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
    }
    if(skillStage==SkillStage::RockRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(effect.at("family")=="ice_veil"&&backgroundScroll.active())backgroundScroll.step();
    if(skillStage==SkillStage::IceBrighten){
        if(paletteFade.active())return;
        background.assign(32*18,0xe5ae);const auto& image=effect.at("reveal_map");for(unsigned y=0;y<18;++y)for(unsigned x=0;x<24;++x)background[y*32+x+4]=uint16_t(0x8000|image.at(y*24+x).get<unsigned>());
        backgroundRepeat=false;foreground.assign(64*32,0);for(unsigned y=0;y<18;++y)for(unsigned x=0;x<32;++x)foreground[y*64+x]=0xe5ae;
        effectTicks=3;pulseCount=15;skillStage=SkillStage::IceReveal;return;
    }
    if(skillStage==SkillStage::IceReveal){
        if(--effectTicks)return;
        effectTicks=4;
        for(unsigned y=0;y<18;++y){foreground[y*64+pulseCount]=0;foreground[y*64+31-pulseCount]=0;}
        if(pulseCount--==0){
            paintForeground(effect.at("veil_map"),4,0,24,18,0x8000);background=effectBaseBackground;backgroundRepeat=true;effectScenePalette=effectBasePalette;fadeToSaved=true;
            skillStage=SkillStage::IceSavedTint;paletteFade.begin(17,effect.at("pink_colors").get<std::vector<uint16_t>>(),1,3);
        }return;
    }
    if(skillStage==SkillStage::IceSavedTint){
        if(paletteFade.active())return;
        fadeToSaved=false;effectTicks=58;skillStage=SkillStage::IceWait;backgroundScroll.begin(effect.at("line_scroll").get<std::vector<int>>());
        paletteFade.begin(16,std::vector<uint16_t>(effectScenePalette.begin()+16,effectScenePalette.begin()+48),6,8);return;
    }
    if(skillStage==SkillStage::IceWait){
        if(--effectTicks)return;
        skillStage=SkillStage::IceCover;effectTicks=0;paletteFade.begin(51,std::vector<uint16_t>(13,0xeee),8,8);return;
    }
    if(skillStage==SkillStage::IceCover){
        foregroundWipe[effectTicks]=foregroundWipe[143-effectTicks]=256;
        if(++effectTicks==72){
            foreground.clear();for(unsigned i=0;i<13;++i)palette[51+i]=effectSummonPrepared?definitions.at("summon_forms").at(std::to_string(effectSkill)).at("palette").at(i):effect.at("palette").at(i);
            for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.depth=p.originY=place.at(1);p.y=144;p.frame=493;p.delay=place.at(2);p.hidden=true;}
            skillStage=SkillStage::IceFall;
        }return;
    }
    if(skillStage==SkillStage::IceFall){
        unsigned lastActive=0;bool sounded=false;
        for(unsigned i=0;i<20;++i){auto& p=particles[i];lastActive=0;if(p.motion)continue;lastActive=255;
            if(p.delay){if(!--p.delay)p.hidden=false;continue;}
            p.y+=16;if(p.y<p.originY)continue;p.y=p.originY;p.motion=1;p.active=true;const auto& first=effect.at("animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);
            auto& splash=particles[39-i];splash.x=p.x;splash.y=p.y;splash.depth=p.depth+1;splash.active=true;const auto& clip=effect.at("splash_animation").at("frames").at(0);splash.frame=clip.at(0);splash.ticks=clip.at(1);
            if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
            sounded=true;effectSpritesRunning=true;lastActive=((19-i)*48)&255;
        }
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!lastActive)skillStage=SkillStage::IceFinish;
    }else if(skillStage==SkillStage::IceFinish&&!effectSpritesRunning){
        targetShake.requestStop();
        if(!effectAnchorX){for(unsigned i=49;i<64;++i)palette[i]=0xeee;effectTicks=1;skillStage=SkillStage::SceneRebuild;return;}
        backgroundScroll.clear();foregroundWipe={};skillStage=SkillStage::SceneRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,3);return;
    }
    if(skillStage==SkillStage::PortraitDarken){
        if(paletteFade.active())return;
        paintForeground(effect.at("portrait"),23,2,8,14,0);skillStage=SkillStage::PortraitReveal;paletteFade.begin(51,effect.at("reveal_colors").get<std::vector<uint16_t>>(),10,8);return;
    }
    if(skillStage==SkillStage::PortraitReveal){
        if(paletteFade.active())return;
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=place.at(0);p.y=p.depth=place.at(1);p.delay=place.at(2);p.active=true;p.hidden=true;p.frame=first.at(0);p.ticks=first.at(1);}
        effectSpritesRunning=true;targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());skillStage=SkillStage::PortraitImpacts;
    }else if(skillStage==SkillStage::PortraitImpacts){
        bool sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;sounded=true;}}
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!effectSpritesRunning){targetShake.requestStop();skillStage=SkillStage::PortraitSlide;effectTicks=9;pulseCount=0;return;}
    }else if(skillStage==SkillStage::PortraitSlide){
        pulseCount+=8;foregroundWipe.fill(int(pulseCount));
        if(!--effectTicks){foreground.clear();for(unsigned i=49;i<64;++i)palette[i]=0xeee;effectTicks=1;skillStage=SkillStage::SceneRebuild;}return;
    }
    if(skillStage==SkillStage::SceneDarken){
        if(paletteFade.active())return;
        paintForeground(effect.at("curtain"),37,1,22,16,0x8000);effectTicks=0;skillStage=SkillStage::SceneReveal;return;
    }
    if(skillStage==SkillStage::SceneReveal){
        foregroundWipe[8+effectTicks]=foregroundWipe[8+127-effectTicks]=256;effectTicks+=2;
        if(effectTicks==128){effectTicks=16;skillStage=SkillStage::SceneWait;}return;
    }
    if(skillStage==SkillStage::SceneWait){
        if(--effectTicks)return;
        for(unsigned i=0;i<16;++i)effectRestoreColors[i]=effectBasePalette[16+i];
        effectScenePalette=palette;if(effectSummonPrepared)for(unsigned i=0;i<16;++i)effectScenePalette[48+i]=preparedEffectPalette[i];
        skillStage=SkillStage::SceneBrighten;paletteFade.begin(16,effect.at("bright_colors").get<std::vector<uint16_t>>(),6,8);return;
    }
    if(skillStage==SkillStage::SceneBrighten){
        if(paletteFade.active())return;
        foreground.clear();foregroundWipe={};windowFlash.begin();
        targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<11;++i){auto& p=particles[i];p.x=effect.at("placements").at(i).at(0);p.y=p.depth=effect.at("placements").at(i).at(1);p.delay=24+i*10;p.active=true;p.hidden=true;p.frame=first.at(0);p.ticks=first.at(1);}
        effectSpritesRunning=true;effectTicks=20;pulseCount=0;pulseOn=false;skillStage=SkillStage::SceneFrames;
        paletteFade.begin(16,std::vector<uint16_t>(effectScenePalette.begin()+16,effectScenePalette.end()),3,8);
    }else if(skillStage==SkillStage::SceneFrames){
        for(unsigned i=0;i<11;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}}
        if(!pulseOn&&!paletteFade.active()){
            for(unsigned i=0;i<15;++i)effectRestoreColors[i]=palette[17+i];
            palettePulse.begin(17,std::vector<uint16_t>(15,0xeee),1,6,6);pulseOn=true;
        }
        if(!--effectTicks){effectTicks=24;
            if(pulseCount==5){foreground.clear();targetShake.requestStop();windowFlash.requestStop();palettePulse.requestStop();skillStage=SkillStage::SceneFinish;}
            else paintForeground(effect.at("scenes").at(pulseCount++),1,2,30,15,0x8000);
        }
    }else if(skillStage==SkillStage::SceneFinish&&!effectSpritesRunning&&!palettePulse.active()){
        if(!effectAnchorX){for(unsigned i=49;i<64;++i)palette[i]=0xeee;effectTicks=1;skillStage=SkillStage::SceneRebuild;return;}
        skillStage=SkillStage::SceneRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,effect.value("restore_cycles",3));return;
    }
    if(skillStage==SkillStage::SceneRebuild){
        if(effectTicks==1){for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}effectTicks=2;return;}
        if(effectTicks==2){auto colors=definitions.at("party_palette").get<std::vector<uint16_t>>();colors.erase(colors.begin());paletteFade.begin(49,colors,3,7);effectTicks=3;return;}
        if(effectTicks==3){if(!paletteFade.active()){effectTint={};effectTicks=4;}return;}
        if(effect.at("family")=="ice_veil"){backgroundScroll.clear();foregroundWipe={};}
        if(effect.at("family")=="sky_figure")windowFlash.requestStop();
        skillStage=SkillStage::SceneRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),effect.value("restore_delay",3),effect.value("restore_cycles",3));return;
    }
    if(skillStage==SkillStage::SceneRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::DiveDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<16;++i)palette[48+i]=palette[i];
        effectTint[effectCaster]=true;effectDepth[effectCaster]=int(setup.y[effectCaster])+offsetY[effectCaster]+bounds(setup,effectCaster)[3];
        auto dark=effect.at("black_background").get<std::vector<uint16_t>>();dark.resize(14);paletteFade.begin(50,dark,3,8);skillStage=SkillStage::DiveTint;return;
    }
    if(skillStage==SkillStage::DiveTint){if(paletteFade.active())return;skillStage=SkillStage::DiveRise;}
    if(skillStage==SkillStage::DiveRise){
        offsetY[effectCaster]-=16;if(int(setup.y[effectCaster])+offsetY[effectCaster]>88)return;
        auto& p=particles[0];p.x=p.originX;p.y=128;p.depth=p.originY;p.library=characterLibraries.at(effectCasterId);p.frame=characterBanks.at(p.library).document().at("effect_frames").at("dive").at(0);
        // The source shares its retained restore colors with earlier effects.
        for(unsigned i=0;i<14;++i)palette[50+i]=effectRestoreColors[i];
        skillStage=SkillStage::DiveFall;return;
    }
    if(skillStage==SkillStage::DiveFall){
        auto& p=particles[0];p.y+=12;if(p.y<p.depth)return;p.y=p.depth;++p.frame;
        unsigned target=effectTargets.front();auto& clone=particles[1];clone.x=int(setup.x[target])+offsetX[target]+recoil[target];clone.y=int(setup.y[target])+offsetY[target];clone.depth=clone.y+bounds(setup,target)[3];clone.frame=frameIds[target];clone.library=frameLibraries[target];clone.recolor=true;clone.period=8;clone.countdown=16;
        for(unsigned i=50;i<64;++i)palette[i]=6;
        targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),uint8_t(2));skillStage=SkillStage::DiveKnock;soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
    }
    if(skillStage==SkillStage::DiveKnock){
        unsigned target=effectTargets.front();auto& clone=particles[1];
        if(clone.period){--clone.period;clone.x+=8;offsetX[target]-=8;return;}
        clone.x-=4;offsetX[target]+=4;if(--clone.countdown)return;
        particles[0].line.begin(effectAnchorX-16,int(setup.y[effectCaster])+effectAnchorY+40,8,false);effectLinesRunning=true;skillStage=SkillStage::DiveReturn;return;
    }
    if(skillStage==SkillStage::DiveReturn){
        if(effectLinesRunning)return;
        particles[0].frame=particles[1].frame=0;offsetY[effectCaster]=effectAnchorY;effectTint={};effectDepth={};
        skillStage=SkillStage::DiveRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
    }
    if(skillStage==SkillStage::DiveRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::SnowDarken||skillStage==SkillStage::SnowImpacts){
        if(!effectTicks){
            for(unsigned i=0;i<30;++i){const auto& place=effect.at("snowflakes").at(i);auto& p=particles[i];p.x=p.originX=place.at(0);p.y=p.originY=place.at(1);p.period=place.at(2);p.countdown=place.at(3);p.frame=256+place.at(4).get<unsigned>();p.delay=place.at(5);p.depth=352;p.hidden=true;}effectTicks=1;
        }else for(unsigned i=0;i<30;++i){auto& p=particles[i];if(p.delay){if(--p.delay)continue;p.hidden=false;}
            unsigned delta=p.period+p.motion;p.motion=delta&15;p.x=uint16_t(p.x+(delta>>4));
            if(p.x<384){p.y=uint16_t(p.y+p.countdown);if(p.y<272)continue;}
            p.delay=(raster&15)+1;p.hidden=true;const auto& offset=effect.at("reset_offsets").at(p.delay);p.x=uint16_t(p.originX+offset.at(0).get<int>());p.y=uint16_t(p.originY+offset.at(1).get<int>());
        }
    }
    if(skillStage==SkillStage::SnowDarken){
        if(paletteFade.active())return;
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<10;++i){auto& p=particles[30+i];p.x=effectAnchorX+effect.at("placements").at(i).at(0).get<int>();p.y=p.depth=effect.at("placements").at(i).at(1);p.delay=1+i*12;p.hidden=true;p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        skillStage=SkillStage::SnowImpacts;effectSpritesRunning=true;
    }else if(skillStage==SkillStage::SnowImpacts&&!effectSpritesRunning){
        for(unsigned i=0;i<30;++i)particles[i]={};
        for(unsigned i=0;i<15;++i)palette[33+i]=effectBasePalette[33+i];
        effectTint={};paletteFlash.clear();
        skillStage=SkillStage::SnowRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,3);return;
    }
    if(skillStage==SkillStage::SnowRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::WindDarken){
        if(paletteFade.active())return;
        const auto& first=effect.at("animation").at("frames").at(0);for(unsigned i=0;i<20;++i){auto& p=particles[i];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        for(unsigned i=20;i<effectTicks;++i)particles[i].frame=0x109;
        skillStage=SkillStage::WindTravel;
    }else if(skillStage==SkillStage::WindTravel||skillStage==SkillStage::WindHold){
        for(unsigned i=0;i<20;++i){auto& p=particles[i];if(p.delay)continue;p.x+=effectAnchorX*int(p.period);if(effectAnchorX>0?p.x>=392:p.x<=120)p.x=effectAnchorX>0?120:392;}
        if(skillStage==SkillStage::WindTravel){
            bool any=false,sounded=false;for(unsigned i=20;i<effectTicks;++i){auto& p=particles[i];if(!p.frame)continue;any=true;
                if(p.period){if(--p.period)continue;p.hidden=false;sounded=true;}
                p.x+=effectAnchorX*12;if(!--p.countdown)p.frame=0;
            }
            if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
            if(!any){skillStage=SkillStage::WindHold;pulseCount=8;}
        }else if(!--pulseCount){
            particles={};skillStage=SkillStage::WindRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
        }
    }
    if(skillStage==SkillStage::WindRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::OrbsDarken){
        if(paletteFade.active())return;
        effectRestoreColors[0]=uint16_t(effectAnchorX);effectRestoreColors[1]=uint16_t(effectAnchorY);effectRestoreColors[2]=uint16_t(effectTicks);
        for(unsigned i=0;i<7;++i)particles[i].frame=0x1d0;
        skillStage=SkillStage::OrbsMotion;return;
    }
    if(skillStage==SkillStage::OrbsMotion){
        bool any=false,landed=false;
        for(unsigned i=0;i<7;++i){auto& p=particles[i];if(!p.frame)continue;any=true;
            if(p.motion<2&&p.delay){if(--p.delay)continue;p.hidden=false;}
            if(p.motion==0){p.y-=4;if(!--p.countdown){p.motion=1;p.countdown=5;p.period=3;}continue;}
            if(p.motion==1){
                p.y+=p.originX?-1:1;if(--p.countdown)continue;p.countdown=5;p.originX=!p.originX;if(--p.period)continue;
                const auto& offset=effect.at("targets").at(6-i);p.line.begin(effectAnchorX+offset.at(0).get<int>(),effectAnchorY+offset.at(1).get<int>(),8,true);p.depth=int(effectTicks);p.motion=2;
                const auto& first=effect.at("animation").at("frames").at(0);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);effectSpritesRunning=true;continue;
            }
            if(p.motion==2&&!p.line.active()){
                p.motion=3;p.active=true;p.index=0;p.stopped=false;const auto& first=effect.at("impact_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);landed=true;effectSpritesRunning=true;
                if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),uint8_t(1));
            }
        }
        if(landed)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any)skillStage=SkillStage::OrbsFinish;
    }else if(skillStage==SkillStage::OrbsFinish&&!effectSpritesRunning){
        skillStage=SkillStage::OrbsRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
    }
    if(skillStage==SkillStage::OrbsRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::FlareDarken){
        if(paletteFade.active())return;
        if(effectTicks){--effectTicks;return;}
        effectCasterHidden=true;skillStage=SkillStage::FlareWindup;
        const auto& hero=definitions.at("party").at(std::to_string(effectCasterId));
        auto& p=particles[0];const auto& first=hero.at("flare").at("frames").at(0);p.library=frameLibraries.at(effectCaster);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);effectSpritesRunning=true;
        soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }else if(skillStage==SkillStage::FlareWindup&&!effectSpritesRunning){
        skillStage=SkillStage::FlareImpact;const auto& first=effect.at("animation").at("frames").at(0);int depth=particles[1].depth;
        for(unsigned i=0;i<5;++i){auto& p=particles[i+1];p.x=effectAnchorX+effect.at("placements").at(i).at(0).get<int>();p.y=effectAnchorY+effect.at("placements").at(i).at(1).get<int>();p.depth=depth;p.delay=1+i*4;p.hidden=true;p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        effectSpritesRunning=true;
    }else if(skillStage==SkillStage::FlareImpact&&!effectSpritesRunning){
        particles[0].frame=0;effectCasterHidden=false;skillStage=SkillStage::FlareRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,1);return;
    }
    if(skillStage==SkillStage::FlareRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::ShowerDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ShowerRise;const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<20;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];p.x=effectAnchorX+place.at(0).get<int>();p.y=p.depth=effectAnchorY;p.originX=place.at(1);p.delay=place.at(2);p.period=p.countdown=place.at(3);p.active=true;p.hidden=true;p.frame=first.at(0);p.ticks=first.at(1);}
    }else if(skillStage==SkillStage::ShowerRise){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.hidden)continue;
            if(!p.originY){p.originY=1;sounded=true;}
            const auto& move=effect.at("motion").at(p.motion++);int dx=move.at(0).get<int>(),dy=int(int8_t(uint8_t(move.at(1).get<int>()*2)));
            if(!--p.countdown){p.countdown=p.period;p.x+=p.originX?-dx:dx;}p.y+=dy;if(p.y<=80){p.frame=0;p.active=false;}
        }
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any){
            particles={};for(unsigned i=0;i<20;++i){auto& p=particles[i];p.x=effect.at("impacts").at(i).at(0);p.depth=p.originY=effect.at("impacts").at(i).at(1);p.y=128;p.frame=0x18a;p.delay=1+i*6;p.hidden=true;}
            skillStage=SkillStage::ShowerFall;targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());return;
        }
    }else if(skillStage==SkillStage::ShowerFall){
        bool any=false,landed=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.motion)continue;
            if(p.delay&&--p.delay)continue;
            p.hidden=false;p.y+=8;if(p.y<p.originY)continue;
            p.y=p.originY;p.motion=1;p.active=true;const auto& first=effect.at("impact_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);landed=true;effectSpritesRunning=true;
        }
        if(landed)soundRequests.push_back(effect.at("impact_sound").get<uint16_t>());
        if(!any)skillStage=SkillStage::ShowerFinish;
    }else if(skillStage==SkillStage::ShowerFinish&&!effectSpritesRunning){
        targetShake.requestStop();skillStage=SkillStage::ShowerRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
    }
    if(skillStage==SkillStage::ShowerRestore){if(!paletteFade.active()&&!targetShake.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::RiderDarken){
        if(paletteFade.active())return;
        particles[0].frame=0x17d;skillStage=SkillStage::RiderBrighten;paletteFade.begin(51,effect.at("bright_colors").get<std::vector<uint16_t>>(),9,8);return;
    }
    if(skillStage==SkillStage::RiderBrighten){if(paletteFade.active())return;skillStage=SkillStage::RiderExit;}
    if(skillStage==SkillStage::RiderExit){
        auto& p=particles[0];if(p.period){--p.period;++p.x;return;}
        p.x-=16;if(p.x>=0)return;p.x=0;++p.frame;p.y=p.depth=int(effectTicks);skillStage=SkillStage::RiderSweep;return;
    }
    if(skillStage==SkillStage::RiderSweep){
        auto& rider=particles[0];rider.x+=16;
        if(rider.x+144>=effectAnchorX){
            if(!rider.motion){
                rider.motion=1;const auto& first=effect.at("animation").at("frames").at(0);
                for(unsigned i=0;i<6;++i){auto& p=particles[i+1];p.x=effectAnchorX+effect.at("placements").at(i).at(0).get<int>();p.y=effectAnchorY+effect.at("placements").at(i).at(1).get<int>();p.depth=int(effectTicks);p.delay=1+i*6;p.hidden=true;p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
                effectSpritesRunning=true;
            }
            if(rider.x>=368){rider.frame=0;skillStage=SkillStage::RiderImpacts;}
        }
    }else if(skillStage==SkillStage::RiderImpacts){
        bool sounded=false;for(unsigned i=1;i<=6;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;sounded=true;}}
        if(sounded)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!effectSpritesRunning){skillStage=SkillStage::RiderRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,4);return;}
    }
    if(skillStage==SkillStage::RiderRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::FrostDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<15;++i){effectRestoreColors[i]=palette[49+i];palette[49+i]=effectBasePalette[33+i];}
        effectTint[effectTargets.front()]=true;pulseCount=7;pulseOn=false;skillStage=SkillStage::FrostPulse;return;
    }
    if(skillStage==SkillStage::FrostPulse){
        if(paletteFade.active())return;
        if(!--pulseCount){
            palette[49]=palette[50]=0;for(unsigned i=0;i<13;++i)palette[51+i]=effect.at("palette").at(i);
            effectTint={};auto& p=particles[0];p.x=effectAnchorX;p.y=effectAnchorY;p.depth=int(effectTicks);p.frame=effect.at("frame");p.period=32;p.countdown=16;
            soundRequests.push_back(effect.at("sound").get<uint16_t>());skillStage=SkillStage::FrostHold;
        }else {pulseOn=!pulseOn;paletteFade.begin(50,pulseOn?effect.at("pulse_colors").get<std::vector<uint16_t>>():std::vector<uint16_t>(effectBasePalette.begin()+34,effectBasePalette.begin()+48),2,7);}return;
    }
    if(skillStage==SkillStage::FrostHold){
        auto& p=particles[0];if(p.period&&--p.period)return;
        if(!--p.countdown){p.frame=0;skillStage=SkillStage::FrostRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);}else p.hidden=!p.hidden;return;
    }
    if(skillStage==SkillStage::FrostRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::DrainDarken){
        if(paletteFade.active())return;
        effectTint[effectCaster]=effectTint[effectTargets.front()]=true;
        paletteFlash.begin(effect.at("flash_colors").get<std::vector<uint16_t>>(),true);
        effectTicks=16;skillStage=SkillStage::DrainWait;return;
    }
    if(skillStage==SkillStage::DrainWait){
        if(--effectTicks)return;
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<3;++i){auto& p=particles[i*5];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        skillStage=SkillStage::DrainStreams;
    }else if(skillStage==SkillStage::DrainStreams){
        unsigned finished=0;
        for(unsigned i=0;i<3;++i){auto& p=particles[i*5];if(p.delay)continue;
            if(!p.motion){p.motion=1;p.line.begin(effectAnchorX,effectAnchorY,6,false);soundRequests.push_back(effect.at("sound").get<uint16_t>());}
            else if(!p.line.active())++finished;
            else {
                for(unsigned tail=4;tail>0;--tail){particles[i*5+tail]=particles[i*5+tail-1];particles[i*5+tail].line.clear();}
                const auto& first=effect.at("animation").at("frames").at(0);p.active=true;p.index=0;p.stopped=false;p.blink=false;p.frame=first.at(0);p.ticks=first.at(1);effectSpritesRunning=true;
            }
        }
        if(finished==3)skillStage=SkillStage::DrainFinish;
    }else if(skillStage==SkillStage::DrainFinish){
        if(!effectSpritesRunning){effectTicks=8;skillStage=SkillStage::DrainHold;return;} 
    }
    if(skillStage==SkillStage::DrainHold){
        if(--effectTicks)return;
        effectTint={};paletteFlash.clear();skillStage=SkillStage::DrainRestore;
        paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;
    }
    if(skillStage==SkillStage::DrainRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::InspectDarken){if(!paletteFade.active())skillStage=SkillStage::InspectClones;return;}
    if(skillStage==SkillStage::InspectClones){
        bool any=false;for(auto& p:particles){if(!p.frame)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;soundRequests.push_back(effect.at("sound").get<uint16_t>());}
            if(!--p.countdown)p.frame=0;
        }
        if(!any)skillStage=SkillStage::InspectInfo;
        return;
    }
    if(skillStage==SkillStage::InspectInfo){inspectPanel(setup,effect);effectTicks=96;skillStage=SkillStage::InspectWait;return;}
    if(skillStage==SkillStage::InspectWait){if(!--effectTicks){foreground.clear();skillStage=SkillStage::InspectRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,4);}return;}
    if(skillStage==SkillStage::InspectRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(effect.at("family")=="poison_mist")foregroundScroll.step();
    if(skillStage==SkillStage::PoisonDarken){
        if(paletteFade.active())return;
        foreground.assign(64*32,0);const auto& tiles=effect.at("overlay_tiles");
        for(unsigned y=0;y<12;++y)for(unsigned x=0;x<32;++x)foreground[(y+6)*64+x]=uint16_t(0x6400|tiles.at(y*4+x%4).get<unsigned>());
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<effectTicks;++i){auto& p=particles[i];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        skillStage=SkillStage::PoisonParticles;paletteFade.begin(51,effect.at("palette").get<std::vector<uint16_t>>(),6,8);
    }else if(skillStage==SkillStage::PoisonParticles){
        for(auto& p:particles)if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}
        if(!paletteFade.active()&&!effectSpritesRunning){auto colors=effect.at("black_background").get<std::vector<uint16_t>>();colors.resize(13);skillStage=SkillStage::PoisonFadeSprites;paletteFade.begin(51,colors,3,8);return;}
    }
    if(skillStage==SkillStage::PoisonFadeSprites){
        if(!paletteFade.active()){foreground.clear();foregroundScroll.clear();foregroundWipe={};foregroundVertical=0;backgroundColumns={};columnScrollActive=false;skyTrailsClosing=false;windowFlash.clear();lineReveal.clear();skillStage=SkillStage::PoisonRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,8);}return;
    }
    if(skillStage==SkillStage::PoisonRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::QuakeDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::QuakeShake;
        targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),effect.at("cycles").get<uint8_t>());
        soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
    }
    if(skillStage==SkillStage::QuakeShake){
        if(!targetShake.active()){skillStage=SkillStage::QuakeRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);}return;
    }
    if(skillStage==SkillStage::QuakeRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::SparksStart){
        skillStage=SkillStage::SparksFall;
        if(effect.at("sound").get<unsigned>())soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(effect.at("group").get<bool>())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
        return;
    }
    if(skillStage==SkillStage::SparksFall){
        bool any=false,landed=false;
        for(auto& p:particles){
            if(!p.frame)continue;
            any=true;
            if(!p.motion){
                if(p.delay&&--p.delay)continue;
                p.hidden=false;p.y+=int(p.period);if(p.y<p.originY)continue;
                p.y=p.originY;p.motion=1;p.active=true;p.index=0;p.stopped=false;
                const auto& first=effect.at("animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);landed=true;
            }else if(p.frame>=217)p.y-=3;
        }
        if(landed)soundRequests.push_back(effect.at("impact_sound").get<uint16_t>());
        if(!any){const bool group=effect.at("group");if(group)targetShake.requestStop();skillStage=SkillStage::SparksRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),group?5:4,group?3:2);return;}
    }
    if(skillStage==SkillStage::SparksRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::TempestDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::TempestAnimation;const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<effectTicks;++i){auto& p=particles[i];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
        for(unsigned i=0;i<15;++i)effectRestoreColors[i]=palette[17+i];
        palettePulse.begin(17,effect.at("pulse_colors").get<std::vector<uint16_t>>(),2,4,3);
        if(effect.at("start_sound").get<unsigned>())soundRequests.push_back(effect.at("start_sound").get<uint16_t>());
    }else if(skillStage==SkillStage::TempestAnimation){
        for(auto& p:particles)if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}
        if(!effectSpritesRunning){targetShake.requestStop();palettePulse.requestStop();skillStage=SkillStage::TempestWait;return;}
    }
    if(skillStage==SkillStage::TempestWait){
        if(!palettePulse.active()){skillStage=SkillStage::TempestRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),5,3);}return;
    }
    if(skillStage==SkillStage::TempestRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::ChargedDarken){
        if(paletteFade.active())return;
        effectCasterHidden=true;skillStage=SkillStage::ChargedWindup;
        const auto& hero=definitions.at("party").at(std::to_string(effectCasterId));
        auto& p=particles[0];const auto& first=hero.at("charged").at("frames").at(0);p.library=frameLibraries.at(effectCaster);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);
    }else if(skillStage==SkillStage::ChargedWindup&&!effectSpritesRunning){
        if(effect.at("family")=="charged_group"){
            skillStage=SkillStage::ChargedGroupTravel;auto b=bounds(setup,effectCaster);auto& hero=particles[0];
            int cx=hero.x+b[2]/2,cy=hero.y+b[3]/2,depth=hero.y+((b[3]+2)&255);
            for(unsigned i=0;i<effectTargets.size();++i){unsigned target=effectTargets[i];auto targetBox=bounds(setup,target);auto& p=particles[i+1];p={};p.x=cx;p.y=p.depth=depth;
                p.originX=int(setup.x[target])+offsetX[target]+recoil[target]+targetBox[2]/2;p.originY=int(setup.y[target])+offsetY[target]+((targetBox[3]+2)&255);
                const auto& first=effect.at("animation").at("frames").at(0);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);p.line.begin(p.originX,p.originY,4,false);
            }
            for(unsigned i=0;i<5;++i){auto& p=particles[i+5];p={};p.x=cx+effect.at("placements").at(i).at(0).get<int>();p.y=cy+effect.at("placements").at(i).at(1).get<int>();p.depth=depth;p.delay=1+i*5;p.hidden=true;p.active=true;
                const auto& first=effect.at("aura_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);}
            effectLinesRunning=effectSpritesRunning=true;
        }else {
        skillStage=SkillStage::ChargedTravel;auto& p=particles[1];p.active=true;p.stopped=false;p.index=0;const auto& first=effect.at("animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);
        p.line.begin(p.originX,p.originY,4,effect.at("fixed_depth"));effectLinesRunning=effectSpritesRunning=true;
        }
    }else if(skillStage==SkillStage::ChargedTravel&&!effectLinesRunning){
        skillStage=SkillStage::ChargedImpact;effectSpritesRunning=true;
        const auto& first=effect.at("impact_animation").at("frames").at(0);
        if(effect.at("fixed_depth").get<bool>()){
            const int x=particles[1].originX,y=particles[1].originY,depth=particles[1].depth;
            for(unsigned i=0;i<5;++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i+1];p={};p.x=x+place.at(1).get<int>();p.y=y+place.at(2).get<int>();p.depth=depth;p.delay=place.at(0);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        }else {auto& p=particles[1];p.index=0;p.stopped=false;p.active=true;p.frame=first.at(0);p.ticks=first.at(1);soundRequests.push_back(effect.at("sound").get<uint16_t>());}
    }else if(skillStage==SkillStage::ChargedImpact){
        if(effect.at("fixed_depth").get<bool>())for(unsigned i=1;i<=5;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}}
        if(!effectSpritesRunning){effectCasterHidden=false;particles[0].frame=0;skillStage=SkillStage::ChargedRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),1,2);return;}
    }
    if(skillStage==SkillStage::ChargedGroupTravel){
        bool waiting=false,landed=false;
        for(unsigned i=0;i<effectTargets.size();++i){auto& p=particles[i+1];if(p.motion)continue;waiting=true;if(p.line.active())continue;
            p.motion=1;p.active=true;p.stopped=false;p.index=0;p.blink=false;const auto& first=effect.at("impact_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);landed=true;effectSpritesRunning=true;
        }
        if(landed)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!waiting)skillStage=SkillStage::ChargedGroupWait;
    }else if(skillStage==SkillStage::ChargedGroupWait&&!effectSpritesRunning){
        effectCasterHidden=false;particles[0].frame=0;skillStage=SkillStage::ChargedRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),1,3);return;
    }
    if(skillStage==SkillStage::ChargedRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::VolleyDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::VolleyAnimation;
        for(unsigned i=0;i<effectTicks;++i){auto& p=particles[i];const auto& first=effect.at("animations").at(i&1).at("frames").at(0);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
    }else if(skillStage==SkillStage::VolleyAnimation){
        bool any=false,landed=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;if(p.active)continue;
            if(p.motion==0){p.motion=1;p.frame=p.frame==0x10b?0x10f:0x111;p.line.begin(p.originX,p.originY,7,true);effectLinesRunning=true;continue;}
            if(p.motion==1){if(p.line.active())continue;p.motion=2;++p.frame;landed=true;
                if(!targetShake.active())targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>(),uint8_t(1));
                p.period=24;p.countdown=16;continue;}
            if(p.period){--p.period;continue;}if(!--p.countdown)p.frame=0;else p.hidden=!p.hidden;
        }
        if(landed)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any){skillStage=SkillStage::VolleyRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;}
    }
    if(skillStage==SkillStage::VolleyRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::UtilityDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::UtilityOrbit;bool down=effect.at("mode").get<unsigned>()==0;
        auto& center=particles[0];center.active=true;center.x=effectAnchorX;center.y=effectAnchorY;
        const auto& first=effect.at("animation").at("frames").at(0);center.frame=first.at(0);center.ticks=first.at(1);
        auto& carrier=particles[1];carrier.active=true;carrier.x=effectAnchorX;carrier.y=down?116:effectAnchorY;carrier.originY=down?effectAnchorY:116;
        carrier.frame=effect.at("carrier_animation").at("frames").at(0).at(0);carrier.ticks=effect.at("carrier_animation").at("frames").at(0).at(1);carrier.countdown=10;
        for(unsigned i=0;i<2;++i){auto& p=particles[i+2];p.frame=effect.at("orbit_frames").at(i);p.x=effectAnchorX+(i?-20:20);p.y=carrier.y;p.angle=uint16_t(i?180:0);}
    }else if(skillStage==SkillStage::UtilityOrbit){
        auto& carrier=particles[1];bool up=effect.at("mode").get<unsigned>()!=0;
        carrier.countdown=(carrier.countdown-1)&255;
        if(!carrier.countdown){carrier.countdown=2;carrier.y+=up?-1:1;
            if(up?carrier.originY>=carrier.y:carrier.originY<carrier.y){
                particles={};for(unsigned i=0;i<15;++i)palette[49+i]=palette[33+i];effectTint[effectTargets.front()]=true;pulseCount=7;pulseOn=false;
                skillStage=SkillStage::UtilityPulse;soundRequests.push_back(effect.at("sound").get<uint16_t>());return;
            }}
        for(unsigned i=0;i<2;++i){auto& p=particles[i+2];int angle=int(p.angle)+(i?-8:8);if(angle<0)angle+=360;else if(angle>=360)angle-=360;p.angle=uint16_t(angle);
            auto xy=originalEffectOrbit(orbitSine,p.angle,20);p.x=carrier.x+int(int16_t(xy[0]));p.y=carrier.y+int(int16_t(xy[1]));}
    }
    if(skillStage==SkillStage::UtilityPulse){
        if(paletteFade.active())return;
        if(!--pulseCount){effectTint={};skillStage=SkillStage::UtilityRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),2,2);}
        else {pulseOn=!pulseOn;paletteFade.begin(50,pulseOn?effect.at("pulse_colors").get<std::vector<uint16_t>>():std::vector<uint16_t>(effectBasePalette.begin()+34,effectBasePalette.begin()+48),2,7);}return;
    }
    if(skillStage==SkillStage::UtilityRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::MeteorDarken||skillStage==SkillStage::FallDarken||skillStage==SkillStage::SmokeDarken){
        if(paletteFade.active())return;
        bool falling=skillStage==SkillStage::FallDarken,smoke=skillStage==SkillStage::SmokeDarken;skillStage=falling?SkillStage::FallAnimation:smoke?SkillStage::SmokeAnimation:SkillStage::MeteorAnimation;
        const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<effectTicks;++i){auto& p=particles[i];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        if(!smoke)targetShake.begin(definitions.at("presentation").at("target_shake").get<std::vector<std::array<int,2>>>());
    }else if(skillStage==SkillStage::MeteorAnimation||skillStage==SkillStage::SmokeAnimation){
        for(auto& p:particles)if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}
        if(!effectSpritesRunning){bool smoke=skillStage==SkillStage::SmokeAnimation;if(!smoke)targetShake.requestStop();skillStage=smoke?SkillStage::SmokeRestore:SkillStage::MeteorRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,smoke?3:1);return;}
    }else if(skillStage==SkillStage::FallAnimation){
        bool any=false,landed=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;if(p.motion||p.delay)continue;
            p.y+=6;if(p.originY>p.y)continue;
            p.y=p.originY;p.motion=1;p.index=0;p.stopped=false;p.active=true;const auto& first=effect.at("impact_animation").at("frames").at(0);p.frame=first.at(0);p.ticks=first.at(1);landed=true;
        }
        if(landed)soundRequests.push_back(effect.at("sound").get<uint16_t>());
        if(!any){targetShake.requestStop();skillStage=SkillStage::FallRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;}
    }
    if(skillStage==SkillStage::MeteorRestore||skillStage==SkillStage::FallRestore||skillStage==SkillStage::SmokeRestore){if(!paletteFade.active()&&(skillStage!=SkillStage::FallRestore||!targetShake.active()))skillEffectRunning=false;return;}
    if(skillStage==SkillStage::GustDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::GustMotion;paletteFlash.begin(effect.at("flash_colors").get<std::vector<uint16_t>>(),true);
        for(unsigned i=0;i<effect.at("placements").size();++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i];
            p.frame=effect.at("frame");p.x=effectAnchorX;p.y=p.depth=place.at(1);p.delay=place.at(0);p.motion=16;p.countdown=5;}
        return;
    }
    if(skillStage==SkillStage::GustMotion){
        bool any=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;
            if(p.delay){if(--p.delay)continue;soundRequests.push_back(effect.at("sound").get<uint16_t>());}
            if(p.motion){--p.motion;p.x+=effectAnchorX==112?8:-8;}
            else if(!--p.countdown)p.frame=0;else p.x+=effectAnchorX==112?32:-32;
        }
        if(!any){paletteFlash.clear();skillStage=SkillStage::GustRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);}return;
    }
    if(skillStage==SkillStage::GustRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::BurstDarken){
        if(effect.at("family")!="rising_flare"&&paletteFade.active())return;
        skillStage=SkillStage::BurstAnimation;
        for(unsigned i=0;i<effectTicks;++i){auto& p=particles[i];const auto& clip=effect.contains("animations")?effect.at("animations").at(i&1):effect.at("animation");const auto& first=clip.at("frames").at(0);p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        if(!effect.contains("delayed_sound_limit"))soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }else if(skillStage==SkillStage::BurstAnimation){
        for(unsigned i=0;i<effect.value("delayed_sound_limit",0u);++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;soundRequests.push_back(effect.at("sound").get<uint16_t>());}}
        bool finished=!effectSpritesRunning;
        if(effect.value("drift_when_blink",false)){
            finished=true;for(auto& p:particles)if(p.frame){finished=false;if(p.blink)--p.y;}
        }
        if(finished){skillStage=SkillStage::BurstRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,effect.value("restore_cycles",uint8_t(2)));return;}
    }
    if(skillStage==SkillStage::BurstRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    bool newImpact=false;
    if(skillStage==SkillStage::ImpactDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ImpactMotion;effectTicks=0;newImpact=true;const auto& first=effect.at("animation").at("frames").at(0);
        for(unsigned i=0;i<effectTargets.size();++i){auto& p=particles[i];p.active=true;p.frame=first.at(0);p.ticks=first.at(1);}
        soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }
    if(skillStage==SkillStage::ImpactMotion&&!newImpact){
        if(effectSpritesRunning){const auto& path=effect.at("motion_xy");const auto& delta=path.at(effectTicks++%path.size());
            for(unsigned i=0;i<effectTargets.size();++i){particles[i].x+=delta.at(0).get<int>();particles[i].y+=delta.at(1).get<int>();}}
        else {skillStage=SkillStage::ImpactRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),5,2);return;}
    }
    if(skillStage==SkillStage::ImpactRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    bool newOrbit=false;
    if(skillStage==SkillStage::ItemDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ItemOrbit;newOrbit=true;
        auto& center=particles[0];center.frame=effect.at("frame");center.x=effectAnchorX;center.y=center.depth=effectAnchorY;
        const auto& frames=effect.at("animation").at("frames");
        for(unsigned i=0;i<effect.at("placements").size();++i){const auto& place=effect.at("placements").at(i);auto& p=particles[i+1];
            p.active=true;p.delay=place.at(3);p.hidden=true;p.x=p.originX=effectAnchorX+place.at(0).get<int>();p.y=p.originY=effectAnchorY+place.at(1).get<int>();p.depth=effectAnchorY+place.at(2).get<int>();
            p.frame=frames.at(0).at(0);p.ticks=frames.at(0).at(1);}
        paletteCycle.begin(52,7,1);soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }
    if(skillStage==SkillStage::ItemOrbit&&!newOrbit){
        bool any=false;for(unsigned i=1;i<=7;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.delay)continue;
            auto xy=originalEffectOrbit(orbitSine,p.angle,8);p.x=p.originX+int(int16_t(xy[0]));p.y=p.originY+int(int16_t(xy[1]));p.angle=uint16_t(p.angle+30);}
        if(!any){particles[0].frame=0;paletteCycle.clear();skillStage=SkillStage::ItemRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,2);return;}
    }
    if(skillStage==SkillStage::ItemRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::GroupFade){
        if(!paletteFade.active()){
            for(auto& particle:particles)particle.recolor=false;
            for(auto slot:effectTargets)effectTint[slot]=true;
            paletteFlash.begin(effect.at("flash_colors").get<std::vector<uint16_t>>());soundRequests.push_back(effect.at("sound").get<uint16_t>());skillStage=SkillStage::GroupFlash;
        }
        return;
    }
    if(skillStage==SkillStage::GroupFlash){
        if(!paletteFlash.active()){for(auto& particle:particles)particle.frame=0;effectTint={};skillEffectRunning=false;}return;
    }
    if(skillStage==SkillStage::ReviveDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ReviveAnimation;auto& p=particles[0];p.active=true;p.x=effectAnchorX;p.y=p.depth=effectAnchorY;
        p.frame=effect.at("animation").at("frames").at(0).at(0);p.ticks=effect.at("animation").at("frames").at(0).at(1);
        soundRequests.push_back(effect.at("sound").get<uint16_t>());
    }else if(skillStage==SkillStage::ReviveAnimation&&!effectSpritesRunning){
        for(unsigned i=0;i<16;++i)palette[48+i]=definitions.at("party_palette").at(i);
        effectTint[effectTargets.front()]=true;pulseCount=9;pulseOn=false;skillStage=SkillStage::RevivePulse;return;
    }
    if(skillStage==SkillStage::RevivePulse){
        if(paletteFade.active())return;
        if(!--pulseCount){skillStage=SkillStage::ReviveRestore;paletteFade.begin(17,std::vector<uint16_t>(effectBasePalette.begin()+17,effectBasePalette.begin()+32),3,4);}
        else {pulseOn=!pulseOn;paletteFade.begin(49,{effect.at("pulse_colors").at(pulseOn?0:1).get<uint16_t>()},1,6);}return;
    }
    if(skillStage==SkillStage::ReviveRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    const bool healing=effect.at("family")=="healing_motes";
    const bool motionFrame=healing?(effectTicks++%2)==0:false;
    // The callback observes the previous frame's particle controller before animation advances.
    if(skillStage==SkillStage::Particles&&!effectSpritesRunning&&(!healing||motionFrame)){skillEffectRunning=false;return;}
    if(healing&&motionFrame){
        const auto& path=effect.at("motion_y");
        for(unsigned i=0;i<particles.size();++i){auto& particle=particles[i];if(!particle.active||particle.delay)continue;
            if(particle.motion<17&&!--particle.countdown){particle.countdown=particle.period;particle.x+=(i&1)?1:-1;}
            const unsigned dy=path.at(particle.motion);
            if(dy){particle.y+=int(dy);++particle.motion;}else {particle.active=false;particle.frame=0;}
        }
    }
    bool active=false;
    for(unsigned particleIndex=0;particleIndex<particles.size();++particleIndex){auto& particle=particles[particleIndex];
        if(!particle.active)continue;
        active=true;
        if(particle.delay){if(--particle.delay)continue;particle.hidden=false;}
        if(particle.blink)particle.hidden=!particle.hidden;
        const bool chargedGroup=skillStage==SkillStage::ChargedGroupTravel||skillStage==SkillStage::ChargedGroupWait;
        const auto& clip=effect.at("family")=="row_storm"?effect.at("animations").at(particle.angle):(effect.at("family")=="ice_veil"&&particleIndex>=20)?effect.at("splash_animation"):skillStage==SkillStage::OrbsMotion||skillStage==SkillStage::OrbsFinish?effect.at(particle.motion>=3?"impact_animation":"animation"):skillStage==SkillStage::FlareWindup?definitions.at("party").at(std::to_string(effectCasterId)).at("flare"):chargedGroup?(particleIndex>=5?effect.at("aura_animation"):particle.motion?effect.at("impact_animation"):effect.at("animation")):skillStage==SkillStage::ChargedWindup?definitions.at("party").at(std::to_string(effectCasterId)).at("charged"):skillStage==SkillStage::ChargedImpact||skillStage==SkillStage::ShowerFall||skillStage==SkillStage::ShowerFinish?effect.at("impact_animation"):skillStage==SkillStage::VolleyAnimation||(skillStage==SkillStage::BurstAnimation&&effect.contains("animations"))?effect.at("animations").at(particleIndex&1):effect.at(skillStage==SkillStage::UtilityOrbit&&particleIndex==1?"carrier_animation":skillStage==SkillStage::FallAnimation&&particle.motion?"impact_animation":"animation");
        advance(clip,particle.index,particle.ticks,particle.frame,particle.stopped);
        const int blinkFrom=clip.value("blink_from",-1);if(blinkFrom>=0&&particle.index>=unsigned(blinkFrom))particle.blink=true;
        if(particle.stopped){particle.active=false;if(clip.at("terminal")==251)particle.frame=0;}
    }
    if(!active)effectSpritesRunning=false;
}
}
