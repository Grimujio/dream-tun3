#include "tt/battle/session.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/render/interface_view.hpp"
#include "tt/ui/battle_interaction.hpp"
#include "tt/ui/battle_hud_model.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>

namespace {
void frame(const tt::fs::path& path,const std::vector<uint32_t>& pixels){
    if(pixels.size()!=320*224)throw std::runtime_error("Unexpected battle framebuffer");
    std::ofstream out(path,std::ios::binary);out<<"P6\n320 224\n255\n";
    for(auto pixel:pixels){const char rgb[]={char(pixel>>16),char(pixel>>8),char(pixel)};out.write(rgb,3);}
    if(!out)throw std::runtime_error("Cannot write battle sample");
}
}
int main(int argc,char** argv){try{
    if(argc!=3)throw std::runtime_error("Expected content and isolated test-output directory");
    const tt::fs::path output=tt::fs::absolute(tt::fs::u8path(argv[2]));
    bool isolated=false;for(const auto& part:output)if(part=="test-output")isolated=true;
    if(!isolated||tt::fs::exists(output))throw std::runtime_error("Use a fresh isolated test-output directory");
    tt::fs::create_directories(output);
    const tt::Content content(tt::fs::u8path(argv[1]));tt::OriginalCombatRules rules(content.combatCatalog());
    tt::InterfaceView interfaceView(content);
    tt::PartyRoster party(rules);tt::OriginalInventory inventory(content);
    tt::Json members=tt::Json::array();
    const std::array<unsigned,4> ids{1,2,3,8};
    for(unsigned index=0;index<ids.size();++index){
        const auto id=ids[index];party.recruit(id);auto character=rules.createCharacter(id,99);
        character.recoveryMeter=33;
        // Fixture-only knowledge spans all implemented skills across the party.
        character.tactics={};unsigned used=0;std::set<unsigned> learned;
        const auto learn=[&](unsigned skill){
            if(used<character.tactics.size()&&learned.insert(skill).second)character.tactics[used++]=uint8_t(skill);
        };
        learn(5);learn(13);
        const unsigned first=index==0?1:index==1?31:index==2?61:1;
        for(unsigned skill=first;skill<rules.definitions().skills.size()&&used<character.tactics.size();++skill){
            if(id==8&&skill==84)continue;
            if(rules.skill(skill).operation!=tt::SkillOperation::Unavailable)learn(skill);
        }
        for(unsigned skill=unsigned(rules.definitions().skills.size())-1;skill&&used<character.tactics.size();--skill)
            if(!(id==8&&skill==84)&&rules.skill(skill).operation!=tt::SkillOperation::Unavailable)learn(skill);
        for(unsigned field=0;field<4;++field){
            unsigned chosen=0,price=0;
            for(const auto& [item,definition]:inventory.items())
                if(inventory.eligible(id,field,item)&&definition.price>=price){
                    chosen=item;price=definition.price;
                }
            if(chosen){
                inventory.add(chosen);
                const auto entries=inventory.entries();auto found=std::find_if(entries.begin(),entries.end(),[chosen](const auto& entry){return entry.item==chosen;});
                const unsigned bag=found->slot;
                if(!inventory.changeEquipment(character,field,inventory.referenceAt(bag)))throw std::runtime_error("Fixture equipment rejected");
            }
        }
        party.replaceRecord(id,character);members.push_back(character);
    }
    party.setRear(8,true);
    tt::Json report={{"kind","constructed-max-level-final-battle"},{"natural_route",false},{"progress_injected",true},
        {"rules_modified",false},{"real_user_saves_used",false},{"content_id",tt::ResourceBundle(content.root).identity()},
        {"members",members},{"battles",tt::Json::array()},{"scope","Constructed battle/action rendering only; not a natural clear or complete ending verification"}};
    bool passed=true;
    for(unsigned kind:{73u,74u}){
        tt::BattleSession session(content);
        session.begin({ 1792, uint16_t(kind), ids, {} }, party, {}, &inventory);
        const tt::BattleInteraction controls(session);
        tt::LootProgress loot;
        std::set<std::string> signatures;std::map<int,unsigned> capturedPhases;
        std::map<unsigned,unsigned> capturedEffects;
        tt::Json captures=tt::Json::array(),commands=tt::Json::array();unsigned ticks=0;
        for(;ticks<60000&&session.runtime().phase!=tt::BattlePhase::Finished;++ticks){
            session.prepareLoot(loot);
            const auto& battle=session.runtime();
            const auto signature=tt::Json({int(battle.phase),battle.view.actorFrames(),battle.view.actorOffsetX(),battle.view.actorOffsetY(),
                battle.view.activeSkillEffect(),battle.actionsCompleted}).dump();
            const int phase=int(battle.phase);const unsigned budget=battle.phase==tt::BattlePhase::Running?112:8;
            const unsigned effect=battle.view.activeSkillEffect();
            const bool additionalEffect=effect&&capturedEffects[effect]<8&&ticks%8==0;
            if(additionalEffect||(capturedPhases[phase]<budget&&ticks%2==0&&signatures.insert(signature).second)){
                ++capturedPhases[phase];
                if(additionalEffect)++capturedEffects[effect];
                const auto name="battle-"+std::to_string(kind)+"-"+std::to_string(ticks)+".ppm";
                auto background=battle.render();
                frame(output/name,interfaceView.battle(tt::buildBattleHud(battle,controls.state()),background,false));captures.push_back({{"file",name},{"tick",ticks},{"phase",int(battle.phase)},
                    {"frame_ids",battle.view.actorFrames()},{"skill_effect",battle.view.activeSkillEffect()}});
            }
            unsigned target=4;while(target<8&&(!battle.state.units[target].active||!battle.state.units[target].hp||(battle.state.units[target].outOfFight())))++target;
            if(target<8)for(auto actor:battle.readyAllies()){
                bool selected=false;
                for(unsigned ally=0;ally<battle.state.clock.allyCount&&!selected;++ally){
                    const auto hp=battle.state.units[ally].hp,max=battle.state.party[ally].maxHp;
                    const unsigned skill=!hp?13:hp<max*3/5?5:0;
                    if(skill&&session.command({actor,tt::BattleSkill{tt::BattleSkillKind::Tactic,skill,ally}})){
                        commands.push_back({{"actor",actor},{"skill",skill},{"tick",ticks}});selected=true;
                    }
                }
                unsigned best=0,power=0;
                for(auto skill:battle.state.party[actor].tactics)if(skill){
                    const auto& row=rules.skill(skill);
                    if(row.operation==tt::SkillOperation::ElementalDamage&&row.offensivePower>power
                        &&row.mpCost<=battle.state.units[actor].mp){best=skill;power=row.offensivePower;}
                }
                if(!selected&&best&&session.command({actor,tt::BattleSkill{tt::BattleSkillKind::Tactic,best,target}})){
                    commands.push_back({{"actor",actor},{"skill",best},{"tick",ticks}});selected=true;
                }
                if(!selected)session.command({actor,tt::BattleAttack{target}});
            }
            session.step(ticks%17==0?tt::InputAction::Confirm:tt::InputActions{});
        }
        const auto& battle=session.runtime();const bool won=battle.phase==tt::BattlePhase::Finished&&battle.outcome==tt::BattlePhase::Victory;
        if(kind==73&&won&&battle.xpReward!=160600)throw std::runtime_error("Sima Shi and Sima Zhao did not award 160,600 combined XP");
        report["battles"].push_back({{"kind",kind},{"ticks",ticks},{"victory",won},
            {"actions_completed",battle.actionsCompleted},{"xp_reward",battle.xpReward},{"commands",commands},{"captures",captures}});passed=passed&&won;
        if(won)session.settle(party,&loot);
        // Restore only fixture health between independent final-phase samples.
        for(auto id:ids){auto record=party.character(id);record.hp=record.maxHp;record.mp=record.maxMp;party.replaceRecord(id,record);}
        std::cout<<"Final battle "<<kind<<": "<<(won?"victory":"incomplete")<<", "<<ticks<<" simulated frames\n";
    }
    report["passed"]=passed;std::ofstream out(output/"report.json");out<<report.dump(2)<<'\n';
    return passed?0:1;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
