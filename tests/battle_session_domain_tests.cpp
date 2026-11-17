#include "tt/battle/session.hpp"
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid battle transaction accepted");}
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected candidate content");tt::Content content(tt::fs::u8path(argv[1]));
    tt::OriginalCombatRules rules(content);tt::PartyRoster party(rules);
    party.recruit(1);party.recruit(8);party.recruit(2,tt::RecruitmentPlacement::OwnedOnly);party.setRear(8,true);
    party.setFormation({8,0,0,1,0,0,0,0});
    const auto original=party.encode();const tt::ReferenceRandom random{0,0};
    const std::vector<tt::BattleParticipant> participants{{party.character(8),0,true},{party.character(1),3,false}};
    const auto setup=rules.prepareBattle(512,0,participants,random,0);
    check(setup.clock.allyCount==2&&setup.persistentCharacterIds[0]==8&&setup.persistentCharacterIds[1]==1,"Preparation lost persistent identities across formation gaps");
    check(setup.x[0]==312&&setup.y[0]==160&&setup.x[1]==340&&setup.y[1]==232,"Formation placement or rear displacement changed");
    check(setup.party[0].id==rules.characterCatalog().at(8).battleRuleId&&setup.units[0].id==(rules.characterCatalog().at(8).battleActorId|128),"Persistent, rule and presentation identities were conflated");
    std::set<std::array<uint8_t,8>> openings;
    for(unsigned seed=0;seed<64;++seed){
        const tt::ReferenceRandom input{uint8_t(seed),uint8_t(seed*7)};
        const auto opening=rules.prepareBattle(512,0,participants,input,uint8_t(seed*3));
        unsigned fast=0;
        for(unsigned slot=0;slot<8;++slot){
            const auto& unit=opening.units[slot];const auto meter=opening.clock.meters[slot];
            if(unit.active&&unit.hp){check(meter>0&&meter<33,"Opening gauge is empty or already ready");if(unit.ally&&meter>=17)++fast;}
            else check(meter==0,"Inactive combatant received a gauge");
        }
        check(fast>=2,"Opening lacks two living allies above half");
        check(opening.clock.meters==rules.prepareBattle(512,0,participants,input,uint8_t(seed*3)).clock.meters,"Opening seed is not reproducible");
        openings.insert(opening.clock.meters);
    }
    check(openings.size()>32,"Opening gauges do not vary between encounters");
    auto wounded=participants;wounded[0].character.hp=0;
    const auto single=rules.prepareBattle(512,0,wounded,random,0);
    check(single.clock.meters[0]==0&&single.clock.meters[1]>=17,"Dead ally counted toward opening guarantee");
    auto invalid=participants;invalid[1].character=invalid[0].character;rejects([&]{rules.prepareBattle(512,0,invalid,random,0);});
    invalid=participants;invalid[1].formationPosition=0;rejects([&]{rules.prepareBattle(512,0,invalid,random,0);});
    invalid=participants;invalid[1].formationPosition=4;rejects([&]{rules.prepareBattle(512,0,invalid,random,0);});
    invalid=participants;std::swap(invalid[0],invalid[1]);rejects([&]{rules.prepareBattle(512,0,invalid,random,0);});
    rejects([&]{rules.prepareBattle(512,0,{},random,0);});
    tt::BattleSession battle(content);uint32_t gold=100;
    rejects([&]{battle.commit(party,gold);});
    rejects([&]{battle.beginScripted(512,0,party,{8,8,0,0},random,0);});
    rejects([&]{battle.beginScripted(512,0,party,{255,0,0,0},random,0);});
    check(party.encode()==original&&gold==100&&battle.runtime().phase==tt::BattlePhase::Inactive,"Rejected battle changed formal state");
    battle.begin(512,0,party,random,0);
    check(battle.runtime().state.persistentCharacterIds==setup.persistentCharacterIds,"Session preparation changed identity order");
    rejects([&]{battle.begin(512,0,party,random,0);});rejects([&]{battle.commit(party,gold);});
    unsigned frames=0;
    // A constructed encounter exercises the real runtime; no route or progress injection.
    for(;frames<30000&&battle.runtime().phase!=tt::BattlePhase::Finished&&battle.runtime().error.empty();++frames){
        const auto& runtime=battle.runtime();unsigned target=4;
        while(target<8&&(!runtime.state.units[target].active||!runtime.state.units[target].hp||(runtime.state.units[target].flags&64)))++target;
        if(target<8)for(auto actor:runtime.readyAllies())battle.command({actor,0,target,0});
        battle.step(frames%17==0?64:0);
    }
    check(battle.runtime().phase==tt::BattlePhase::Finished&&battle.runtime().error.empty(),"Constructed encounter did not finish");
    check(party.encode()==original&&gold==100,"Combat wrote through to the formal roster before commit");
    const auto baseline=party.snapshot();auto edited=party.character(2);edited.hp=edited.hp?edited.hp-1:1;party.replaceRecord(2,edited);
    const auto changed=party.encode();rejects([&]{battle.commit(party,gold);});
    check(party.encode()==changed&&gold==100,"Rejected commit published records or rewards");party.restore(baseline);
    const auto& result=battle.runtime();const auto expectedGold=result.outcome==tt::BattlePhase::Victory?std::min(9999999u,100u+result.goldReward):100u;
    battle.commit(party,gold);
    check(gold==expectedGold&&party.snapshot().formation==baseline.formation&&party.snapshot().owned==baseline.owned&&party.snapshot().rear==baseline.rear,"Commit changed formation, ownership, rear policy or rewards");
    for(unsigned index=0;index<result.state.clock.allyCount;++index){
        const auto id=result.state.persistentCharacterIds[index];auto record=result.state.party[index];record.id=uint8_t(id);
        check(tt::Json(party.character(id))==tt::Json(record),"Commit did not address participant by persistent identity");
    }
    check(tt::Json(party.character(2))==tt::Json(baseline.records.at(2)),"Commit changed a nonparticipant");
    const auto committed=party.encode();rejects([&]{battle.commit(party,gold);});check(party.encode()==committed&&gold==expectedGold,"Repeated commit duplicated rewards");
    std::cout<<"Battle domain checks passed; "<<frames<<" constructed encounter frames, no natural-route claim\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
