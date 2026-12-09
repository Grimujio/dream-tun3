#include "battle_effect_instance.hpp"
#include "battle_animation.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
PsgCommand effectSound(unsigned id) { return PsgCommand{ uint16_t(id) }; }
std::vector<uint32_t> paletteWords(const std::array<uint32_t, 13>& words) { return { words.begin(), words.end() }; }
const BattleClip& requiredClip(const std::optional<BattleClip>& clip, const char* name) {
    if(!clip) throw std::runtime_error(std::string("Missing battle effect clip: ") + name);
    return *clip;
}
const BattleTrajectory& requiredTrajectory(const std::optional<BattleTrajectory>& path, const char* name) {
    if(!path) throw std::runtime_error(std::string("Missing battle effect trajectory: ") + name);
    return *path;
}
const BattlePartyArt& requiredParty(const BattleArtCatalog& catalog, unsigned characterId) {
    const auto* party = catalog.party(characterId);
    if(!party) throw std::runtime_error("Missing battle party art for character " + std::to_string(characterId));
    return *party;
}
} // namespace

BattleView::EffectInstance::EffectInstance(BattleView& owner)
    :view(owner),initialPalette(owner.palette),initialBackgroundOverride(owner.backgroundOverrideKey),
     initialX(owner.offsetX),initialY(owner.offsetY){}

bool BattleView::EffectInstance::summonActive() const{return summonStage!=SummonStage::Inactive;}

bool BattleView::EffectInstance::skillActive() const{
    return skillEffectRunning||(summonSkillId&&summonActive());
}

bool BattleView::EffectInstance::active() const{
    return summonActive()||skillEffectRunning||targetShake.active()||effectLinesRunning||effectPathsRunning;
}

unsigned BattleView::EffectInstance::skillId(bool item) const{
    return skillEffectRunning&&effectIsItem==item?effectSkill:0;
}

void BattleView::EffectInstance::cancel() noexcept{
    view.palette=initialPalette;
    view.backgroundOverrideKey=initialBackgroundOverride;
    view.offsetX=initialX;
    view.offsetY=initialY;
}

void BattleView::EffectInstance::beforeActors(const CombatSetup& setup,uint8_t raster,bool flicker){
    flickerEnabled=flicker;
    paletteFlash.step(view.palette);
    paletteCycle.step(view.palette);
    if(summonActive())stepSummonPrelude(setup);
    else if(skillEffectRunning)(this->*update)(setup,raster);
}

void BattleView::EffectInstance::afterActors(){
    if(lineReveal.active()){
        lineReveal.step();
        for(unsigned i=0;i<144;++i)foregroundWipe[i]=lineReveal.values()[i];
    }
    paletteFade.step(fadeToSaved?effectScenePalette:view.palette);
    backgroundScroll.step();
    const auto shake=targetShake.step();
    for(auto slot:effectTargets){
        view.offsetX[slot]+=shake[0];
        view.offsetY[slot]+=shake[1];
    }
    paletteBurst.step(view.palette,paletteFade);
    palettePulse.step(view.palette,paletteFade);
    foregroundScroll.step();
    effectPathsRunning=false;
    effectLinesRunning=false;
    for(auto& particle:particles){
        if(particle.path.active()&&particle.frame){
            effectPathsRunning=true;
            bool present=true;
            particle.path.step(particle.x,particle.y,present,particle.hidden);
            if(!present)particle.frame=0;
        }
    }
    for(auto& particle:particles){
        if(!particle.line.active())continue;
        if(particle.frame)effectLinesRunning=true;
        particle.line.step(particle.x,particle.y,particle.depth,particle.frame!=0);
    }
}

void BattleView::EffectInstance::setForegroundImage(std::string key,unsigned clipL,unsigned clipR){
    // The image's anchor is part of its compiled parts; the manifest places it.
    fg.clear();
    fg.mode=ForegroundLayer::Mode::Image;
    fg.frameKey=std::move(key);
    fg.clipLeft=clipL;fg.clipRight=clipR;
}
void BattleView::EffectInstance::inspectPanel(const CombatSetup& setup, const BattleEffectDef& effect) {
    const unsigned targetSlot=effectTargets.front();
    const auto& unit=setup.units.at(targetSlot);
    for(const auto& entry : effect.panelFonts) view.loadNameGlyph(entry.at(0), entry.at(1), 2, 0);
    view.loadNameGlyph(effect.elements.at(unit.type), 0x518, 2, 0);
    fg.clear();
    fg.mode=ForegroundLayer::Mode::Inspection;
    fg.inspectTextTiles.assign(64 * 32, TileCell{});
    // Static panel text tiles: 体力 (0x500..0x507 at x=6..9), 法力 (0x508..0x50f at x=15..18), 属性+元素 (0x510..0x51b at x=24..27,29..30)
    const auto putChar = [&](unsigned col, unsigned tileBase) {
        fg.inspectTextTiles[1 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 0), 0, false, false, true };
        fg.inspectTextTiles[1 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 1), 0, false, false, true };
        fg.inspectTextTiles[2 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 2), 0, false, false, true };
        fg.inspectTextTiles[2 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 3), 0, false, false, true };
    };
    putChar(6,0x500);putChar(8,0x504);
    putChar(15,0x508);putChar(17,0x50c);
    putChar(24,0x510);putChar(26,0x514);
    putChar(29,0x518);
    // Colons at tile columns 10, 19, 28 (pixel x = 80, 152, 224)
    fg.inspectGlyphs.push_back({80,"skill_29/colon"});
    fg.inspectGlyphs.push_back({152,"skill_29/colon"});
    fg.inspectGlyphs.push_back({224,"skill_29/colon"});
    const auto& hidden = effect.hiddenEnemies;
    bool secret = std::find(hidden.begin(), hidden.end(), int(unit.enemyId)) != hidden.end();
    for(unsigned field=0;field<2;++field){const auto value=field?unit.mp:unit.hp;unsigned col=field?20:11;
        for(unsigned digit=0,divisor=100;digit<3;++digit,divisor/=10){
            std::string key=(secret||value>999)?"skill_29/digit_unknown":"skill_29/digit_"+std::to_string((value/divisor)%10);
            fg.inspectGlyphs.push_back({(col+digit)*8,std::move(key)});
        }
    }
    const auto& traits=setup.traitsFor(targetSlot);
    const auto catalog=view.content.combatCatalog();
    std::string label;
    unsigned count=0;
    for(const uint16_t tid:traits.bindings()){
        if(count>=3)break;
        if(const auto* def=catalog?catalog->trait(tid):nullptr){
            if(def->name.empty())continue;
            if(!label.empty())label+="、";
            label+=def->name;
            ++count;
        }
    }
    if(label.empty())label="无特性";
    else if(traits.sealed())label+="（封）";
    view.lastInspectTraits=label;
    std::vector<unsigned> glyphs;
    for(size_t i=0;i<label.size()&&glyphs.size()<12;){
        const uint8_t b0=uint8_t(label[i]);
        uint32_t cp=0x3000;
        if((b0&0x80u)==0){cp=b0;i+=1;}
        else if((b0&0xe0u)==0xc0u&&i+1<label.size()){cp=((b0&0x1fu)<<6)|(uint8_t(label[i+1])&0x3fu);i+=2;}
        else if((b0&0xf0u)==0xe0u&&i+2<label.size()){cp=((b0&0x0fu)<<12)|((uint8_t(label[i+1])&0x3fu)<<6)|(uint8_t(label[i+2])&0x3fu);i+=3;}
        else if((b0&0xf8u)==0xf0u&&i+3<label.size()){cp=((b0&0x07u)<<18)|((uint8_t(label[i+1])&0x3fu)<<12)|((uint8_t(label[i+2])&0x3fu)<<6)|(uint8_t(label[i+3])&0x3fu);i+=4;}
        else {++i;continue;}
        glyphs.push_back(cp);
    }
    for(size_t i=0;i<glyphs.size();++i){
        const unsigned tileBase=0x520+unsigned(i)*4;
        view.loadNameGlyph(glyphs[i],tileBase,2,0);
        const unsigned col=6+unsigned(i)*2;
        fg.inspectTextTiles[3 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 0), 0, false, false, true };
        fg.inspectTextTiles[3 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 1), 0, false, false, true };
        fg.inspectTextTiles[4 * 64 + col + 0] = TileCell{ uint16_t(tileBase + 2), 0, false, false, true };
        fg.inspectTextTiles[4 * 64 + col + 1] = TileCell{ uint16_t(tileBase + 3), 0, false, false, true };
    }
}
void BattleView::EffectInstance::startSummon(const CombatSetup& setup,unsigned skill,
                                                        const std::vector<unsigned>& targets,unsigned caster){
    effectCaster=caster;
    summonSkillId=skill;
    summonTargets=targets;
    if(!setup.units[caster].ally){
        summonStage=SummonStage::PrepareSkill;
        return;
    }
    effectTint[caster]=true;
    for(unsigned i=0;i<16;++i)view.palette[48+i]=view.partyBasePalette[i];
    summonStage=SummonStage::Loading;
}

void BattleView::EffectInstance::stepSummonPrelude(const CombatSetup& setup){
    const auto& prelude = view.art->summonPrelude();
    auto animate=[&]{
        bool any=false;for(unsigned i=0;i<8;++i){auto& p=particles[i];if(!p.active)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}
            const auto& clip = i ? prelude.moteAnimation
                                 : (summonStage == SummonStage::Exit ? prelude.exitAnimation : prelude.dropAnimation);
            advanceBattleAnimation(clip, p.index, p.ticks, p.frame, p.stopped);
            if(p.stopped) {
                p.active = false;
                if(clip.terminal == 251) p.frame = 0;
            }
        }effectSpritesRunning=any;
    };
    if(summonStage>=SummonStage::PrepareSkill){
        const auto& effect = (*view.art->skillEffect(summonSkillId));
        const auto& formPal = *view.art->summonForm(summonSkillId);
        if(summonStage==SummonStage::PrepareSkill){
            preparedEffectPalette = {};
            for(unsigned i = 0; i < 13; ++i) preparedEffectPalette[3 + i] = effect.palette[i];
            summonStage=SummonStage::LoadSkill;return;
        }
        if(summonStage==SummonStage::LoadSkill){summonStage=SummonStage::PrepareForm;return;}
        if(summonStage==SummonStage::PrepareForm){
            view.palette[48]=view.palette[49]=view.palette[50]=0;for(unsigned i=0;i<13;++i)view.palette[51+i]=formPal[i];
            summonStage=SummonStage::LoadForm;return;
        }
        if(summonStage==SummonStage::LoadForm){summonStage=SummonStage::FinishPrepare;return;}
        if(summonStage==SummonStage::FinishPrepare){summonStage=SummonStage::Ready;return;}
        unsigned skill=summonSkillId,caster=effectCaster;auto selected=summonTargets;summonStage=SummonStage::Inactive;summonSkillId=0;
        startEffect(setup,effect,skill,selected,false,caster,true);return;
    }
    if(summonStage==SummonStage::Loading){summonStage=SummonStage::Loaded;return;}
    if(summonStage==SummonStage::Loaded){
        auto b = view.bounds(setup, effectCaster);
        auto& p = particles[0];
        p.x = int(setup.x[effectCaster]) + view.offsetX[effectCaster] + view.recoil[effectCaster] + b[2] / 2;
        p.y = 0;
        p.depth = int(setup.y[effectCaster]) + view.offsetY[effectCaster] + ((b[3] + 2) & 255);
        const auto& first = prelude.dropAnimation.frames.at(0);
        p.frame = first.frame;
        p.ticks = first.ticks;
        summonStage = SummonStage::Descending;
        return;
    }
    if(flickerEnabled)particles[0].hidden=!particles[0].hidden;
    if(summonStage==SummonStage::Descending){auto& p=particles[0];p.y+=12;if(p.y>=p.depth){p.y=p.depth;p.active=true;effectSpritesRunning=true;summonStage=SummonStage::LandAnimation;}else return;}
    else if(summonStage==SummonStage::LandAnimation&&!effectSpritesRunning){
        auto b=view.bounds(setup,effectCaster);int x=int(setup.x[effectCaster])+view.offsetX[effectCaster]+view.recoil[effectCaster]+b[2]/2,y=int(setup.y[effectCaster])+view.offsetY[effectCaster]+b[3]/2,z=int(setup.y[effectCaster])+view.offsetY[effectCaster]+((b[3]+2)&255);
        const auto& first = prelude.moteAnimation.frames.at(0);
        for(unsigned i = 0; i < 7; ++i) {
            const auto& place = prelude.placements.at(i);
            auto& p = particles[i + 1];
            p.x = x + place.at(0);
            p.y = y + place.at(1);
            p.depth = z + place.at(2);
            p.hidden = true;
            p.active = true;
            p.delay = 1 + i * 7;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning=true;summonStage=SummonStage::Motes;
    }else if(summonStage==SummonStage::Motes){
        bool any = false;
        for(unsigned i = 1; i < 8; ++i) {
            auto& p = particles[i];
            if(!p.frame) continue;
            any = true;
            if(p.hidden) continue;
            p.y -= 8;
            if(p.y <= -8) {
                p.frame = 0;
                p.active = false;
            }
        }
        if(!any) {
            paletteFade.begin(49, std::vector<uint32_t>(15, 0xffffff), 2, 10);
            summonStage = SummonStage::Brighten;
        }
    }else if(summonStage==SummonStage::Brighten){if(!paletteFade.active())summonStage=SummonStage::Rise;else {animate();return;}}
    if(summonStage==SummonStage::Rise){
        view.offsetY[effectCaster] -= 16;
        if(int(setup.y[effectCaster]) + view.offsetY[effectCaster] <= -40) {
            partyHidden[effectCaster] = true;
            view.offsetY[effectCaster] = 0;
            auto& p = particles[0];
            const auto& first = prelude.exitAnimation.frames.at(0);
            p.index = 0;
            p.stopped = false;
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.active = true;
            effectSpritesRunning = true;
            summonStage = SummonStage::Exit;
        }
    }else if(summonStage==SummonStage::Exit&&!effectSpritesRunning){for(unsigned i=0;i<setup.clock.allyCount;++i)partyHidden[i]=true;summonStage=summonSkillId?SummonStage::PrepareSkill:SummonStage::Inactive;return;}
    animate();
}
void BattleView::EffectInstance::startEffect(const CombatSetup& setup, const BattleEffectDef& effect, unsigned skill,
                                             const std::vector<unsigned>& selected, bool item, unsigned caster,
                                             bool summonPrepared) {
    const unsigned target=selected.front();
    definition=&effect;
    family = effect.family;
    switch(family){
    case Family::HealingMotes:
    case Family::CureSparkles:update=&EffectInstance::stepParticles;break;
    case Family::GroupHealing:update=&EffectInstance::stepGroupHealing;break;
    case Family::Revival:update=&EffectInstance::stepRevival;break;
    case Family::RecoveryOrbits:update=&EffectInstance::stepRecoveryOrbit;break;
    default:update=&EffectInstance::stepSceneEffect;break;
    }
    effectIsItem=item;effectSummonPrepared=summonPrepared;
    fg.clear();foregroundScroll.clear();foregroundWipe={};foregroundVertical=0;backgroundColumns={};columnScrollActive=false;skyTrailsClosing=false;windowFlash.clear();lineReveal.clear();
    view.backgroundOverrideKey.clear();fadeToSaved=rowShearActive=false;effectBasePalette=view.palette;effectTint={};effectDepth={};effectTargets=selected;paletteFade.clear();paletteBurst.clear();paletteFlash.clear();paletteCycle.clear();palettePulse.clear();skillStage=SkillStage::Particles;
    if(!summonPrepared) {
        view.palette[48] = view.palette[49] = view.palette[50] = 0;
        for(unsigned i = 0; i < 13; ++i) view.palette[51 + i] = effect.palette[i];
    }
    auto box=view.bounds(setup,target);
    const int x=int(setup.x[target])+view.offsetX[target]+view.recoil[target]+box[2]/2;
    const int middle=int(setup.y[target])+view.offsetY[target]+box[3]/2;
    const int bottom=int(setup.y[target])+view.offsetY[target]+((box[3]+1)&255);
    particles={};effectLinesRunning=effectPathsRunning=false;effectSkill=skill;effectTicks=0;skillEffectRunning=effectSpritesRunning=true;
    if(item){
        skillStage=SkillStage::ItemDarken;effectAnchorX=x;effectAnchorY=int(setup.y[target])+view.offsetY[target]+box[3];
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::SerpentScene){
        setForegroundImage("skill_73/portrait");effectTicks=15;effectAnchorX=0;skillStage=SkillStage::SerpentReveal;return;
    }
    if(family==Family::SwordServant){
        skillStage = SkillStage::SwordDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::IceQueen){
        auto colors = effect.whiteColors;
        colors.resize(15);
        skillStage = SkillStage::QueenDarken;
        paletteFade.begin(17, colors, 5, 2);
        return;
    }
    if(family==Family::WindPortrait){
        skillStage = SkillStage::WindPortraitDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::MonkScene){
        auto colors = effect.brightColors;
        colors.resize(15);
        skillStage = SkillStage::MonkBrighten;
        paletteFade.begin(17, colors, 5, 2);
        return;
    }
    if(family==Family::SkyFigure){
        skillStage = SkillStage::SkyDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::RowStorm){
        effectScenePalette = view.palette;
        if(summonPrepared)
            for(unsigned i = 0; i < 16; ++i) effectScenePalette[48 + i] = preparedEffectPalette[i];
        skillStage = SkillStage::StormDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::RockVolley){
        const int allyColumn = 0, enemyColumn = battleAreaWidth / 2;
        int launch=setup.units[target].ally?allyColumn:enemyColumn,destination=setup.units[target].ally?enemyColumn:allyColumn;
        for(unsigned i = 0; i < 8; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = launch + place.at(0);
            p.y = 0;
            p.originX = destination + place.at(1);
            p.depth = p.originY = place.at(2);
            p.frame = place.at(3);
            p.period = place.at(4);
            p.countdown = place.at(5);
            p.hidden = true;
        }
        skillStage = SkillStage::RockDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::IceVeil){
        effectAnchorX=setup.units[target].ally?1:0;skillStage=SkillStage::IceBrighten;
        paletteFade.begin(16, effect.brightColors, 6, 8);
        return;
    }
    if(family==Family::SummonPortrait){
        skillStage = SkillStage::PortraitDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 5);
        return;
    }
    if(family==Family::SummonScene){
        effectAnchorX=setup.units[target].ally?1:0;
        skillStage = SkillStage::SceneDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::HeroDive){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Hero dive requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectAnchorX=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster];effectAnchorY=view.offsetY[caster];
        auto& p=particles[0];p.originX=x;p.originY=bottom+1;
        skillStage = SkillStage::DiveDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::SnowField){
        effectAnchorX = setup.units[target].ally ? battleAreaWidth / 2 : 0;
        for(unsigned i=0;i<15;++i)view.palette[33+i]=view.palette[49+i];
        for(auto slot:selected)effectTint[slot]=true;
        paletteFlash.begin(effect.flashColors, true);
        view.soundRequests.push_back(effectSound(effect.sound));
        skillStage = SkillStage::SnowDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::WindField){
        effectAnchorX=setup.units[target].ally?1:-1;
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            p.x = effectAnchorX > 0 ? -8 : 264;
            p.y = effect.placements.at(i).at(0);
            p.depth = 224;
            p.delay = 1 + i * 6;
            p.period = effect.placements.at(i).at(1);
            p.hidden = true;
        }
        unsigned used = 20;
        for(auto slot : selected) {
            auto b = view.bounds(setup, slot);
            for(unsigned i = 0; i < 3; ++i) {
                auto& p = particles.at(used++);
                p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2 -
                      effectAnchorX * effect.slashes.at(i).at(0);
                p.y = int(setup.y[slot]) + view.offsetY[slot] + b[3] / 2 + effect.slashes.at(i).at(1);
                p.depth = int(setup.y[slot]) + view.offsetY[slot] + ((b[3] + 2) & 255);
                p.period = 80 + i * 10;
                p.countdown = 16;
                p.hidden = true;
            }
        }
        effectTicks = used;
        skillStage = SkillStage::WindDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::SevenOrbs){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Seven orbs requires an explicit party caster");
        auto b=view.bounds(setup,caster);effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        int cx=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster]+b[2]/2,cy=int(setup.y[caster])+view.offsetY[caster]+((b[3]+2)&255);
        for(unsigned i = 0; i < 7; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = cx + place.at(0);
            p.y = cy;
            p.depth = cy + place.at(1);
            p.delay = place.at(2);
            p.countdown = place.at(3);
            p.hidden = true;
        }
        skillStage = SkillStage::OrbsDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::HeroFlare){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Hero flare requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectCasterHidden=false;
        effectAnchorX=x;effectAnchorY=middle;effectTicks=16;particles[1].depth=bottom+1;
        skillStage = SkillStage::FlareDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 1);
        return;
    }
    if(family==Family::RisingShower){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Shower requires an explicit party caster");
        auto b=view.bounds(setup,caster);effectAnchorX=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster]+b[2]/2;effectAnchorY=int(setup.y[caster])+view.offsetY[caster]+((b[3]+2)&255);
        skillStage = SkillStage::ShowerDarken;
        paletteFade.begin(17, effect.blackBackground, 10, 2);
        return;
    }
    if(family==Family::SweepingRider){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Rider requires an explicit party caster");
        auto b=view.bounds(setup,caster);auto& p=particles[0];p.x=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster];p.y=int(setup.y[caster])+view.offsetY[caster]+b[3];p.depth=p.y+1;p.period=16;
        effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        skillStage = SkillStage::RiderDarken;
        paletteFade.begin(17, effect.blackBackground, 10, 4);
        return;
    }
    if(family==Family::FrostPulse){
        effectAnchorX=x;effectAnchorY=middle;effectTicks=bottom+1;
        skillStage = SkillStage::FrostDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::DrainStreams){
        if(caster>=8||!setup.units[caster].active)throw std::runtime_error("Drain requires an explicit active caster");
        effectCaster=caster;auto b=view.bounds(setup,caster);
        effectAnchorX=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster]+b[2]/2;
        effectAnchorY=int(setup.y[caster])+view.offsetY[caster]+b[3]/2;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i * 5];
            p.x = x + effect.placements.at(i).at(0);
            p.y = middle + effect.placements.at(i).at(1);
            p.depth = bottom + 1;
            p.delay = 1 + i * 12;
            p.hidden = true;
        }
        skillStage = SkillStage::DrainDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::Inspection){
        if(caster>=setup.clock.allyCount)throw std::runtime_error("Inspection requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used];
            p.x = x + place.at(0);
            p.y = bottom + 1 + place.at(1);
            p.library = view.characterLibraries.at(effectCasterId);
            p.frame = requiredParty(*view.art, effectCasterId).inspectionFrames.at(place.at(2));
            p.depth = bottom + 1 + place.at(3);
            p.delay = 1 + 6 * used++;
            p.countdown = 10;
            p.hidden = true;
        }
        skillStage = SkillStage::InspectDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 4);
        return;
    }
    if(family==Family::PoisonMist){
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1);
            p.y = p.depth = place.at(2);
            p.hidden = true;
        }
        effectTicks = used;
        foregroundScroll.begin(effect.lineScroll);
        for(unsigned i=0;i<13;++i)effectRestoreColors[i]=view.palette[51+i];
        for(unsigned i = 51; i < 64; ++i) view.palette[i] = 0x242424;
        skillStage = SkillStage::PoisonDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 8);
        return;
    }
    if(family==Family::SustainedQuake){
        skillStage=SkillStage::QuakeDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::CenteredSigils){
        unsigned used=0;for(auto slot:selected){auto b=view.bounds(setup,slot);
            for(unsigned copy = 0; copy < effect.copies; ++copy) {
                auto& p = particles[used++];
                p.x=int(setup.x[slot])+view.offsetX[slot]+view.recoil[slot]+b[2]/2;
                p.y=int(setup.y[slot])+view.offsetY[slot]+b[3]/2;p.depth=int(setup.y[slot])+view.offsetY[slot]+((b[3]+2)&255);
                if(effect.delayedSoundLimit >= 0) {
                    const auto& place = effect.placements.at(copy);
                    p.x += place.at(0);
                    p.y += place.at(1);
                    p.delay = place.at(2);
                    p.hidden = true;
                }
            }
        }
        effectTicks=used;skillStage=SkillStage::BurstDarken;
        paletteFade.begin(17, effect.blackBackground, 5, uint8_t(effect.restoreCycles));
        return;
    }
    if(family==Family::FallingSparks){
        const bool group = effect.group;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.x = group ? place.at(0) : x + place.at(0);
            p.y = 0;
            p.originY = group ? place.at(1) : bottom + 1 + place.at(1);
            p.delay = place.at(group ? 3 : 2);
            p.period = group ? place.at(2) : 8;
            p.depth = group ? p.originY : bottom + 1 + place.at(3);
            p.frame = effect.frame;
            p.hidden = true;
        }
        effectTicks=used;skillStage=SkillStage::SparksStart;
        paletteFade.begin(17, effect.blackBackground, 5, group ? 3 : 2);
        return;
    }
    if(family==Family::StaggeredTempest){
        const bool relative = effect.relative;
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1) + (relative ? x : 0);
            p.y = place.at(2) + (relative ? bottom + 1 : 0);
            p.depth = relative ? bottom + 1 + place.at(3) : p.y;
        }
        effectTicks=used;skillStage=SkillStage::TempestDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::ChargedProjectile||family==Family::ChargedGroup){
        if(caster>=setup.clock.allyCount||!setup.units[caster].ally)throw std::runtime_error("Charged move requires an explicit party caster");
        effectCaster=caster;effectCasterId=setup.units[caster].ally?setup.party.at(caster).id:0;effectCasterHidden=false;
        auto b=view.bounds(setup,caster);auto& hero=particles[0];hero.x=int(setup.x[caster])+view.offsetX[caster]+view.recoil[caster];hero.y=int(setup.y[caster])+view.offsetY[caster];hero.depth=hero.y+b[3];
        auto& flight = particles[1];
        bool fixed = effect.fixedDepth;
        flight.x = hero.x + b[2] / 2;
        flight.y = hero.y + (fixed ? b[3] / 2 : ((b[3] + 2) & 255));
        flight.depth = fixed ? int(setup.y[target]) + view.offsetY[target] + ((box[3] + 2) & 255) : flight.y;
        flight.originX=x;flight.originY=fixed?middle:int(setup.y[target])+view.offsetY[target]+((box[3]+2)&255);
        skillStage = SkillStage::ChargedDarken;
        paletteFade.begin(17, effect.blackBackground, 5, family == Family::ChargedGroup ? 3 : 2);
        return;
    }
    if(family==Family::AlternatingVolley){
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used];
            p.x = int(setup.x[target]) + view.offsetX[target] + view.recoil[target] + ((used & 1) ? box[2] + 16 : -16);
            p.y = int(setup.y[target]) + view.offsetY[target] - 16;
            p.depth = int(setup.y[target]) + view.offsetY[target] + ((box[3] + 2) & 255);
            p.originX = x + place.at(1);
            p.originY = middle + place.at(2);
            p.delay = place.at(0);
            ++used;
        }
        effectTicks = used;
        skillStage = SkillStage::VolleyDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::StatOrbits){
        effectAnchorX=x;effectAnchorY=middle;particles[0].depth=particles[1].depth=particles[2].depth=particles[3].depth=int(setup.y[target])+view.offsetY[target]+((box[3]+2)&255);
        skillStage = SkillStage::UtilityDarken;
        paletteFade.begin(17, effect.blackBackground, 2, 2);
        return;
    }
    if(family==Family::EscapeSmoke){
        unsigned used = 0;
        for(const auto& place : effect.placements) {
            auto& p = particles[used++];
            p.delay = place.at(0);
            p.x = place.at(1);
            p.y = place.at(2);
            p.depth = place.at(3);
        }
        effectTicks = used;
        skillStage = SkillStage::SmokeDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 3);
        return;
    }
    if(family==Family::StaggeredImpacts||family==Family::FallingImpacts){
        bool falling=family==Family::FallingImpacts;unsigned used=0;
        for(auto slot:selected){auto b=view.bounds(setup,slot);int px=int(setup.x[slot])+view.offsetX[slot]+view.recoil[slot]+b[2]/2,depth=int(setup.y[slot])+view.offsetY[slot]+((b[3]+2)&255);
            for(const auto& place : effect.placements) {
                auto& p = particles.at(used++);
                if(falling) {
                    p.x = px + place.at(0);
                    p.y = 0;
                    p.originY = depth + place.at(1);
                    p.delay = place.at(2);
                    p.depth = depth + place.at(3);
                } else {
                    p.delay = place.at(0);
                    p.x = px + place.at(1);
                    p.y = depth + place.at(2);
                    p.depth = depth + place.at(3);
                }
            }
        }
        effectTicks=used;skillStage=falling?SkillStage::FallDarken:SkillStage::MeteorDarken;
        paletteFade.begin(17, effect.blackBackground, 5, falling ? 2 : 1);
        return;
    }
    if(family==Family::HorizontalGusts){
        effectAnchorX = setup.units[target].ally ? -16 : 272;
        skillStage = SkillStage::GustDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::TargetBurst||family==Family::RisingFlare){
        const bool burst=family==Family::TargetBurst;unsigned used=0;
        for(auto slot:selected){auto b=view.bounds(setup,slot);int px=int(setup.x[slot])+view.offsetX[slot]+view.recoil[slot]+b[2]/2;
            int py=int(setup.y[slot])+view.offsetY[slot],depth=py+((b[3]+2)&255);
            if(burst)
                for(const auto& place : effect.placements) {
                    auto& p = particles.at(used++);
                    p.x = px + place.at(1);
                    p.y = py + b[3] / 2 + place.at(2);
                    p.depth = depth;
                    p.delay = place.at(0);
                }
            else {auto& p=particles.at(used++);p.x=px;p.y=p.depth=depth;}}
        effectTicks = used;
        skillStage = SkillStage::BurstDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::DriftingImpact){
        for(unsigned i=0;i<selected.size();++i){unsigned slot=selected[i];auto b=view.bounds(setup,slot);auto& p=particles[i];
            p.x=int(setup.x[slot])+view.offsetX[slot]+view.recoil[slot]+b[2]/2;p.y=p.depth=int(setup.y[slot])+view.offsetY[slot]+((b[3]+2)&255);}
        skillStage = SkillStage::ImpactDarken;
        paletteFade.begin(17, effect.blackBackground, 5, 2);
        return;
    }
    if(family==Family::GroupHealing){
        const unsigned first=setup.units[target].ally?0:4,count=first?setup.clock.enemyCount:setup.clock.allyCount;
        effectTargets.clear();unsigned used=0;
        for(unsigned slot=first;slot<first+count;++slot)if(setup.units[slot].active&&view.frameIds[slot]){
                effectTargets.push_back(slot);
                auto b = view.bounds(setup, slot);
                auto& p = particles[used++];
                p.frame = effect.frame;
                p.recolor = true;
                p.x = int(setup.x[slot]) + view.offsetX[slot] + view.recoil[slot] + b[2] / 2;
                p.y = int(setup.y[slot]) + view.offsetY[slot] + b[3];
                p.depth = int(setup.y[slot]) + view.offsetY[slot] + ((b[3] - 1) & 255);
        }
        skillStage = SkillStage::GroupFade;
        paletteFade.begin(48, std::vector<uint32_t>(view.partyBasePalette.begin(), view.partyBasePalette.end()), 12, 8);
        return;
    }
    if(family==Family::Revival){
        skillStage=SkillStage::ReviveDarken;effectAnchorX=x;effectAnchorY=int(setup.y[target])+view.offsetY[target]+((box[3]+2)&255);
        paletteFade.begin(17, effect.blackBackground, 5, 4);
        return;
    }
    const bool healing=family==Family::HealingMotes;
    const auto& frames = effect.animation.frames;
    for(unsigned i = 0; i < effect.placements.size(); ++i) {
        const auto& placement = effect.placements.at(i);
        auto& particle = particles[i];
        particle.active=true;particle.delay=placement.at(0);
        if(healing){particle.x=x;particle.y=int(setup.y[target])+view.offsetY[target]-16;
            particle.depth = bottom + placement.at(2);
            particle.period = particle.countdown = placement.at(1);
        } else {
            particle.x = x + placement.at(1);
            particle.y = middle + placement.at(2);
            particle.depth = bottom;
        }
        particle.frame = frames.at(0).frame;
        particle.ticks = frames.at(0).ticks;
    }
    view.soundRequests.push_back(effectSound(effect.sound));
}
void BattleView::EffectInstance::stepSceneEffect(const CombatSetup& setup,uint8_t raster){
    const auto& effect=*definition;
    if(skillStage==SkillStage::SerpentReveal){
        effectAnchorX-=8;foregroundWipe.fill(effectAnchorX);if(--effectTicks)return;
        paletteFade.begin(51,
                          effectSummonPrepared
                              ? std::vector<uint32_t>(preparedEffectPalette.begin() + 3, preparedEffectPalette.end())
                              : std::vector<uint32_t>(view.palette.begin() + 51, view.palette.end()),
                          8, 8);
        skillStage = SkillStage::SerpentEffectRestore;
        return;
    }
    if(skillStage==SkillStage::SerpentEffectRestore){
        if(paletteFade.active())return;
        columnScrollActive = true;
        backgroundColumns = {};
        effectTicks = 128;
        pulseCount = 1;
        effectAnchorY = 0;
        view.palette[0] = 0x00006d;
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.originY = p.depth = place.at(1);
            p.frame = place.at(2);
            p.delay = place.at(3);
            p.period = place.at(4);
            p.hidden = true;
        }
        paletteFade.begin(16, effect.whiteColors, 10, 3);
        skillStage = SkillStage::SerpentRise;
        view.soundRequests.push_back(effectSound(effect.sound));
        return;
    }
    if(skillStage==SkillStage::SerpentRise||skillStage==SkillStage::SerpentBrighten){
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(p.delay) {
                --p.delay;
                continue;
            }
            if(flickerEnabled) p.hidden = !p.hidden;
            p.y -= int(p.period);
            if(p.y <= 0) p.y = p.originY;
        }
        if(!--pulseCount) {
            pulseCount = 3;
            const auto& wave = effect.columnWave;
            for(unsigned i = 0; i < 16; ++i)
                backgroundColumns[i] = wave.at((effectAnchorY + int(i)) % int(wave.size()));
            effectAnchorY = (effectAnchorY + 1) % int(wave.size());
        }
        if(skillStage == SkillStage::SerpentRise && !--effectTicks) {
            paletteFade.begin(16, effect.brightColors, 10, 8);
            skillStage = SkillStage::SerpentBrighten;
            return;
        }
        if(skillStage==SkillStage::SerpentBrighten&&!paletteFade.active()){
            columnScrollActive=false;backgroundColumns={};view.palette[0]=0;fg.clear();foregroundWipe={};particles={};for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
            auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
            colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());
            paletteFade.begin(16,colors,12,8);skillStage=SkillStage::SerpentRestore;
        }return;
    }
    if(skillStage==SkillStage::SerpentRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(skillStage==SkillStage::SwordDarken){
        if(paletteFade.active())return;
        setForegroundImage("skill_74/portrait");effectTicks=0;skillStage=SkillStage::SwordReveal;return;
    }
    if(skillStage==SkillStage::SwordReveal){
        if(effectTicks<112){foregroundWipe[8+effectTicks++]=256;return;}
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = 0;
            p.depth = p.originY = place.at(1);
            p.frame = 478;
            p.delay = 1 + i * 6;
            p.hidden = true;
        }
        skillStage=SkillStage::SwordFall;return;
    }
    if(skillStage==SkillStage::SwordFall){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.delay){if(--p.delay)continue;p.hidden=false;}
            if(!p.motion) {
                p.y += 8;
                if(p.y < p.originY) continue;
                p.y = p.originY;
                ++p.frame;
                p.motion = 1;
                if(!targetShake.active()) targetShake.begin(view.defaultTargetShake);
            } else if(p.motion == 1) {
                p.motion = 2;
                ++p.frame;
            } else if(p.motion == 2) {
                p.motion = 3;
                p.active = true;
                const auto& first = effect.animation.frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
                sounded = true;
                if(!paletteBurst.active())for(unsigned color=0;color<15;++color)effectRestoreColors[color]=view.palette[17+color];
                paletteBurst.begin(17, effect.brightColors, 1, 5);
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any){targetShake.requestStop();effectTicks=112;skillStage=SkillStage::SwordHide;return;}
    }
    if(skillStage==SkillStage::SwordHide){
        if(effectTicks){foregroundWipe[8+--effectTicks]=0;return;}
        fg.clear();
        foregroundWipe = {};
        for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
        effectTicks = 1;
        skillStage = SkillStage::SceneRebuild;
        return;
    }
    if(skillStage==SkillStage::QueenDarken){
        if(paletteFade.active())return;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i];
            p.x = 256;
            p.y = 16;
            p.depth = 144;
            p.frame = 525;
            p.delay = 1 + i * 7;
            p.hidden = true;
        }
        skillStage = SkillStage::QueenApproach;
        return;
    }
    if(skillStage==SkillStage::QueenApproach){
        bool any=false;for(unsigned i=0;i<3;++i){auto& p=particles[i];if(p.motion)continue;any=true;if(p.delay){if(--p.delay)continue;p.hidden=false;}
            p.x -= 4;
            if(p.x <= 176) {
                p.motion = 1;
                if(i) p.frame = 0;
            } else if(i)
                p.hidden = !p.hidden;
        }
        if(any)return;
        effectScenePalette=view.palette;
        paletteFade.begin(16, effect.whiteColors, 10, 8);
        skillStage = SkillStage::QueenWhite;
        return;
    }
    if(skillStage==SkillStage::QueenWhite){
        if(paletteFade.active())return;
        setForegroundImage("skill_72/portrait");fg.tileRepeat=true;
        effectAnchorX = 0;
        effectTicks = 48;
        pulseCount = 64;
        windowFlash.begin();
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 8, 8);
        skillStage = SkillStage::QueenSlide;
        view.soundRequests.push_back(effectSound(effect.sound));
        return;
    }
    if(skillStage==SkillStage::QueenSlide){
        if(effectTicks){if(!--effectTicks)windowFlash.requestStop();}
        if(!effectTicks) {
            effectAnchorX -= 4;
            if(pulseCount && !--pulseCount) paletteFade.begin(16, effect.brightColors, 10, 8);
        }
        effectAnchorX-=4;foregroundWipe.fill(effectAnchorX);
        if(paletteFade.active()||pulseCount)return;
        fg.clear();foregroundWipe={};particles[0].frame=0;for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        const auto& bgPal = view.battleBackgrounds.at(setup.kind).palette;
        for(unsigned i = 0; i < 16; ++i) colors[i] = bgPal[i];
        colors.insert(colors.end(),view.partyBasePalette.begin(),view.partyBasePalette.end());
        paletteFade.begin(16,colors,8,8);skillStage=SkillStage::QueenRestore;return;
    }
    if(skillStage==SkillStage::QueenRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(skillStage==SkillStage::WindPortraitDarken){
        if(paletteFade.active())return;
        setForegroundImage("skill_71/portrait");effectTicks=1;pulseCount=0;skillStage=SkillStage::WindPortraitReveal;return;
    }
    if(skillStage==SkillStage::WindPortraitReveal){
        if(--effectTicks)return;
        effectTicks=4;bool any=false;
        for(unsigned i=0;i<104;++i){unsigned delay=i/8+1+i%8;if(pulseCount<delay){any=true;if(pulseCount+1==delay)foregroundWipe[8+i]=256;}}
        ++pulseCount;if(any)return;
        const auto& first = effect.animation.frames.at(0);
        const auto& path = requiredTrajectory(effect.trajectory, "trajectory");
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.delay = place.at(2);
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.active = p.hidden = true;
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 3, 3, uint8_t(p.delay));
        }
        effectSpritesRunning = effectPathsRunning = true;
        skillStage = SkillStage::WindPortraitMotes;
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage==SkillStage::WindPortraitMotes&&!effectSpritesRunning&&!effectPathsRunning){
        skillStage = SkillStage::WindPortraitBlack;
        paletteFade.begin(16, std::vector<uint32_t>(32, 0), 6, 4);
        return;
    }else if(skillStage==SkillStage::WindPortraitBlack&&!paletteFade.active()){
        skillStage = SkillStage::WindPortraitWhite;
        paletteFade.begin(16, std::vector<uint32_t>(48, 0), 6, 8);
        return;
    }else if(skillStage==SkillStage::WindPortraitWhite&&!paletteFade.active()){
        fg.clear();foregroundWipe={};for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());

        paletteFade.begin(16,colors,6,8);skillStage=SkillStage::WindPortraitRestore;return;
    }
    if(skillStage==SkillStage::WindPortraitRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(family==Family::MonkScene&&lineReveal.active()){lineReveal.step();for(unsigned i=0;i<144;++i)foregroundWipe[i]=lineReveal.values()[i];}
    if(skillStage==SkillStage::MonkBrighten){
        if(paletteFade.active())return;
        setForegroundImage("skill_70/portrait");
        auto& p = particles[0];
        p.x = 144;
        p.y = 104;
        p.depth = 144;
        p.frame = 518;
        lineReveal.begin(96, 16);
        skillStage = SkillStage::MonkReveal;
        return;
    }
    if(skillStage==SkillStage::MonkReveal){
        if(lineReveal.active())return;
        foregroundWipe.fill(256);foregroundVertical=0;effectTicks=4;skillStage=SkillStage::MonkRise;return;
    }
    if(skillStage==SkillStage::MonkRise){
        foregroundVertical-=8;if(--effectTicks)return;
        auto& p = particles[0];
        p.x = 144;
        p.y = 56;
        p.depth = 144;
        p.frame = 516;
        p.period = 24;
        p.countdown = 24;
        targetShake.begin(view.defaultTargetShake, uint8_t(6));
        skillStage = SkillStage::MonkHold;
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage==SkillStage::MonkHold){
        auto& p=particles[0];if(p.period){--p.period;return;}p.hidden=!p.hidden;if(--p.countdown)return;
        particles = {};
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& particle = particles[i];
            particle.x = place.at(0);
            particle.y = 0;
            particle.depth = particle.originY = place.at(1);
            particle.frame = 517;
            particle.delay = place.at(2);
            particle.countdown = place.at(3);
            particle.hidden = true;
        }
        skillStage=SkillStage::MonkFall;return;
    }
    if(skillStage==SkillStage::MonkFall){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame||p.motion)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}p.y+=6;if(p.y<p.originY)continue;p.y=p.originY;p.motion=1;sounded=true;
            if(!targetShake.active())targetShake.begin(view.defaultTargetShake);
            const auto& path = requiredTrajectory(effect.trajectory, "trajectory");
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 2, 2, 0, bool(p.countdown & 2), bool(p.countdown & 1));
            effectPathsRunning = true;
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any)skillStage=SkillStage::MonkPaths;
    }else if(skillStage==SkillStage::MonkPaths&&!effectPathsRunning){
        targetShake.requestStop();
        paletteFade.begin(51, std::vector<uint32_t>(13, 0xffffff), 8, 5);
        skillStage = SkillStage::MonkParticleWhite;
        return;
    }
    if(skillStage==SkillStage::MonkParticleWhite){
        if(paletteFade.active())return;
        paletteFade.begin(16, effect.brightColors, 8, 8);
        skillStage = SkillStage::MonkSceneWhite;
        return;
    }
    if(skillStage==SkillStage::MonkSceneWhite){
        if(paletteFade.active())return;
        fg.clear();
        for(unsigned i = 0; i < setup.clock.allyCount; ++i) {
            effectTint[i] = true;
            partyHidden[i] = false;
        }
        auto colors = std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48);
        colors.insert(colors.end(), view.partyBasePalette.begin(), view.partyBasePalette.end());

        paletteFade.begin(16,colors,8,8);skillStage=SkillStage::MonkRestore;return;
    }
    if(skillStage==SkillStage::MonkRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    if(family==Family::SkyFigure&&skillStage!=SkillStage::SkyDarken){
        bool any=false;for(unsigned i=1;i<=30;++i){auto& p=particles[i];if(!p.frame)continue;any=true;
            if(p.delay){if(--p.delay)continue;p.hidden=false;}p.y-=8;
            if(p.y <= 0) {
                if(skyTrailsClosing)
                    p.frame = 0;
                else
                    p.y = p.originY;
            }
        }
        if(skyTrailsClosing&&!any)pulseOn=true;
    }
    if(skillStage==SkillStage::SkyDarken){
        if(paletteFade.active())return;
        auto& main = particles[0];
        main.x = 200;
        main.y = -52;
        main.depth = 112;
        main.frame = 509;
        main.period = 1;
        for(unsigned group = 0; group < 10; ++group)
            for(unsigned copy = 0; copy < 3; ++copy) {
                const auto& place = effect.placements.at(group);
                auto& p = particles[1 + group * 3 + copy];
                p.x = place.at(0);
                p.y = p.depth = p.originY = place.at(1);
                p.frame = place.at(2) + copy;
                p.delay = 1 + group * 6 + copy * 6;
                p.hidden = true;
            }
        skillStage=SkillStage::SkyDescend;return;
    }
    if(skillStage==SkillStage::SkyDescend){
        auto& main = particles[0];
        if(--main.period) return;
        main.period = 2;
        if(++main.y < 64) return;
        main.y = 64;
        main.period = 1;
        main.countdown = 35;
        main.motion = 0;
        main.originX = 31;
        effectScenePalette = view.palette;
        windowFlash.begin();
        paletteFade.begin(16, effect.brightColors, 14, 8);
        skillStage = SkillStage::SkyRows;
        view.soundRequests.push_back(effectSound(effect.sound));
        return;
    }
    if(skillStage==SkillStage::SkyRows){
        auto& main=particles[0];if(!--main.period){
            if(!--main.countdown){main.frame=0;skillStage=SkillStage::SkyBrightenWait;return;}
            main.period = 4;
            const unsigned val = effect.rowPattern.at(main.motion++);
            if(fg.mode!=ForegroundLayer::Mode::SkyRows){fg.clear();fg.mode=ForegroundLayer::Mode::SkyRows;}
            fg.rowKeys[unsigned(main.originX)]="skill_69/row_"+std::to_string(val);
            main.originX=(main.originX+31)%32;
        }
        foregroundVertical=int16_t(uint16_t(foregroundVertical-2));return;
    }
    if(skillStage==SkillStage::SkyBrightenWait){
        if(paletteFade.active())return;
        setForegroundImage("skill_69/portrait",0,256);
        foregroundVertical = 0;
        effectTicks = 64;
        pulseCount = 0;
        pulseOn = false;
        skillStage = SkillStage::SkySlide;
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 8, 8);
        return;
    }
    if(skillStage==SkillStage::SkySlide){
        foregroundVertical=int16_t(uint16_t(foregroundVertical+12));if(--effectTicks)return;effectTicks=6;
        ++pulseCount;
        fg.clipLeft=pulseCount*8;fg.clipRight=(32-pulseCount)*8;
        if(pulseCount==16){fg.clear();skyTrailsClosing=true;skillStage=SkillStage::SkyTrails;}return;
    }
    if(skillStage==SkillStage::SkyTrails){
        if(!pulseOn)return;
        for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
        effectTicks=1;skillStage=SkillStage::SceneRebuild;return;
    }
    if(family==Family::RowStorm){
        if(rowShearActive)
            for(unsigned row = 0; row < 18; ++row)
                for(unsigned line = 0; line < 8; ++line)
                    foregroundWipe[row * 8 + line] =
                        uint16_t(foregroundWipe[row * 8 + line] + effect.rowDeltas.at(row));
        if(rowShearActive) {
            bool sounded = false;
            for(unsigned i = 0; i < 28; ++i) {
                auto& p = particles[i];
                if(p.frame && !p.delay && !p.period) {
                    p.period = 1;
                    sounded = true;
                }
            }
            if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        }
    }
    if(skillStage==SkillStage::StormDarken){
        if(paletteFade.active())return;
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i];
            p.x = 224;
            p.y = -52;
            p.depth = 144;
            p.frame = 500;
            const auto& path = effect.trajectories.at(i ? 1 : 0);
            EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
            p.path.begin(std::move(clip), 2, 2, uint8_t(1 + i * 10), true, false);
        }
        effectPathsRunning=true;skillStage=SkillStage::StormPaths;return;
    }
    if(skillStage==SkillStage::StormPaths){
        if(effectPathsRunning)return;
        setForegroundImage("skill_68/middle");effectTicks=15;pulseCount=2;skillStage=SkillStage::StormRow;
    }
    if(skillStage==SkillStage::StormRow){
        fg.clipLeft=effectTicks*8;fg.clipRight=(effectTicks+pulseCount)*8;
        pulseCount+=2;
        if(effectTicks--==0){
            fg.fillRightSolid=true;fg.rightSolidKey="skill_68/solid";
            effectTicks = 71;
            auto colors = effect.brightColors;
            colors.resize(32);
            paletteFade.begin(16, colors, 9, 8);
            skillStage = SkillStage::StormReveal;
        }return;
    }
    if(skillStage==SkillStage::StormReveal){
        foregroundWipe[effectTicks]=foregroundWipe[143-effectTicks]=256;
        if(effectTicks-- == 0) {
            for(unsigned i = 48; i < 64; ++i) view.palette[i] = 0xffffff;
            skillStage = SkillStage::StormBrightenWait;
        }
        return;
    }
    if(skillStage==SkillStage::StormBrightenWait){
        if(paletteFade.active())return;
        setForegroundImage("skill_68/field");
        foregroundWipe={};rowShearActive=true;
        const auto& formPal = *view.art->summonForm(effectSkill);
        for(unsigned i = 0; i < 13; ++i) view.palette[19 + i] = effectSummonPrepared ? formPal[i] : effect.palette[i];
        particles = {};
        for(unsigned i = 0; i < 28; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.angle = place.at(2);
            p.delay = place.at(3);
            p.active = true;
            p.hidden = true;
            const auto& first = effect.animations.at(p.angle).frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning = true;
        effectTicks = 96;
        skillStage = SkillStage::StormField;
        paletteFade.begin(32, std::vector<uint32_t>(effectScenePalette.begin() + 32, effectScenePalette.end()), 2, 8);
    }else if(skillStage==SkillStage::StormField&&!paletteFade.active()){
        // The pulse retains these thirteen colors for the next effect too.
        // Loading a summon palette does not overwrite that retained history.
        for(unsigned i=0;i<13;++i)effectRestoreColors[i]=view.palette[51+i];
        palettePulse.begin(51, std::vector<uint32_t>(13, 0xffffff), 1, 6, 6);
        skillStage = SkillStage::StormPulse;
    }else if(skillStage==SkillStage::StormPulse){
        if(!--effectTicks){palettePulse.requestStop();skillStage=SkillStage::StormPulseStop;}
    }else if(skillStage==SkillStage::StormPulseStop&&!palettePulse.active()){
        skillStage = SkillStage::StormWhiteExit;
        paletteFade.begin(16, effect.brightColors, 10, 8);
    }else if(skillStage==SkillStage::StormWhiteExit&&!paletteFade.active()&&!effectSpritesRunning){
        fg.clear();foregroundWipe={};rowShearActive=false;effectTint={};partyHidden={};skillStage=SkillStage::StormRestore;
        paletteFade.begin(16, std::vector<uint32_t>(effectBasePalette.begin() + 16, effectBasePalette.begin() + 48), 10,
                          8);
        return;
    }
    if(skillStage==SkillStage::StormRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::RockDarken){if(!paletteFade.active())skillStage=SkillStage::RockMoving;return;}
    if(skillStage==SkillStage::RockMoving){
        unsigned finished=0;bool sounded=false;
        for(unsigned i=0;i<8;++i){auto& p=particles[i];
            if(p.motion==0){if(--p.period)continue;p.hidden=false;p.motion=1;p.line.begin(p.originX,p.originY,uint8_t(p.countdown),true);}
            if(p.motion==2){++finished;continue;}if(p.line.active())continue;
            p.motion = 2;
            p.active = true;
            p.index = 0;
            p.stopped = false;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            effectSpritesRunning = true;
            sounded = true;
            if(!targetShake.active())targetShake.begin(view.defaultTargetShake,uint8_t(5));
            for(unsigned copy = 0; copy < 4; ++copy) {
                const auto& place = effect.debris.at(copy);
                auto& debris = particles[8 + (7 - i) * 4 + copy];
                debris = {};
                debris.x = p.originX + place.at(0);
                debris.y = p.originY - 1 + place.at(1);
                debris.depth = p.originY - 1;
                debris.frame = 256 + place.at(2);
                debris.hidden = true;
                const auto& path = effect.trajectories.at(place.at(3));
                EffectPath::Clip clip{ path.steps, path.repeats, path.removes, path.blinkFrom };
                unsigned flags = place.at(4);
                debris.path.begin(std::move(clip),2,2,place.at(5),bool(flags&2),bool(flags&1));effectPathsRunning=true;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(finished==8)skillStage=SkillStage::RockWait;
    }else if(skillStage==SkillStage::RockWait&&!effectSpritesRunning&&!effectPathsRunning&&!targetShake.active()){
        skillStage = SkillStage::RockRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return;
    }
    if(skillStage==SkillStage::RockRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(family==Family::IceVeil&&backgroundScroll.active())backgroundScroll.step();
    if(skillStage==SkillStage::IceBrighten){
        if(paletteFade.active())return;
        view.backgroundOverrideKey="skill_67/reveal";
        backgroundRepeat=false;setForegroundImage("skill_67/solid",128,128);fg.tileRepeat=true;fg.invertClip=true;
        effectTicks=3;pulseCount=15;skillStage=SkillStage::IceReveal;return;
    }
    if(skillStage==SkillStage::IceReveal){
        if(--effectTicks)return;
        effectTicks=4;
        fg.clipLeft=pulseCount*8;fg.clipRight=(32-pulseCount)*8;
        if(pulseCount--==0){
            setForegroundImage("skill_67/veil");view.backgroundOverrideKey.clear();backgroundRepeat=true;effectScenePalette=effectBasePalette;fadeToSaved=true;
            skillStage = SkillStage::IceSavedTint;
            paletteFade.begin(17, effect.pinkColors, 1, 3);
        }return;
    }
    if(skillStage==SkillStage::IceSavedTint){
        if(paletteFade.active())return;
        fadeToSaved = false;
        effectTicks = 58;
        skillStage = SkillStage::IceWait;
        backgroundScroll.begin(effect.lineScroll);
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.begin() + 48),
                          6, 8);
        return;
    }
    if(skillStage==SkillStage::IceWait){
        if(--effectTicks)return;
        skillStage = SkillStage::IceCover;
        effectTicks = 0;
        paletteFade.begin(51, std::vector<uint32_t>(13, 0xffffff), 8, 8);
        return;
    }
    if(skillStage==SkillStage::IceCover){
        foregroundWipe[effectTicks]=foregroundWipe[143-effectTicks]=256;
        if(++effectTicks==72){
            fg.clear();
            const auto& formPal = *view.art->summonForm(effectSkill);
            for(unsigned i = 0; i < 13; ++i)
                view.palette[51 + i] = effectSummonPrepared ? formPal[i] : effect.palette[i];
            for(unsigned i = 0; i < 20; ++i) {
                const auto& place = effect.placements.at(i);
                auto& p = particles[i];
                p.x = place.at(0);
                p.depth = p.originY = place.at(1);
                p.y = 16;
                p.frame = 493;
                p.delay = place.at(2);
                p.hidden = true;
            }
            skillStage=SkillStage::IceFall;
        }return;
    }
    if(skillStage==SkillStage::IceFall){
        unsigned lastActive=0;bool sounded=false;
        for(unsigned i=0;i<20;++i){auto& p=particles[i];lastActive=0;if(p.motion)continue;lastActive=255;
            if(p.delay){if(!--p.delay)p.hidden=false;continue;}
            p.y += 16;
            if(p.y < p.originY) continue;
            p.y = p.originY;
            p.motion = 1;
            p.active = true;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            auto& splash = particles[39 - i];
            splash.x = p.x;
            splash.y = p.y;
            splash.depth = p.depth + 1;
            splash.active = true;
            const auto& clip = effect.splashAnimation->frames.at(0);
            splash.frame = clip.frame;
            splash.ticks = clip.ticks;
            if(!targetShake.active())targetShake.begin(view.defaultTargetShake);
            sounded=true;effectSpritesRunning=true;lastActive=((19-i)*48)&255;
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!lastActive)skillStage=SkillStage::IceFinish;
    }else if(skillStage==SkillStage::IceFinish&&!effectSpritesRunning){
        targetShake.requestStop();
        if(!effectAnchorX) {
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
            return;
        }
        backgroundScroll.clear();
        foregroundWipe = {};
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          3);
        return;
    }
    if(skillStage==SkillStage::PortraitDarken){
        if(paletteFade.active())return;
        setForegroundImage("skill_66/portrait");
        skillStage = SkillStage::PortraitReveal;
        paletteFade.begin(51, effect.revealColors, 10, 8);
        return;
    }
    if(skillStage==SkillStage::PortraitReveal){
        if(paletteFade.active())return;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = place.at(0);
            p.y = p.depth = place.at(1);
            p.delay = place.at(2);
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning=true;targetShake.begin(view.defaultTargetShake);skillStage=SkillStage::PortraitImpacts;
    }else if(skillStage==SkillStage::PortraitImpacts){
        bool sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;sounded=true;}}
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!effectSpritesRunning){targetShake.requestStop();skillStage=SkillStage::PortraitSlide;effectTicks=9;pulseCount=0;return;}
    }else if(skillStage==SkillStage::PortraitSlide){
        pulseCount+=8;foregroundWipe.fill(int(pulseCount));
        if(!--effectTicks) {
            fg.clear();
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
        }
        return;
    }
    if(skillStage==SkillStage::SceneDarken){
        if(paletteFade.active())return;
        setForegroundImage("skill_65/curtain");effectTicks=0;skillStage=SkillStage::SceneReveal;return;
    }
    if(skillStage==SkillStage::SceneReveal){
        foregroundWipe[8+effectTicks]=foregroundWipe[8+127-effectTicks]=256;effectTicks+=2;
        if(effectTicks==128){effectTicks=16;skillStage=SkillStage::SceneWait;}return;
    }
    if(skillStage==SkillStage::SceneWait){
        if(--effectTicks)return;
        for(unsigned i=0;i<16;++i)effectRestoreColors[i]=effectBasePalette[16+i];
        effectScenePalette=view.palette;if(effectSummonPrepared)for(unsigned i=0;i<16;++i)effectScenePalette[48+i]=preparedEffectPalette[i];
        skillStage = SkillStage::SceneBrighten;
        paletteFade.begin(16, effect.brightColors, 6, 8);
        return;
    }
    if(skillStage==SkillStage::SceneBrighten){
        if(paletteFade.active())return;
        fg.clear();foregroundWipe={};windowFlash.begin();
        targetShake.begin(view.defaultTargetShake);
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 11; ++i) {
            auto& p = particles[i];
            p.x = effect.placements.at(i).at(0);
            p.y = p.depth = effect.placements.at(i).at(1);
            p.delay = 24 + i * 10;
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning=true;effectTicks=20;pulseCount=0;pulseOn=false;skillStage=SkillStage::SceneFrames;
        paletteFade.begin(16, std::vector<uint32_t>(effectScenePalette.begin() + 16, effectScenePalette.end()), 3, 8);
    }else if(skillStage==SkillStage::SceneFrames){
        for(unsigned i = 0; i < 11; ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        }
        if(!pulseOn&&!paletteFade.active()){
            for(unsigned i=0;i<15;++i)effectRestoreColors[i]=view.palette[17+i];
            palettePulse.begin(17, std::vector<uint32_t>(15, 0xffffff), 1, 6, 6);
            pulseOn = true;
        }
        if(!--effectTicks){effectTicks=24;
            if(pulseCount==5){fg.clear();targetShake.requestStop();windowFlash.requestStop();palettePulse.requestStop();skillStage=SkillStage::SceneFinish;}
            else setForegroundImage("skill_65/scene_"+std::to_string(pulseCount++));
        }
    }else if(skillStage==SkillStage::SceneFinish&&!effectSpritesRunning&&!palettePulse.active()){
        if(!effectAnchorX) {
            for(unsigned i = 49; i < 64; ++i) view.palette[i] = 0xffffff;
            effectTicks = 1;
            skillStage = SkillStage::SceneRebuild;
            return;
        }
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          effect.restoreCycles);
        return;
    }
    if(skillStage==SkillStage::SceneRebuild){
        if(effectTicks==1){for(unsigned i=0;i<setup.clock.allyCount;++i){effectTint[i]=true;partyHidden[i]=false;}effectTicks=2;return;}
        if(effectTicks == 2) {
            paletteFade.begin(49, std::vector<uint32_t>(view.partyBasePalette.begin() + 1, view.partyBasePalette.end()),
                              3, 7);
            effectTicks = 3;
            return;
        }
        if(effectTicks==3){if(!paletteFade.active()){effectTint={};effectTicks=4;}return;}
        if(family==Family::IceVeil){backgroundScroll.clear();foregroundWipe={};}
        if(family==Family::SkyFigure)windowFlash.requestStop();
        skillStage = SkillStage::SceneRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                          effect.restoreDelay, effect.restoreCycles);
        return;
    }
    if(skillStage==SkillStage::SceneRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::DiveDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<16;++i)view.palette[48+i]=view.palette[i];
        effectTint[effectCaster]=true;effectDepth[effectCaster]=int(setup.y[effectCaster])+view.offsetY[effectCaster]+view.bounds(setup,effectCaster)[3];
        auto dark = effect.blackBackground;
        dark.resize(14);
        paletteFade.begin(50, dark, 3, 8);
        skillStage = SkillStage::DiveTint;
        return;
    }
    if(skillStage==SkillStage::DiveTint){if(paletteFade.active())return;skillStage=SkillStage::DiveRise;}
    if(skillStage==SkillStage::DiveRise){
        view.offsetY[effectCaster] -= 16;
        if(int(setup.y[effectCaster]) + view.offsetY[effectCaster] > -40) return;
        auto& p = particles[0];
        p.x = p.originX;
        p.y = 0;
        p.depth = p.originY;
        p.library = view.characterLibraries.at(effectCasterId);
        p.frame = requiredParty(*view.art, effectCasterId).diveFrames.at(0);
        // The source shares its retained restore colors with earlier effects.
        for(unsigned i=0;i<14;++i)view.palette[50+i]=effectRestoreColors[i];
        skillStage=SkillStage::DiveFall;return;
    }
    if(skillStage==SkillStage::DiveFall){
        auto& p=particles[0];p.y+=12;if(p.y<p.depth)return;p.y=p.depth;++p.frame;
        unsigned target=effectTargets.front();auto& clone=particles[1];clone.x=int(setup.x[target])+view.offsetX[target]+view.recoil[target];clone.y=int(setup.y[target])+view.offsetY[target];clone.depth=clone.y+view.bounds(setup,target)[3];clone.frame=view.frameIds[target];clone.library=view.frameLibraries[target];clone.recolor=true;clone.period=8;clone.countdown=16;
        for(unsigned i = 50; i < 64; ++i) view.palette[i] = 0x6d0000;
        targetShake.begin(view.defaultTargetShake, uint8_t(2));
        skillStage = SkillStage::DiveKnock;
        view.soundRequests.push_back(effectSound(effect.sound));
        return;
    }
    if(skillStage==SkillStage::DiveKnock){
        unsigned target=effectTargets.front();auto& clone=particles[1];
        if(clone.period){--clone.period;clone.x+=8;view.offsetX[target]-=8;return;}
        clone.x-=4;view.offsetX[target]+=4;if(--clone.countdown)return;
        particles[0].line.begin(effectAnchorX-16,int(setup.y[effectCaster])+effectAnchorY+40,8,false);effectLinesRunning=true;skillStage=SkillStage::DiveReturn;return;
    }
    if(skillStage==SkillStage::DiveReturn){
        if(effectLinesRunning)return;
        particles[0].frame=particles[1].frame=0;view.offsetY[effectCaster]=effectAnchorY;effectTint={};effectDepth={};
        skillStage = SkillStage::DiveRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return;
    }
    if(skillStage==SkillStage::DiveRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::SnowDarken||skillStage==SkillStage::SnowImpacts){
        if(!effectTicks){
            for(unsigned i = 0; i < 30; ++i) {
                const auto& place = effect.snowflakes.at(i);
                auto& p = particles[i];
                p.x = p.originX = place.at(0);
                p.y = p.originY = place.at(1);
                p.period = place.at(2);
                p.countdown = place.at(3);
                p.frame = 256 + place.at(4);
                p.delay = place.at(5);
                p.depth = 224;
                p.hidden = true;
            }
            effectTicks = 1;
        }else for(unsigned i=0;i<30;++i){auto& p=particles[i];if(p.delay){if(--p.delay)continue;p.hidden=false;}
            unsigned delta=p.period+p.motion;p.motion=delta&15;p.x=uint16_t(p.x+(delta>>4));
            if(p.x < 256) {
                p.y = uint16_t(p.y + p.countdown);
                if(p.y < 144) continue;
            }
            p.delay = (raster & 15) + 1;
            p.hidden = true;
            const auto& offset = effect.resetOffsets.at(p.delay);
            p.x = uint16_t(p.originX + offset.at(0));
            p.y = uint16_t(p.originY + offset.at(1));
        }
    }
    if(skillStage==SkillStage::SnowDarken){
        if(paletteFade.active())return;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 10; ++i) {
            auto& p = particles[30 + i];
            p.x = effectAnchorX + effect.placements.at(i).at(0);
            p.y = p.depth = effect.placements.at(i).at(1);
            p.delay = 1 + i * 12;
            p.hidden = true;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage=SkillStage::SnowImpacts;effectSpritesRunning=true;
    }else if(skillStage==SkillStage::SnowImpacts&&!effectSpritesRunning){
        for(unsigned i=0;i<30;++i)particles[i]={};
        for(unsigned i=0;i<15;++i)view.palette[33+i]=effectBasePalette[33+i];
        effectTint={};paletteFlash.clear();
        skillStage = SkillStage::SnowRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          3);
        return;
    }
    if(skillStage==SkillStage::SnowRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::WindDarken){
        if(paletteFade.active())return;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        for(unsigned i=20;i<effectTicks;++i)particles[i].frame=0x109;
        skillStage=SkillStage::WindTravel;
    }else if(skillStage==SkillStage::WindTravel||skillStage==SkillStage::WindHold){
        for(unsigned i = 0; i < 20; ++i) {
            auto& p = particles[i];
            if(p.delay) continue;
            p.x += effectAnchorX * int(p.period);
            if(effectAnchorX > 0 ? p.x >= 264 : p.x <= -8) p.x = effectAnchorX > 0 ? -8 : 264;
        }
        if(skillStage==SkillStage::WindTravel){
            bool any=false,sounded=false;for(unsigned i=20;i<effectTicks;++i){auto& p=particles[i];if(!p.frame)continue;any=true;
                if(p.period){if(--p.period)continue;p.hidden=false;sounded=true;}
                p.x+=effectAnchorX*12;if(!--p.countdown)p.frame=0;
            }
            if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
            if(!any){skillStage=SkillStage::WindHold;pulseCount=8;}
        }else if(!--pulseCount){
            particles = {};
            skillStage = SkillStage::WindRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return;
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
                const auto& offset = effect.targets.at(6 - i);
                p.line.begin(effectAnchorX + offset.at(0), effectAnchorY + offset.at(1), 8, true);
                p.depth = int(effectTicks);
                p.motion = 2;
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
                continue;
            }
            if(p.motion==2&&!p.line.active()){
                p.motion = 3;
                p.active = true;
                p.index = 0;
                p.stopped = false;
                const auto& first = effect.impactAnimation->frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                landed = true;
                effectSpritesRunning = true;
                if(!targetShake.active())targetShake.begin(view.defaultTargetShake,uint8_t(1));
            }
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any)skillStage=SkillStage::OrbsFinish;
    }else if(skillStage==SkillStage::OrbsFinish&&!effectSpritesRunning){
        skillStage = SkillStage::OrbsRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return;
    }
    if(skillStage==SkillStage::OrbsRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::FlareDarken){
        if(paletteFade.active())return;
        if(effectTicks){--effectTicks;return;}
        effectCasterHidden=true;skillStage=SkillStage::FlareWindup;
        const auto& hero = requiredParty(*view.art, effectCasterId).clips;
        auto& p=particles[0];
        p.x=int(setup.x[effectCaster])+view.offsetX[effectCaster]+view.recoil[effectCaster];
        p.y=int(setup.y[effectCaster])+view.offsetY[effectCaster];
        p.depth=p.y+view.bounds(setup,effectCaster)[3];
        const auto& first = hero.at("flare").frames.at(0);
        p.library = view.frameLibraries.at(effectCaster);
        p.active = true;
        p.frame = first.frame;
        p.ticks = first.ticks;
        effectSpritesRunning = true;
        view.soundRequests.push_back(effectSound(effect.sound));
    }else if(skillStage==SkillStage::FlareWindup&&!effectSpritesRunning){
        skillStage = SkillStage::FlareImpact;
        const auto& first = effect.animation.frames.at(0);
        int depth = particles[1].depth;
        for(unsigned i = 0; i < 5; ++i) {
            auto& p = particles[i + 1];
            p.x = effectAnchorX + effect.placements.at(i).at(0);
            p.y = effectAnchorY + effect.placements.at(i).at(1);
            p.depth = depth;
            p.delay = 1 + i * 4;
            p.hidden = true;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        effectSpritesRunning=true;
    }else if(skillStage==SkillStage::FlareImpact&&!effectSpritesRunning){
        particles[0].frame = 0;
        effectCasterHidden = false;
        skillStage = SkillStage::FlareRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          1);
        return;
    }
    if(skillStage==SkillStage::FlareRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::ShowerDarken){
        if(paletteFade.active())return;
        skillStage = SkillStage::ShowerRise;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 20; ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.x = effectAnchorX + place.at(0);
            p.y = p.depth = effectAnchorY;
            p.originX = place.at(1);
            p.delay = place.at(2);
            p.period = p.countdown = place.at(3);
            p.active = true;
            p.hidden = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
    }else if(skillStage==SkillStage::ShowerRise){
        bool any=false,sounded=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.hidden)continue;
            if(!p.originY){p.originY=1;sounded=true;}
            const auto& move = effect.motion.at(p.motion++);
            int dx = move.at(0), dy = int(int8_t(uint8_t(move.at(1) * 2)));
            if(!--p.countdown) {
                p.countdown = p.period;
                p.x += p.originX ? -dx : dx;
            }
            p.y += dy;
            if(p.y <= -48) {
                p.frame = 0;
                p.active = false;
            }
        }
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any){
            particles = {};
            for(unsigned i = 0; i < 20; ++i) {
                auto& p = particles[i];
                p.x = effect.impacts.at(i).at(0);
                p.depth = p.originY = effect.impacts.at(i).at(1);
                p.y = 0;
                p.frame = 0x18a;
                p.delay = 1 + i * 6;
                p.hidden = true;
            }
            skillStage=SkillStage::ShowerFall;targetShake.begin(view.defaultTargetShake);return;
        }
    }else if(skillStage==SkillStage::ShowerFall){
        bool any=false,landed=false;for(unsigned i=0;i<20;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.motion)continue;
            if(p.delay&&--p.delay)continue;
            p.hidden=false;p.y+=8;if(p.y<p.originY)continue;
            p.y = p.originY;
            p.motion = 1;
            p.active = true;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
            effectSpritesRunning = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.impactSound));
        if(!any)skillStage=SkillStage::ShowerFinish;
    }else if(skillStage==SkillStage::ShowerFinish&&!effectSpritesRunning){
        targetShake.requestStop();
        skillStage = SkillStage::ShowerRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return;
    }
    if(skillStage==SkillStage::ShowerRestore){if(!paletteFade.active()&&!targetShake.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::RiderDarken){
        if(paletteFade.active())return;
        particles[0].frame = 0x17d;
        skillStage = SkillStage::RiderBrighten;
        paletteFade.begin(51, effect.brightColors, 9, 8);
        return;
    }
    if(skillStage==SkillStage::RiderBrighten){if(paletteFade.active())return;skillStage=SkillStage::RiderExit;}
    if(skillStage==SkillStage::RiderExit){
        auto& p=particles[0];if(p.period){--p.period;++p.x;return;}
        p.x-=16;if(p.x>=0)return;p.x=0;++p.frame;p.y=p.depth=int(effectTicks);skillStage=SkillStage::RiderSweep;return;
    }
    if(skillStage==SkillStage::RiderSweep){
        auto& rider=particles[0];rider.x+=16;
        if(rider.x + 16 >= effectAnchorX) {
            if(!rider.motion){
                rider.motion = 1;
                const auto& first = effect.animation.frames.at(0);
                for(unsigned i = 0; i < 6; ++i) {
                    auto& p = particles[i + 1];
                    p.x = effectAnchorX + effect.placements.at(i).at(0);
                    p.y = effectAnchorY + effect.placements.at(i).at(1);
                    p.depth = int(effectTicks);
                    p.delay = 1 + i * 6;
                    p.hidden = true;
                    p.active = true;
                    p.frame = first.frame;
                    p.ticks = first.ticks;
                }
                effectSpritesRunning=true;
            }
            if(rider.x >= 240) {
                rider.frame = 0;
                skillStage = SkillStage::RiderImpacts;
            }
        }
    }else if(skillStage==SkillStage::RiderImpacts){
        bool sounded=false;for(unsigned i=1;i<=6;++i){auto& p=particles[i];if(p.frame&&!p.delay&&!p.period){p.period=1;sounded=true;}}
        if(sounded) view.soundRequests.push_back(effectSound(effect.sound));
        if(!effectSpritesRunning) {
            skillStage = SkillStage::RiderRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
            return;
        }
    }
    if(skillStage==SkillStage::RiderRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::FrostDarken){
        if(paletteFade.active())return;
        for(unsigned i=0;i<15;++i){effectRestoreColors[i]=view.palette[49+i];view.palette[49+i]=effectBasePalette[33+i];}
        effectTint[effectTargets.front()]=true;pulseCount=7;pulseOn=false;skillStage=SkillStage::FrostPulse;return;
    }
    if(skillStage==SkillStage::FrostPulse){
        if(paletteFade.active())return;
        if(!--pulseCount){
            view.palette[49] = view.palette[50] = 0;
            for(unsigned i = 0; i < 13; ++i) view.palette[51 + i] = effect.palette[i];
            effectTint = {};
            auto& p = particles[0];
            p.x = effectAnchorX;
            p.y = effectAnchorY;
            p.depth = int(effectTicks);
            p.frame = effect.frame;
            p.period = 32;
            p.countdown = 16;
            view.soundRequests.push_back(effectSound(effect.sound));
            skillStage = SkillStage::FrostHold;
        } else {
            pulseOn = !pulseOn;
            paletteFade.begin(
                50,
                pulseOn ? effect.pulseColors
                        : std::vector<uint32_t>(effectBasePalette.begin() + 34, effectBasePalette.begin() + 48),
                2, 7);
        }
        return;
    }
    if(skillStage==SkillStage::FrostHold){
        auto& p=particles[0];if(p.period&&--p.period)return;
        if(!--p.countdown) {
            p.frame = 0;
            skillStage = SkillStage::FrostRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        } else if(flickerEnabled)
            p.hidden = !p.hidden;
        return;
    }
    if(skillStage==SkillStage::FrostRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::DrainDarken){
        if(paletteFade.active())return;
        effectTint[effectCaster]=effectTint[effectTargets.front()]=true;
        paletteFlash.begin(effect.flashColors, true);
        effectTicks=16;skillStage=SkillStage::DrainWait;return;
    }
    if(skillStage==SkillStage::DrainWait){
        if(--effectTicks)return;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < 3; ++i) {
            auto& p = particles[i * 5];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage=SkillStage::DrainStreams;
    }else if(skillStage==SkillStage::DrainStreams){
        unsigned finished=0;
        for(unsigned i=0;i<3;++i){auto& p=particles[i*5];if(p.delay)continue;
            if(!p.motion) {
                p.motion = 1;
                p.line.begin(effectAnchorX, effectAnchorY, 6, false);
                view.soundRequests.push_back(effectSound(effect.sound));
            } else if(!p.line.active())
                ++finished;
            else {
                for(unsigned tail=4;tail>0;--tail){particles[i*5+tail]=particles[i*5+tail-1];particles[i*5+tail].line.clear();}
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.index = 0;
                p.stopped = false;
                p.blink = false;
                p.frame = first.frame;
                p.ticks = first.ticks;
                effectSpritesRunning = true;
            }
        }
        if(finished==3)skillStage=SkillStage::DrainFinish;
    }else if(skillStage==SkillStage::DrainFinish){
        if(!effectSpritesRunning){effectTicks=8;skillStage=SkillStage::DrainHold;return;}
    }
    if(skillStage==SkillStage::DrainHold){
        if(--effectTicks)return;
        effectTint={};paletteFlash.clear();skillStage=SkillStage::DrainRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 3,
                          2);
        return;
    }
    if(skillStage==SkillStage::DrainRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::InspectDarken){if(!paletteFade.active())skillStage=SkillStage::InspectClones;return;}
    if(skillStage==SkillStage::InspectClones){
        bool any=false;for(auto& p:particles){if(!p.frame)continue;any=true;
            if(p.delay) {
                if(--p.delay) continue;
                p.hidden = false;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
            if(!--p.countdown)p.frame=0;
        }
        if(!any)skillStage=SkillStage::InspectInfo;
        return;
    }
    if(skillStage==SkillStage::InspectInfo){inspectPanel(setup,effect);effectTicks=96;skillStage=SkillStage::InspectWait;return;}
    if(skillStage == SkillStage::InspectWait) {
        if(!--effectTicks) {
            fg.clear();
            skillStage = SkillStage::InspectRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
        }
        return;
    }
    if(skillStage==SkillStage::InspectRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(family==Family::PoisonMist)foregroundScroll.step();
    if(skillStage==SkillStage::PoisonDarken){
        if(paletteFade.active())return;
        setForegroundImage("skill_25/overlay");
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        skillStage = SkillStage::PoisonParticles;
        paletteFade.begin(51, paletteWords(effect.palette), 6, 8);
    }else if(skillStage==SkillStage::PoisonParticles){
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!paletteFade.active() && !effectSpritesRunning) {
            auto colors = effect.blackBackground;
            colors.resize(13);
            skillStage = SkillStage::PoisonFadeSprites;
            paletteFade.begin(51, colors, 3, 8);
            return;
        }
    }
    if(skillStage==SkillStage::PoisonFadeSprites){
        if(!paletteFade.active()) {
            fg.clear();
            foregroundScroll.clear();
            foregroundWipe = {};
            foregroundVertical = 0;
            backgroundColumns = {};
            columnScrollActive = false;
            skyTrailsClosing = false;
            windowFlash.clear();
            lineReveal.clear();
            skillStage = SkillStage::PoisonRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 8);
        }
        return;
    }
    if(skillStage==SkillStage::PoisonRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::QuakeDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::QuakeShake;
        targetShake.begin(view.defaultTargetShake, uint8_t(effect.cycles));
        view.soundRequests.push_back(effectSound(effect.sound));
        return;
    }
    if(skillStage==SkillStage::QuakeShake){
        if(!targetShake.active()) {
            skillStage = SkillStage::QuakeRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        }
        return;
    }
    if(skillStage==SkillStage::QuakeRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::SparksStart){
        skillStage=SkillStage::SparksFall;
        if(const auto sound = effectSound(effect.sound); sound != PsgCommand{}) view.soundRequests.push_back(sound);
        if(effect.group) targetShake.begin(view.defaultTargetShake);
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
                const auto& first = effect.animation.frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
                landed = true;
            }else if(p.frame>=217)p.y-=3;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.impactSound));
        if(!any) {
            const bool group = effect.group;
            if(group) targetShake.requestStop();
            skillStage = SkillStage::SparksRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              group ? 5 : 4, group ? 3 : 2);
            return;
        }
    }
    if(skillStage==SkillStage::SparksRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::TempestDarken){
        if(paletteFade.active())return;
        skillStage = SkillStage::TempestAnimation;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        targetShake.begin(view.defaultTargetShake);
        for(unsigned i=0;i<15;++i)effectRestoreColors[i]=view.palette[17+i];
        palettePulse.begin(17, effect.pulseColors, 2, 4, 3);
        if(const auto sound = effectSound(effect.startSound); sound != PsgCommand{})
            view.soundRequests.push_back(sound);
    }else if(skillStage==SkillStage::TempestAnimation){
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!effectSpritesRunning){targetShake.requestStop();palettePulse.requestStop();skillStage=SkillStage::TempestWait;return;}
    }
    if(skillStage==SkillStage::TempestWait){
        if(!palettePulse.active()) {
            skillStage = SkillStage::TempestRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              5, 3);
        }
        return;
    }
    if(skillStage==SkillStage::TempestRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::ChargedDarken){
        if(paletteFade.active())return;
        effectCasterHidden=true;skillStage=SkillStage::ChargedWindup;
        const auto& hero = requiredParty(*view.art, effectCasterId).clips;
        auto& p = particles[0];
        const auto& first = hero.at("charged").frames.at(0);
        p.library = view.frameLibraries.at(effectCaster);
        p.active = true;
        p.frame = first.frame;
        p.ticks = first.ticks;
    }else if(skillStage==SkillStage::ChargedWindup&&!effectSpritesRunning){
        if(family==Family::ChargedGroup){
            skillStage=SkillStage::ChargedGroupTravel;auto b=view.bounds(setup,effectCaster);auto& hero=particles[0];
            int cx=hero.x+b[2]/2,cy=hero.y+b[3]/2,depth=hero.y+((b[3]+2)&255);
            for(unsigned i=0;i<effectTargets.size();++i){unsigned target=effectTargets[i];auto targetBox=view.bounds(setup,target);auto& p=particles[i+1];p={};p.x=cx;p.y=p.depth=depth;
                p.originX=int(setup.x[target])+view.offsetX[target]+view.recoil[target]+targetBox[2]/2;p.originY=int(setup.y[target])+view.offsetY[target]+((targetBox[3]+2)&255);
                const auto& first = effect.animation.frames.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
                p.line.begin(p.originX, p.originY, 4, false);
            }
            for(unsigned i = 0; i < 5; ++i) {
                auto& p = particles[i + 5];
                p = {};
                p.x = cx + effect.placements.at(i).at(0);
                p.y = cy + effect.placements.at(i).at(1);
                p.depth = depth;
                p.delay = 1 + i * 5;
                p.hidden = true;
                p.active = true;
                const auto& first = effect.auraAnimation->frames.at(0);
                p.frame = first.frame;
                p.ticks = first.ticks;
            }
            effectLinesRunning=effectSpritesRunning=true;
        }else {
            skillStage = SkillStage::ChargedTravel;
            auto& p = particles[1];
            p.active = true;
            p.stopped = false;
            p.index = 0;
            const auto& first = effect.animation.frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            p.line.begin(p.originX, p.originY, 4, effect.fixedDepth);
            effectLinesRunning = effectSpritesRunning = true;
        }
    }else if(skillStage==SkillStage::ChargedTravel&&!effectLinesRunning){
        skillStage=SkillStage::ChargedImpact;effectSpritesRunning=true;
        const auto& first = effect.impactAnimation->frames.at(0);
        if(effect.fixedDepth) {
            const int x=particles[1].originX,y=particles[1].originY,depth=particles[1].depth;
            for(unsigned i = 0; i < 5; ++i) {
                const auto& place = effect.placements.at(i);
                auto& p = particles[i + 1];
                p = {};
                p.x = x + place.at(1);
                p.y = y + place.at(2);
                p.depth = depth;
                p.delay = place.at(0);
                p.active = true;
                p.frame = first.frame;
                p.ticks = first.ticks;
            }
        } else {
            auto& p = particles[1];
            p.index = 0;
            p.stopped = false;
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
            view.soundRequests.push_back(effectSound(effect.sound));
        }
    }else if(skillStage==SkillStage::ChargedImpact){
        if(effect.fixedDepth)
            for(unsigned i = 1; i <= 5; ++i) {
                auto& p = particles[i];
                if(p.frame && !p.delay && !p.period) {
                    p.period = 1;
                    view.soundRequests.push_back(effectSound(effect.sound));
                }
            }
        if(!effectSpritesRunning) {
            effectCasterHidden = false;
            particles[0].frame = 0;
            skillStage = SkillStage::ChargedRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              1, 2);
            return;
        }
    }
    if(skillStage==SkillStage::ChargedGroupTravel){
        bool waiting=false,landed=false;
        for(unsigned i=0;i<effectTargets.size();++i){auto& p=particles[i+1];if(p.motion)continue;waiting=true;if(p.line.active())continue;
            p.motion = 1;
            p.active = true;
            p.stopped = false;
            p.index = 0;
            p.blink = false;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
            effectSpritesRunning = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!waiting)skillStage=SkillStage::ChargedGroupWait;
    }else if(skillStage==SkillStage::ChargedGroupWait&&!effectSpritesRunning){
        effectCasterHidden = false;
        particles[0].frame = 0;
        skillStage = SkillStage::ChargedRestore;
        paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32), 1,
                          3);
        return;
    }
    if(skillStage==SkillStage::ChargedRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::VolleyDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::VolleyAnimation;
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            const auto& first = effect.animations.at(i & 1).frames.at(0);
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
    }else if(skillStage==SkillStage::VolleyAnimation){
        bool any=false,landed=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;if(p.active)continue;
            if(p.motion==0){p.motion=1;p.frame=p.frame==0x10b?0x10f:0x111;p.line.begin(p.originX,p.originY,7,true);effectLinesRunning=true;continue;}
            if(p.motion==1){if(p.line.active())continue;p.motion=2;++p.frame;landed=true;
                if(!targetShake.active())targetShake.begin(view.defaultTargetShake,uint8_t(1));
                p.period=24;p.countdown=16;continue;}
            if(p.period){--p.period;continue;}if(!--p.countdown)p.frame=0;else if(flickerEnabled)p.hidden=!p.hidden;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            skillStage = SkillStage::VolleyRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return;
        }
    }
    if(skillStage==SkillStage::VolleyRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::UtilityDarken){
        if(paletteFade.active())return;
        skillStage = SkillStage::UtilityOrbit;
        bool down = effect.mode == 0;
        auto& center=particles[0];center.active=true;center.x=effectAnchorX;center.y=effectAnchorY;
        const auto& first = effect.animation.frames.at(0);
        center.frame = first.frame;
        center.ticks = first.ticks;
        auto& carrier = particles[1];
        carrier.active = true;
        carrier.x = effectAnchorX;
        carrier.y = down ? -12 : effectAnchorY;
        carrier.originY = down ? effectAnchorY : -12;
        carrier.frame = effect.carrierAnimation->frames.at(0).frame;
        carrier.ticks = effect.carrierAnimation->frames.at(0).ticks;
        carrier.countdown = 10;
        for(unsigned i = 0; i < 2; ++i) {
            auto& p = particles[i + 2];
            p.frame = effect.orbitFrames.at(i);
            p.x = effectAnchorX + (i ? -20 : 20);
            p.y = carrier.y;
            p.angle = uint16_t(i ? 180 : 0);
        }
    }else if(skillStage==SkillStage::UtilityOrbit){
        auto& carrier = particles[1];
        bool up = effect.mode != 0;
        carrier.countdown=(carrier.countdown-1)&255;
        if(!carrier.countdown){carrier.countdown=2;carrier.y+=up?-1:1;
            if(up?carrier.originY>=carrier.y:carrier.originY<carrier.y){
                particles={};for(unsigned i=0;i<15;++i)view.palette[49+i]=view.palette[33+i];effectTint[effectTargets.front()]=true;pulseCount=7;pulseOn=false;
                skillStage = SkillStage::UtilityPulse;
                view.soundRequests.push_back(effectSound(effect.sound));
                return;
            }}
        for(unsigned i=0;i<2;++i){auto& p=particles[i+2];int angle=int(p.angle)+(i?-8:8);if(angle<0)angle+=360;else if(angle>=360)angle-=360;p.angle=uint16_t(angle);
            auto xy=originalEffectOrbit(view.orbitSine,p.angle,20);p.x=carrier.x+int(int16_t(xy[0]));p.y=carrier.y+int(int16_t(xy[1]));}
    }
    if(skillStage==SkillStage::UtilityPulse){
        if(paletteFade.active())return;
        if(!--pulseCount) {
            effectTint = {};
            skillStage = SkillStage::UtilityRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              2, 2);
        } else {
            pulseOn = !pulseOn;
            paletteFade.begin(
                50,
                pulseOn ? effect.pulseColors
                        : std::vector<uint32_t>(effectBasePalette.begin() + 34, effectBasePalette.begin() + 48),
                2, 7);
        }
        return;
    }
    if(skillStage==SkillStage::UtilityRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::MeteorDarken||skillStage==SkillStage::FallDarken||skillStage==SkillStage::SmokeDarken){
        if(paletteFade.active())return;
        bool falling=skillStage==SkillStage::FallDarken,smoke=skillStage==SkillStage::SmokeDarken;skillStage=falling?SkillStage::FallAnimation:smoke?SkillStage::SmokeAnimation:SkillStage::MeteorAnimation;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        if(!smoke)targetShake.begin(view.defaultTargetShake);
    }else if(skillStage==SkillStage::MeteorAnimation||skillStage==SkillStage::SmokeAnimation){
        for(auto& p : particles)
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        if(!effectSpritesRunning) {
            bool smoke = skillStage == SkillStage::SmokeAnimation;
            if(!smoke) targetShake.requestStop();
            skillStage = smoke ? SkillStage::SmokeRestore : SkillStage::MeteorRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, smoke ? 3 : 1);
            return;
        }
    }else if(skillStage==SkillStage::FallAnimation){
        bool any=false,landed=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;if(p.motion||p.delay)continue;
            p.y+=6;if(p.originY>p.y)continue;
            p.y = p.originY;
            p.motion = 1;
            p.index = 0;
            p.stopped = false;
            p.active = true;
            const auto& first = effect.impactAnimation->frames.at(0);
            p.frame = first.frame;
            p.ticks = first.ticks;
            landed = true;
        }
        if(landed) view.soundRequests.push_back(effectSound(effect.sound));
        if(!any) {
            targetShake.requestStop();
            skillStage = SkillStage::FallRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return;
        }
    }
    if(skillStage==SkillStage::MeteorRestore||skillStage==SkillStage::FallRestore||skillStage==SkillStage::SmokeRestore){if(!paletteFade.active()&&(skillStage!=SkillStage::FallRestore||!targetShake.active()))skillEffectRunning=false;return;}
    if(skillStage==SkillStage::GustDarken){
        if(paletteFade.active())return;
        skillStage = SkillStage::GustMotion;
        paletteFlash.begin(effect.flashColors, true);
        for(unsigned i = 0; i < effect.placements.size(); ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i];
            p.frame = effect.frame;
            p.x = effectAnchorX;
            p.y = p.depth = place.at(1);
            p.delay = place.at(0);
            p.motion = 16;
            p.countdown = 5;
        }
        return;
    }
    if(skillStage==SkillStage::GustMotion){
        bool any=false;
        for(auto& p:particles){if(!p.frame)continue;any=true;
            if(p.delay) {
                if(--p.delay) continue;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
            if(p.motion) {
                --p.motion;
                p.x += effectAnchorX == -16 ? 8 : -8;
            } else if(!--p.countdown)
                p.frame = 0;
            else
                p.x += effectAnchorX == -16 ? 32 : -32;
        }
        if(!any) {
            paletteFlash.clear();
            skillStage = SkillStage::GustRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
        }
        return;
    }
    if(skillStage==SkillStage::GustRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::BurstDarken){
        if(family!=Family::RisingFlare&&paletteFade.active())return;
        skillStage=SkillStage::BurstAnimation;
        for(unsigned i = 0; i < effectTicks; ++i) {
            auto& p = particles[i];
            const auto& clip = !effect.animations.empty() ? effect.animations.at(i & 1) : effect.animation;
            const auto& first = clip.frames.at(0);
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        if(effect.delayedSoundLimit < 0) view.soundRequests.push_back(effectSound(effect.sound));
    }else if(skillStage==SkillStage::BurstAnimation){
        for(unsigned i = 0; i < (effect.delayedSoundLimit > 0 ? unsigned(effect.delayedSoundLimit) : 0u); ++i) {
            auto& p = particles[i];
            if(p.frame && !p.delay && !p.period) {
                p.period = 1;
                view.soundRequests.push_back(effectSound(effect.sound));
            }
        }
        bool finished=!effectSpritesRunning;
        if(effect.driftWhenBlink) {
            finished=true;for(auto& p:particles)if(p.frame){finished=false;if(p.blink)--p.y;}
        }
        if(finished) {
            skillStage = SkillStage::BurstRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, (effect.hasRestoreCycles ? effect.restoreCycles : uint8_t(2)));
            return;
        }
    }
    if(skillStage==SkillStage::BurstRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    bool newImpact=false;
    if(skillStage==SkillStage::ImpactDarken){
        if(paletteFade.active())return;
        skillStage = SkillStage::ImpactMotion;
        effectTicks = 0;
        newImpact = true;
        const auto& first = effect.animation.frames.at(0);
        for(unsigned i = 0; i < effectTargets.size(); ++i) {
            auto& p = particles[i];
            p.active = true;
            p.frame = first.frame;
            p.ticks = first.ticks;
        }
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage==SkillStage::ImpactMotion&&!newImpact){
        if(effectSpritesRunning) {
            const auto& path = effect.motionXY;
            const auto& delta = path.at(effectTicks++ % path.size());
            for(unsigned i = 0; i < effectTargets.size(); ++i) {
                particles[i].x += delta.at(0);
                particles[i].y += delta.at(1);
            }
        } else {
            skillStage = SkillStage::ImpactRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              5, 2);
            return;
        }
    }
    if(skillStage==SkillStage::ImpactRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    if(skillStage==SkillStage::Particles&&!effectSpritesRunning){skillEffectRunning=false;return;}
    advanceParticles();
}

void BattleView::EffectInstance::stepRecoveryOrbit(const CombatSetup&,uint8_t){
    const auto& effect=*definition;
    bool newOrbit=false;
    if(skillStage==SkillStage::ItemDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ItemOrbit;newOrbit=true;
        auto& center = particles[0];
        center.frame = effect.frame;
        center.x = effectAnchorX;
        center.y = center.depth = effectAnchorY;
        const auto& frames = effect.animation.frames;
        for(unsigned i = 0; i < effect.placements.size(); ++i) {
            const auto& place = effect.placements.at(i);
            auto& p = particles[i + 1];
            p.active = true;
            p.delay = place.at(3);
            p.hidden = true;
            p.x = p.originX = effectAnchorX + place.at(0);
            p.y = p.originY = effectAnchorY + place.at(1);
            p.depth = effectAnchorY + place.at(2);
            p.frame = frames.at(0).frame;
            p.ticks = frames.at(0).ticks;
        }
        paletteCycle.begin(52, 7, 1);
        view.soundRequests.push_back(effectSound(effect.sound));
    }
    if(skillStage==SkillStage::ItemOrbit&&!newOrbit){
        bool any=false;for(unsigned i=1;i<=7;++i){auto& p=particles[i];if(!p.frame)continue;any=true;if(p.delay)continue;
            auto xy=originalEffectOrbit(view.orbitSine,p.angle,8);p.x=p.originX+int(int16_t(xy[0]));p.y=p.originY+int(int16_t(xy[1]));p.angle=uint16_t(p.angle+30);}
        if(!any) {
            particles[0].frame = 0;
            paletteCycle.clear();
            skillStage = SkillStage::ItemRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 2);
            return;
        }
    }
    if(skillStage==SkillStage::ItemRestore){if(!paletteFade.active())skillEffectRunning=false;return;}
    advanceParticles();
}

void BattleView::EffectInstance::stepGroupHealing(const CombatSetup&,uint8_t){
    const auto& effect=*definition;
    if(skillStage==SkillStage::GroupFade){
        if(!paletteFade.active()){
            for(auto& particle:particles)particle.recolor=false;
            for(auto slot:effectTargets)effectTint[slot]=true;
            paletteFlash.begin(effect.flashColors);
            view.soundRequests.push_back(effectSound(effect.sound));
            skillStage = SkillStage::GroupFlash;
        }
        return;
    }
    if(skillStage==SkillStage::GroupFlash){
        if(!paletteFlash.active()){for(auto& particle:particles)particle.frame=0;effectTint={};skillEffectRunning=false;}return;
    }
}

void BattleView::EffectInstance::stepRevival(const CombatSetup&,uint8_t){
    const auto& effect=*definition;
    if(skillStage==SkillStage::ReviveDarken){
        if(paletteFade.active())return;
        skillStage=SkillStage::ReviveAnimation;auto& p=particles[0];p.active=true;p.x=effectAnchorX;p.y=p.depth=effectAnchorY;
        p.frame = effect.animation.frames.at(0).frame;
        p.ticks = effect.animation.frames.at(0).ticks;
        view.soundRequests.push_back(effectSound(effect.sound));
    }else if(skillStage==SkillStage::ReviveAnimation&&!effectSpritesRunning){
        for(unsigned i=0;i<16;++i)view.palette[48+i]=view.partyBasePalette[i];
        effectTint[effectTargets.front()]=true;pulseCount=9;pulseOn=false;skillStage=SkillStage::RevivePulse;return;
    }
    if(skillStage==SkillStage::RevivePulse){
        if(paletteFade.active())return;
        if(!--pulseCount) {
            skillStage = SkillStage::ReviveRestore;
            paletteFade.begin(17, std::vector<uint32_t>(effectBasePalette.begin() + 17, effectBasePalette.begin() + 32),
                              3, 4);
        } else {
            pulseOn = !pulseOn;
            paletteFade.begin(49, { effect.pulseColors.at(pulseOn ? 0 : 1) }, 1, 6);
        }
        return;
    }
    if(skillStage==SkillStage::ReviveRestore){if(!paletteFade.active()){effectTint={};skillEffectRunning=false;}return;}
    advanceParticles();
}

void BattleView::EffectInstance::stepParticles(const CombatSetup&,uint8_t){
    const auto& effect=*definition;
    const bool healing=family==Family::HealingMotes;
    const bool motionFrame=healing?(effectTicks++%2)==0:false;
    // The callback observes the previous frame's particle controller before animation advances.
    if(skillStage==SkillStage::Particles&&!effectSpritesRunning&&(!healing||motionFrame)){skillEffectRunning=false;return;}
    if(healing&&motionFrame){
        const auto& path = effect.motionY;
        for(unsigned i=0;i<particles.size();++i){auto& particle=particles[i];if(!particle.active||particle.delay)continue;
            if(particle.motion<17&&!--particle.countdown){particle.countdown=particle.period;particle.x+=(i&1)?1:-1;}
            const unsigned dy=path.at(particle.motion);
            if(dy){particle.y+=int(dy);++particle.motion;}else {particle.active=false;particle.frame=0;}
        }
    }
    advanceParticles();
}

void BattleView::EffectInstance::advanceParticles(){
    const auto& effect=*definition;
    bool active=false;
    for(unsigned particleIndex=0;particleIndex<particles.size();++particleIndex){auto& particle=particles[particleIndex];
        if(!particle.active)continue;
        active=true;
        if(particle.delay){if(--particle.delay)continue;particle.hidden=false;}
        if(particle.blink&&flickerEnabled)particle.hidden=!particle.hidden;
        const bool chargedGroup=skillStage==SkillStage::ChargedGroupTravel||skillStage==SkillStage::ChargedGroupWait;
        const BattleClip* clipPtr = nullptr;
        if(family == Family::RowStorm)
            clipPtr = &effect.animations.at(particle.angle);
        else if(family == Family::IceVeil && particleIndex >= 20)
            clipPtr = &requiredClip(effect.splashAnimation, "splash_animation");
        else if(skillStage == SkillStage::OrbsMotion || skillStage == SkillStage::OrbsFinish)
            clipPtr =
                particle.motion >= 3 ? &requiredClip(effect.impactAnimation, "impact_animation") : &effect.animation;
        else if(skillStage == SkillStage::FlareWindup)
            clipPtr = &requiredParty(*view.art, effectCasterId).clips.at("flare");
        else if(chargedGroup)
            clipPtr = particleIndex >= 5 ? &requiredClip(effect.auraAnimation, "aura_animation")
                                         : (particle.motion ? &requiredClip(effect.impactAnimation, "impact_animation")
                                                            : &effect.animation);
        else if(skillStage == SkillStage::ChargedWindup)
            clipPtr = &requiredParty(*view.art, effectCasterId).clips.at("charged");
        else if(skillStage == SkillStage::ChargedImpact || skillStage == SkillStage::ShowerFall ||
                skillStage == SkillStage::ShowerFinish)
            clipPtr = &requiredClip(effect.impactAnimation, "impact_animation");
        else if(skillStage == SkillStage::VolleyAnimation ||
                (skillStage == SkillStage::BurstAnimation && !effect.animations.empty()))
            clipPtr = &effect.animations.at(particleIndex & 1);
        else if(skillStage == SkillStage::UtilityOrbit && particleIndex == 1)
            clipPtr = &requiredClip(effect.carrierAnimation, "carrier_animation");
        else if(skillStage == SkillStage::FallAnimation && particle.motion)
            clipPtr = &requiredClip(effect.impactAnimation, "impact_animation");
        else
            clipPtr = &effect.animation;
        const auto& clip = *clipPtr;
        advanceBattleAnimation(clip,particle.index,particle.ticks,particle.frame,particle.stopped);
        const int blinkFrom = clip.blinkFrom;
        if(blinkFrom >= 0 && particle.index >= unsigned(blinkFrom)) particle.blink = true;
        if(particle.stopped) {
            particle.active = false;
            if(clip.terminal == 251) particle.frame = 0;
        }
    }
    if(!active)effectSpritesRunning=false;
}
}
