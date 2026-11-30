#include "tt/original_combat.hpp"
#include "tt/core/content.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
namespace {void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}}
int main(int argc,char** argv){try{
    check(argc==2,"Expected current content");tt::Content content(tt::fs::u8path(argv[1]));
    // Explicit definition fixture: four identical enemies, prepared through the real domain path.
    auto fixture=std::make_shared<tt::OriginalCombatCatalog>(*content.combatCatalog());
    fixture->formationChoices[0]=0;
    fixture->enemies[0].level=40;
    fixture->formations.at(fixture->formationIndex.at({0,0})).members={
        {1,80,80,true},{1,112,104,false},{1,144,128,false},{1,176,152,false}
    };
    const tt::OriginalCombatRules rules(std::move(fixture));
    std::vector<tt::BattleParticipant> party;
    for(unsigned id=1;id<=4;++id)party.push_back({rules.createCharacter(id,40),id-1,false});
    const auto prepared=rules.prepareBattle(512,0,party,{});
    check(prepared.clock.allyCount==4&&prepared.clock.enemyCount==4,"Group fixture is not four versus four");
    for(bool targetAllies:{false,true})for(unsigned skill:{21u,22u,25u,26u,28u}){
        const std::vector<unsigned> targets=targetAllies?std::vector<unsigned>{0,1,2,3}:std::vector<unsigned>{4,5,6,7};
        const unsigned caster=targetAllies?4:0;unsigned mixed=0,successes=0;std::set<unsigned> durations;
        for(unsigned seed=0;seed<128;++seed){
            auto state=prepared,replay=prepared;const tt::CombatRandom random(uint16_t(seed*256+uint8_t(seed*7)));
            const auto startRandom=random.snapshot();
            const auto result=rules.resolveSkill(state,caster,skill,targets,random);
            const auto repeated=rules.resolveSkill(replay,caster,skill,targets,random);
            check(result.misses==repeated.misses,"Same cast seed changed misses");
            check(random.snapshot()==startRandom,"Status sampling advanced the combat stream");
            unsigned affected=0;
            for(auto target:targets){
                const auto& unit=state.units[target];const auto& again=replay.units[target];
                check(unit.ailment.kind()==again.ailment.kind()&&unit.ailment.turns()==again.ailment.turns(),"Same cast seed is not reproducible");
                if(unit.ailment.present()){
                    ++affected;++successes;
                    const bool halved=unit.ailment.has(tt::CombatStatus::Sleep)||unit.ailment.has(tt::CombatStatus::Silence);
                    check(unit.ailment.turns()>=(halved?1u:3u)&&unit.ailment.turns()<=(halved?10u:20u),"Status duration out of range");durations.insert(unit.ailment.turns());
                }
            }
            if(affected&&affected<targets.size())++mixed;
        }
        check(mixed>0,"Equal-level group status remains all-hit or all-miss");
        check(successes>0&&durations.size()>1,"Successful targets reused one frozen duration");
        std::cout<<"skill="<<skill<<" target_allies="<<targetAllies<<" mixed_casts="<<mixed<<"/128 duration_values="<<durations.size()<<'\n';
    }
    bool slept=false;
    for(unsigned seed=0;seed<128&&!slept;++seed){
        auto state=prepared;
        tt::BattleActions actions{};
        state.clock.markReady(0);
        check(state.clock.queueAlly(0,tt::BattleAttack{4},actions),"Could not queue the ally in the sleep fixture");
        const tt::CombatRandom random(uint16_t(seed*256+uint8_t(seed*7)));
        rules.resolveSkill(state,4,28,{0},random);
        auto& ally=state.units[0];
        slept=ally.ailment.has(tt::CombatStatus::Sleep);
        if(!slept)continue;
        check(!ally.canChoose()&&!ally.down()&&!state.clock.ready(0)&&!state.clock.queued(0)&&!state.clock.paused(0),
              "Sleep did not interrupt the queue or incorrectly removed the ally from battle");
        rules.resolveSkill(state,1,6,{0},random);
        check(ally.canChoose()&&!ally.ailment.present(),"Cure did not clear sleep and restore command eligibility");
        check(rules.settle(ally,&state.party[0],ally.hp,tt::CombatChange::DamageHp)&&ally.down()&&!ally.canChoose(),
              "Lethal damage did not mark the ally down");
        state.clock.remove(0);
        const auto revived=rules.resolveSkill(state,1,13,{0},random);
        check(!state.clock.paused(0)&&ally.canChoose()&&revived.changes.size()==1,"Revive did not restore clock eligibility");
    }
    check(slept,"Sleep fixture never hit");
    // Unbiased direct-percentage critical and hit rate verification (10,000 samples).
    {
        const tt::OriginalCombatRules liveRules(content.combatCatalog());
        const auto& cheZhouDef=liveRules.enemy(24);
        check(cheZhouDef.hitRate==100&&cheZhouDef.criticalRate==10,"Che Zhou direct hit/critical rate mismatch");
        tt::CombatUnit cheZhou;cheZhou.active=true;cheZhou.enemyId=24;cheZhou.hp=cheZhouDef.hp;cheZhou.maxHp=cheZhouDef.hp;
        tt::CombatRandom rng(0x1234);
        unsigned cheZhouHits=0,cheZhouCrits=0;
        for(unsigned i=0;i<10000;++i){
            rng.clockStep();
            tt::AttackScratch scratch;
            liveRules.enemyPower(cheZhou,25,rng.attack(),scratch);
            if(scratch.hit){++cheZhouHits;if(scratch.critical)++cheZhouCrits;}
        }
        const double cheZhouCritRate=double(cheZhouCrits)/double(cheZhouHits);
        check(cheZhouHits>8500&&cheZhouCritRate>=0.085&&cheZhouCritRate<=0.115,
              "Che Zhou actual critical rate diverged from nominal 10%");
        unsigned fiveCrits=0,bonusCrits=0,zeroCrits=0,fullCrits=0;
        for(unsigned i=0;i<10000;++i){
            rng.clockStep();
            fiveCrits+=rng.attack().critical(5,0);
            bonusCrits+=rng.attack().critical(10,35);
        }
        for(unsigned i=0;i<1000;++i){
            rng.clockStep();
            zeroCrits+=rng.attack().critical(0,0);
            fullCrits+=rng.attack().critical(100,0);
        }
        check(fiveCrits>=400&&fiveCrits<=600,"5% critical rate diverged");
        check(bonusCrits>=4350&&bonusCrits<=4650,"10%+35% critical rate diverged");
        check(zeroCrits==0&&fullCrits==1000,"0% or 100% critical boundary failed");
        std::cout<<"che_zhou_crit="<<cheZhouCrits<<"/"<<cheZhouHits<<" five_crit="<<fiveCrits
                 <<"/10000 bonus_crit="<<bonusCrits<<"/10000\n";
    }
    std::cout<<"PASS five statuses, direct percentage hit/critical distribution and deterministic replay\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
