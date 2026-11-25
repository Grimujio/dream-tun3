#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <set>
namespace tt {
namespace {
uint32_t rgb(unsigned c){auto expand=[](unsigned v){return (v<<5)|(v<<2)|(v>>1);};return (expand((c>>1)&7)<<16)|(expand((c>>5)&7)<<8)|expand((c>>9)&7);}
int byteSigned(unsigned n){return int(int8_t(uint8_t(n)));}
}
OriginalBattleView::OriginalBattleView(const Content& c)
    :content(c),definitions(ResourceBundle(c).json("original_battle_art.json")),characterResources(c.characterResources()),
     overlays(definitions.at("presentation")){
    orbitSine=definitions.at("presentation").at("orbit_sine").get<std::array<uint16_t,91>>();
    if(definitions.at("schema")!=4)throw std::runtime_error("Invalid battle art schema");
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
    for(const auto& enemy:definitions.at("enemies")){
        if(!enemy.contains("sprite"))continue;
        const std::string library=enemy.at("sprite");
        if(!characterBanks.count(library))
            characterBanks.emplace(library,SpriteBank(*characterResources,library));
    }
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
    frameLibraries[slot]=unit.ally
        ?characterLibraries.at(setup.party.at(slot).id)
        :definitions.at("enemies").at(std::to_string(unit.enemyId)).value("sprite",std::string{});
    const auto& frames=animation(setup,slot).at("frames");if(frames.empty())throw std::runtime_error("Empty combat pose");
    frameIndices[slot]=signalCounts[slot]=0;stopped[slot]=false;frameIds[slot]=frames.at(0).at(0);ticks[slot]=frames.at(0).at(1);
}
void OriginalBattleView::begin(const CombatSetup& setup){
    end();
    overlays.begin();
    openingActive=false;
    motions={};
    standingTicks={};
    soundRequests.clear();
    std::fill(atlas.begin(),atlas.end(),0);palette={};frameIds={};frameLibraries={};frameIndices={};ticks={};stopped={};signalCounts={};
    bannerKind=-1;currentLoot.reset();offsetX={};offsetY={};flash={};flashWhite={};hurtTicks={};koTicks={};hurtPending={};hurtLanded={};koPending={};recoil={};effects={};modes.fill("idle");
    const auto& bg=definitions.at("backgrounds").at(setup.kind);if(bg.is_null())throw std::runtime_error("Original battle background unresolved");
    background=bg.at("map").get<std::vector<uint16_t>>();loadBank(bg.at("tiles"),0x2fb);
    loadBank(definitions.at("presentation").at("ui_tiles"),0x100);loadBank(definitions.at("presentation").at("digit_tiles"),0x7c0);
    sharedPartyPalette=sharedPartyBase;
    for(unsigned i=0;i<16;++i){palette[i]=sharedPartyBase[i];palette[16+i]=bg.at("palette").at(i);}
    for(unsigned i=0;i<10;++i)palette[32+i]=definitions.at("enemy_palette").at(i);
    for(unsigned i=0;i<setup.clock.enemyCount;++i)if(setup.loadEnemyArt[i]){
        const auto& entry=definitions.at("enemies").at(std::to_string(setup.units[i+4].enemyId));
        if(!entry.contains("sprite"))loadBank(entry.at("tiles"),entry.at("tile_base"));
        unsigned offset=entry.at("palette_offset");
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
OriginalBattleView::~OriginalBattleView()=default;

void OriginalBattleView::end() noexcept{
    overlays.end();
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
    overlays.showPopup(slot,amount,kind,effects.at(slot).active,bounds(setup,slot),palette);
}
void OriginalBattleView::castNotice(unsigned identity,bool item,bool enemy){
    const auto& names=definitions.at("presentation").at(item?"item_names":"skill_names");
    actionNotice(names.at(identity),enemy);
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
    const auto& rows=content.dialogueGlyphRows(glyph?glyph:0x13000);
    for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){unsigned bits=unsigned(std::stoul(rows.at((t/2)*8+y).get<std::string>(),nullptr,16));for(unsigned x=0;x<8;x+=2){unsigned shift=15-((t%2)*8+x);atlas.at((tile+t)*32+y*4+x/2)=uint8_t(((bits&(1u<<shift))?ink:paper)<<4|((bits&(1u<<(shift-1)))?ink:paper));}}
}
SoundId OriginalBattleView::attackSound(const CombatSetup& setup,unsigned slot)const{
    if(!setup.units.at(slot).ally)return SoundId::EnemyAttack;
    return definitions.at("party").at(std::to_string(setup.party.at(slot).id)).at("attack_sound").get<SoundId>();
}
bool OriginalBattleView::busy()const{
    if((skillPlayback&&skillPlayback->active())||overlays.hasPopups())return true;
    for(unsigned i=0;i<8;++i)if(effects[i].active||hurtPending[i]||hurtTicks[i]||koPending[i]||koTicks[i])return true;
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
    signalCounts={};
    soundRequests.clear();
    if(skillPlayback)skillPlayback->beforeActors(setup,raster);
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];
        if(standingTicks[slot]&&!--standingTicks[slot])pose(setup,slot,"idle");
        if(unit.active&&(!frameIds[slot]||(modes[slot]=="ko"&&!unit.outOfFight())||(modes[slot]=="guard"&&!unit.guarding)))pose(setup,slot,"idle");
        if(hurtPending[slot]){hurtPending[slot]=false;hurtTicks[slot]=unit.ally&&hurtLanded[slot]&&!unit.guarding?20:10;recoil[slot]=unit.ally?16:-16;if(hurtTicks[slot]==20)pose(setup,slot,"hurt");}
        else if(hurtTicks[slot]&&!--hurtTicks[slot]){recoil[slot]=0;if(modes[slot]=="hurt")pose(setup,slot,"idle");}
        if(unit.active&&!unit.ailment.has(CombatStatus::Sleep))signalCounts[slot]=advanceBattleAnimation(animation(setup,slot),frameIndices[slot],ticks[slot],frameIds[slot],stopped[slot]);
        overlays.stepIcon(slot,unit.active&&!unit.outOfFight()?unit.ailment.icon():0);
        auto& effect=effects[slot];if(effect.active){const auto& clip=definitions.at("hits").at(effect.kind).at("animation");if(advanceBattleAnimation(clip,effect.index,effect.ticks,effect.frame,effect.stopped))effect.active=false;}
        if(overlays.hasPopup(slot))overlays.stepPopup(slot,effect.active,bounds(setup,slot),palette);
        if(koPending[slot]&&!overlays.hasPopup(slot)){koPending[slot]=false;hurtTicks[slot]=0;hurtPending[slot]=false;recoil[slot]=0;if(unit.ally)pose(setup,slot,"ko");else {koTicks[slot]=49;soundRequests.push_back(SoundId::EnemyDefeated);}}
        else if(koTicks[slot])--koTicks[slot];
    }
    if(skillPlayback){
        skillPlayback->afterActors();
        if(!skillPlayback->active())skillPlayback.reset();
    }
}
std::vector<uint32_t> OriginalBattleView::render(const CombatSetup& setup) const {
    const auto* layer=skillPlayback.get();
    const auto shake=layer?layer->targetShake.displacement():std::array<int,2>{};
    const bool windowOpen=windowPosition()!=0;
    std::vector<uint32_t> pixels(320*224,0);std::vector<bool> priority(256*224,false),occupied(256*224,false);
    auto sample=[&](unsigned tile,unsigned x,unsigned y){if(tile>=2048)throw std::runtime_error("Battle tile outside atlas");unsigned byte=atlas.at(tile*32+y*4+x/2);return x&1?byte&15:byte>>4;};
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
        unsigned index=0;
        if(y<144&&windowOpen){
            int horizontal=layer&&layer->backgroundScroll.active()&&!(y==0&&layer->targetShake.active())?int(layer->backgroundScroll.values()[y]):shake[0];
            unsigned bx=unsigned(int(x)-horizontal)&511,by=unsigned(int(y)+shake[1]+(layer&&layer->columnScrollActive?layer->backgroundColumns[x/16]:0))&255;if(layer&&layer->backgroundRepeat)bx&=255;
            unsigned attr=bx<256&&by<144?background.at((by/8)*32+bx/8):0,sx=bx&7,sy=by&7;
            if(attr&0x800)sx=7-sx;
            if(attr&0x1000)sy=7-sy;
            unsigned color=sample(attr&2047,sx,sy);if(color)index=((attr>>13)&3)*16+color;
            priority[y*256+x]=bool(color&&(attr&0x8000));
            if(layer&&!layer->foreground.empty()){
                unsigned ax=unsigned(int(x)-layer->foregroundScroll.values()[y]-layer->foregroundWipe[y])&511;
                unsigned ay=unsigned(int(y)+layer->foregroundVertical)&255;
                unsigned front=layer->foreground.at((ay/8)*64+ax/8),px=ax&7,py=ay&7;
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
    for(unsigned slot=0;slot<8;++slot){const auto& unit=setup.units[slot];bool ghost=koPending[slot]||koTicks[slot];if((!unit.active&&!ghost)||!frameIds[slot]||(layer&&(layer->partyHidden[slot]||(layer->effectCasterHidden&&slot==layer->effectCaster))))continue;unsigned age=koTicks[slot]?49-koTicks[slot]:0;if(koTicks[slot]&&(age>=48||(age>=28&&((((age-28)/2)&1)==0))))continue;
        const unsigned height=unit.ally?40u:definitions.at("enemies").at(std::to_string(unit.enemyId)).at("height").get<unsigned>();
        unsigned delta=0;
        if(frameLibraries[slot].empty()){
            const auto& frame=definitions.at("frames").at(std::to_string(frameIds[slot]));
            if(frame.at("group").get<unsigned>())delta=(slot-4)*50+frame.at("tile_offset").get<unsigned>();
        }
        const int x=int(setup.x[slot])+offsetX[slot]+recoil[slot];
        int y=int(setup.y[slot])+offsetY[slot];
        if(!unit.ally&&!frameLibraries[slot].empty()){
            const auto& sprite=characterBanks.at(frameLibraries[slot]).frame(std::to_string(frameIds[slot]));
            const int top=sprite.at("parts").at(0).at("y").get<int>();
            y=std::max(y,128-top);
        }
        const int depth=layer&&layer->effectDepth[slot]?layer->effectDepth[slot]:int(uint16_t(y+height));
        sprites.push_back({frameIds[slot],delta,x,y,depth,flash[slot]||bool(koTicks[slot]),bool(koTicks[slot]),age,-1,flashWhite[slot],bool(layer&&layer->effectTint[slot]),frameLibraries[slot]});
    }
    for(unsigned slot=0;slot<8;++slot)if(const auto* popup=overlays.popup(slot))
        sprites.push_back({popup->kind==5?101u:0u,0,int(setup.x[slot])+offsetX[slot]+recoil[slot]+popup->xOffset,
                           popup->y,popup->depth,false,false,0,int(slot)});
    for(unsigned slot=0;slot<8;++slot){
        const auto& unit=setup.units[slot];
        if(!unit.active||unit.outOfFight())continue;
        const unsigned icon=overlays.iconFrame(slot,unit.ailment.icon());
        if(!icon)continue;
        const auto box=bounds(setup,slot);
        sprites.push_back({icon,0,int(setup.x[slot])+box[2]/2,int(setup.y[slot])-16,
                           int(setup.y[slot])+((box[3]+1)&255),false,false,0,-1});
    }
    for(const auto& effect:effects)if(effect.active)sprites.push_back({effect.frame,0,effect.x,effect.y,effect.depth,false,false,0,-1,false,false,effect.library});
    if(layer)for(const auto& particle:layer->particles)if(particle.frame&&!particle.delay&&!particle.hidden)sprites.push_back({particle.frame,!particle.library.empty()?0:definitions.at("frames").at(std::to_string(particle.frame)).at("group").get<unsigned>()?definitions.at("frames").at(std::to_string(particle.frame)).at("tile_offset").get<unsigned>():0,particle.x,particle.y,particle.depth,false,false,0,-1,false,particle.recolor,particle.library});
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
        const auto* popup=sprite.popup>=0?overlays.popup(unsigned(sprite.popup)):nullptr;
        if(popup&&popup->kind!=5){
            const auto digits=std::to_string(popup->amount);
            auto position=sprite;
            if(digits.size()>3)position.x=std::clamp(position.x,128,384-int(digits.size()*8));
            for(unsigned i=0;i<digits.size();++i)part(position,0x67d0+unsigned(digits[i]-'0'),int(i*8),0,8,8);
        }
        else for(const auto& p:definitions.at("frames").at(std::to_string(sprite.frame)).at("parts"))part(sprite,(p.at("attribute").get<unsigned>()+sprite.delta)&65535,p.at("x"),p.at("y"),p.at("width"),p.at("height"));
    }
    return pixels;
}

bool OriginalBattleView::summonedSkillEffect(const CombatSetup& setup,unsigned skill,
                                            const std::vector<unsigned>& selected,unsigned caster){
    const auto key=std::to_string(skill);
    if(!definitions.at("summon_forms").contains(key)||selected.empty()||caster>=8||!setup.units[caster].active)return false;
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
