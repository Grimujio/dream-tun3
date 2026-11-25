#include "tt/core/content.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/original_battle.hpp"
#include "tt/original_inventory.hpp"
#include "inventory_fixture.hpp"
#include "tt/rules/combat_traits.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

tt::TraitDefinition trait(unsigned id,tt::TraitEvent event,tt::TraitEffectKind effect,
                          int primary=0,int secondary=0,uint8_t probability=100){
    tt::TraitDefinition definition;
    definition.id=uint16_t(id);
    definition.name="fixture trait";
    definition.description="battle trait architecture fixture";
    definition.event=event;
    definition.effect=effect;
    definition.primary=primary;
    definition.secondary=secondary;
    definition.probability=probability;
    return definition;
}

class InstantPlayback final : public tt::BattlePresentationDriver {
public:
    bool contact=true,complete=true;
    tt::BattleMotionProgress advanceMotion(tt::BattleMotion,const tt::CombatSetup&,unsigned) override{
        return tt::BattleMotionProgress::Complete;
    }
    tt::BattleFeedback feedback(tt::BattleCue cue,const tt::CombatSetup&,unsigned) const override{
        const bool reached=cue==tt::BattleCue::AttackContact?contact:
                           cue==tt::BattleCue::EffectsComplete?complete:true;
        return reached?tt::BattleFeedback::Reached:tt::BattleFeedback::Pending;
    }
};

struct BattleFixtureSetup {
    uint64_t enemyHp=1000000000;
    std::optional<uint64_t> allyHp;
    unsigned allyPeriod=0,allyDelay=0;
};

struct Harness {
    std::shared_ptr<tt::OriginalCombatCatalog> catalog;
    InstantPlayback playback;
    tt::OriginalBattle battle;
    tt::OriginalCombatRules rules;

    explicit Harness(const tt::Content& content,bool instant=true)
        :catalog(std::make_shared<tt::OriginalCombatCatalog>(*content.combatCatalog())),
         battle(content,instant?&playback:nullptr),rules(catalog){battle.rules=rules;}

    tt::OriginalCharacter character(unsigned id=1) const {
        auto result=battle.rules.createCharacter(id,99);
        result.tactics={1,30};
        for(unsigned slot=1;slot<result.equipment.size();++slot)result.equipment[slot]=0;
        result.maxHp=std::max<uint64_t>(result.maxHp,100000);
        result.maxMp=std::max<uint64_t>(result.maxMp,1000);
        result.hp=result.maxHp;
        result.mp=result.maxMp;
        return result;
    }
    void bind(unsigned characterId,std::array<uint16_t,tt::characterTraitCapacity> ids){
        catalog->characterTraits[characterId]={tt::CharacterTraitBinding{ids[0]},tt::CharacterTraitBinding{ids[1]}};
    }
    void makeDeterministic(uint64_t enemyHp){
        auto& accuracy=catalog->accuracy;
        for(auto* table:{&accuracy.hit,&accuracy.partyLevel,&accuracy.enemyLevel})
            for(auto& row:*table)std::fill(row.begin(),row.end(),1);
        for(auto& row:accuracy.critical)std::fill(row.begin(),row.end(),0);
        for(auto& enemy:catalog->enemies){
            enemy.attack=1;
            enemy.defense=0;
            enemy.level=1;
            enemy.element=0;
            enemy.hp=enemyHp;
            catalog->enemyDecisions.at(enemy.aiGroup).assign(20,tt::EnemyDecision::Attack);
        }
    }
    tt::CombatSetup prepare(const std::vector<tt::BattleParticipant>& source,uint32_t seed=0x5eed,
                            BattleFixtureSetup fixture={}){
        makeDeterministic(fixture.enemyHp);
        auto participants=source;
        if(fixture.allyHp)participants.front().character.hp=*fixture.allyHp;
        const auto random=tt::CombatRandom::fromRecordedState(seed,0);
        auto setup=battle.rules.prepareBattle(512,0,participants,random);
        if(fixture.allyPeriod){
            setup.clock.periods[0]=uint8_t(fixture.allyPeriod);
            setup.clock.delays[0]=uint8_t(fixture.allyDelay);
        }
        battle.beginPrepared(setup,random);
        return setup;
    }
    void doubleFormation(){
        for(auto& formation:catalog->formations){
            if(formation.kind!=0||formation.members.empty())continue;
            const auto member=formation.members.front();
            formation.members.assign(2,member);
        }
    }
    void singleFormation(){
        for(auto& formation:catalog->formations)
            if(formation.kind==0&&!formation.members.empty())
                formation.members.assign(1,formation.members.front());
    }
    void runOpening(){while(battle.phase==tt::BattlePhase::Opening)battle.step();}
    void pauseAll(){for(unsigned slot=0;slot<8;++slot)battle.state.clock.pause(slot);}
    void resume(unsigned slot){battle.state.clock.resume(slot);}
    void ready(unsigned slot){battle.state.clock.markReady(slot);}
    template<class Predicate>void run(Predicate finished,unsigned limit=4000,const char* message="Battle fixture timed out"){
        for(unsigned frame=0;frame<limit;++frame){
            if(finished())return;
            battle.step();
        }
        throw std::runtime_error(std::string(message)+"; phase="+std::to_string(unsigned(battle.phase))+
            ", stage="+std::to_string(unsigned(battle.actionStage()))+", completed="+std::to_string(battle.actionsCompleted)+
            ", ready0="+std::to_string(battle.state.clock.ready(0))+", queued0="+std::to_string(battle.state.clock.queued(0))+
            ", ranks="+std::to_string(battle.state.clock.queueRanks[0])+"/"+std::to_string(battle.state.clock.queueRanks[4])+
            ", hp4="+std::to_string(battle.state.units[4].hp)+", elapsed="+std::to_string(battle.elapsed)+
            ", paused0="+std::to_string(battle.state.clock.paused(0)));
    }
    void settle(unsigned frames=200){for(unsigned frame=0;frame<frames;++frame)battle.step();}
    void allyAttack(unsigned target=4){
        ready(0);
        check(battleCommand(0,target),"Could not queue fixture attack");
        run([&]{return battle.actionsCompleted>0;},4000,"Fixture attack timed out");
    }
    bool battleCommand(unsigned actor,unsigned target){
        return battle.command({actor,tt::BattleAttack{target}});
    }
    uint64_t enemyHp(unsigned slot=4) const {return battle.state.units.at(slot).hp;}
};

tt::Json snapshot(const tt::OriginalBattle& battle){
    tt::Json units=tt::Json::array(),meters=tt::Json::array();
    for(const auto& unit:battle.state.units)units.push_back({unit.hp,unit.mp,unit.active,unit.rear,
        unit.down(),unit.escaped(),unit.unavailable(),unsigned(unit.ailment.kind())});
    for(const auto& meter:battle.state.clock.meters)meters.push_back(meter);
    return {{"phase",unsigned(battle.phase)},{"completed",battle.actionsCompleted},{"elapsed",battle.elapsed},
        {"random",battle.random.snapshot()},{"units",units},{"meters",meters}};
}

void lockstepWithoutTraits(const tt::Content& content,unsigned level){
    Harness plain(content),augmented(content);
    augmented.catalog->traits.push_back(trait(9001,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,100));
    augmented.catalog->traits.push_back(trait(9002,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::CounterStrike));
    const tt::OriginalCharacter hero=plain.character();
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    const uint64_t enemyHp=level>99?1000000000000000ull:1000000000ull;
    const BattleFixtureSetup fixture{enemyHp};
    plain.prepare(participants,0x1234u+level,fixture);
    augmented.prepare(participants,0x1234u+level,fixture);
    check(plain.battle.state.unitTraits==decltype(plain.battle.state.unitTraits){}&&
          augmented.battle.state.unitTraits==decltype(augmented.battle.state.unitTraits){},
          "Unbound battle traits were activated for units");
    plain.runOpening();
    augmented.runOpening();
    plain.pauseAll();
    augmented.pauseAll();
    auto stepBoth=[&]{
        plain.battle.step();
        augmented.battle.step();
        check(tt::Json(snapshot(plain.battle))==tt::Json(snapshot(augmented.battle)),
              "Defined but unbound traits changed the deterministic battle stream");
    };
    auto runBoth=[&](auto finished,const char* message){
        for(unsigned frame=0;frame<4000;++frame){
            if(finished())break;
            stepBoth();
        }
        check(finished(),message);
        check(tt::Json(snapshot(plain.battle))==tt::Json(snapshot(augmented.battle)),
              "Lockstep battles diverged while waiting");
    };
    for(unsigned cycle=0;cycle<3;++cycle){
        const unsigned completed=plain.battle.actionsCompleted;
        plain.ready(4);
        augmented.ready(4);
        runBoth([&]{return plain.battle.actionsCompleted>completed;},"Lockstep enemy action timed out");
        const unsigned allied=plain.battle.actionsCompleted;
        plain.ready(0);
        augmented.ready(0);
        check(plain.battleCommand(0,4)&&augmented.battleCommand(0,4),"Could not queue lockstep attack");
        runBoth([&]{return plain.battle.actionsCompleted>allied;},"Lockstep ally action timed out");
    }
}

void attackModifiers(const tt::Content& content){
    Harness baseline(content),modified(content);
    modified.catalog->traits.push_back(trait(9100,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,100));
    modified.bind(1,{9100,0});
    const auto hero=baseline.character();
    baseline.prepare({{hero,0,false}});
    modified.prepare({{hero,0,false}});
    baseline.runOpening();
    modified.runOpening();
    baseline.pauseAll();
    modified.pauseAll();
    const auto before=baseline.enemyHp();
    const auto beforeModified=modified.enemyHp();
    baseline.allyAttack();
    modified.allyAttack();
    const auto plain=before-baseline.enemyHp();
    const auto boosted=beforeModified-modified.enemyHp();
    check(plain&&boosted==plain*2,"Final damage trait did not double the settled attack");

    // Stage checks for power and defense piercing use the rule kernel directly.
    tt::CombatUnit defender=modified.battle.state.units[4];
    auto defenseCatalog=std::make_shared<tt::OriginalCombatCatalog>(modified.rules.definitions());
    defenseCatalog->enemies.at(defender.enemyId-1).defense=100;
    const tt::OriginalCombatRules defenseRules(std::move(defenseCatalog));
    auto scratch=tt::AttackScratch{};
    scratch.hit=true;
    scratch.power=1000;
    auto ruleRandom=modified.battle.random;
    const auto sample=ruleRandom.attack();
    auto plainUnit=defender,pierced=defender;
    tt::AttackScratch plainScratch=scratch,piercedScratch=scratch;
    defenseRules.damage(plainUnit,nullptr,sample,plainScratch);
    tt::DamageModifiers piercing;
    piercing.defensePiercePercent=100;
    defenseRules.damage(pierced,nullptr,sample,piercedScratch,0,tt::CombatRuleSet::LegacyCompatible,piercing);
    check(piercedScratch.damage>plainScratch.damage,"Defense piercing did not weaken the defense stage");
}

void recoveryModifiers(const tt::Content& content){
    Harness baseline(content,false),boosted(content,false);
    boosted.catalog->traits.push_back(trait(9200,tt::TraitEvent::HealCast,tt::TraitEffectKind::RecoveryPercent,100));
    boosted.bind(1,{9200,0});
    auto hero=baseline.character();
    hero.tactics={1};
    hero.hp=hero.maxHp-10000;
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    baseline.prepare(participants);
    boosted.prepare(participants);
    check(boosted.battle.state.unitTraits[0][0]==9200,"Recovery trait was not bound to the fixture caster");
    for(auto* harness:{&baseline,&boosted}){
        harness->runOpening();
        harness->pauseAll();
        const unsigned cost=harness->battle.rules.skill(1).mpCost;
        const auto mp=harness->battle.state.units[0].mp;
        harness->ready(0);
        check(harness->battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,0}}),"Could not queue fixture heal");
        harness->run([&]{return harness->battle.actionsCompleted>0;},4000,"Fixture spell heal timed out");
        check(harness->battle.state.units[0].mp==mp-cost,"Healing spent MP more than once");
        check(harness->battle.state.traitState[0].slots[0].uses==(harness==&boosted?1:0),
              "Recovery trait activation was not recorded");
    }
    const auto plain=baseline.battle.state.units[0].hp-(baseline.battle.state.party[0].maxHp-10000);
    const auto enhanced=boosted.battle.state.units[0].hp-(boosted.battle.state.party[0].maxHp-10000);
    check(plain&&enhanced==plain*2,("Recovery trait did not double spell healing: "+
        std::to_string(plain)+" vs "+std::to_string(enhanced)).c_str());

    Harness itemPlain(content,false),itemBoosted(content,false);
    itemBoosted.catalog->traits.push_back(trait(9201,tt::TraitEvent::HealCast,tt::TraitEffectKind::RecoveryPercent,100));
    itemBoosted.bind(1,{9201,0});
    auto itemHero=itemPlain.character();
    itemHero.hp=itemHero.maxHp-1000;
    tt::OriginalInventory plainBag(content),boostedBag(content);
    tt::test::installInventorySlots(plainBag,{{0,{1,3}}});
    tt::test::installInventorySlots(boostedBag,{{0,{1,3}}});
    itemPlain.prepare({{itemHero,0,false}});
    itemBoosted.prepare({{itemHero,0,false}});
    unsigned expected[2]{};
    auto runItem=[&](Harness& harness,tt::OriginalInventory& bag){
        harness.runOpening();
        harness.pauseAll();
        harness.battle.bindInventory(bag);
        const auto reference=bag.referenceAt(0);
        harness.ready(0);
        check(harness.battle.commandItem(0,0,reference),"Could not queue fixture battle item");
        harness.run([&]{return harness.battle.actionsCompleted>0;},4000,"Fixture item heal timed out");
        harness.settle(80);
        return unsigned(harness.battle.state.units[0].hp-(harness.battle.state.party[0].maxHp-1000));
    };
    expected[0]=runItem(itemPlain,plainBag);
    expected[1]=runItem(itemBoosted,boostedBag);
    check(expected[0]==50&&expected[1]==100,"Recovery trait did not boost item healing by the configured amount");
    check(plainBag.quantity(1)==2&&boostedBag.quantity(1)==2,"Battle item healing consumed the wrong item count");
}

void openingStrike(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9300,tt::TraitEvent::BattleStart,tt::TraitEffectKind::FreeStrike));
    fixture.bind(1,{9300,0});
    fixture.prepare({{fixture.character(),0,false}});
    fixture.runOpening();
    const auto meter=fixture.battle.state.clock.meters[0];
    fixture.pauseAll();
    const auto before=fixture.enemyHp();
    bool presented=false;
    for(unsigned frame=0;frame<400&&fixture.enemyHp()==before;++frame){
        presented=presented||fixture.battle.actionStage()!=tt::BattleActionStage::Idle;
        fixture.battle.step();
    }
    check(fixture.enemyHp()<before,"Opening free strike did not attack an enemy");
    check(presented,"Opening free strike skipped the action presentation");
    fixture.run([&]{return fixture.battle.actionStage()==tt::BattleActionStage::Idle&&fixture.enemyHp()<before;},4000,
                "Opening free strike did not finish");
    check(fixture.battle.actionsCompleted==0,"Free strike consumed a main action counter");
    check(fixture.battle.state.clock.meters[0]==meter,"Free strike advanced or reset the actor gauge");
    check(!fixture.battle.state.clock.ready(0)&&!fixture.battle.state.clock.queued(0),"Free strike consumed ATB readiness");
    fixture.resume(0);
    fixture.ready(0);
    check(fixture.battleCommand(0,4),"Runtime was stuck after a derived action");
    fixture.run([&]{return fixture.battle.actionsCompleted>0;},4000,"Normal action did not run after a derived action");
}

void characterTraitUnlock(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9302,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,20));
    fixture.catalog->traits.push_back(trait(9303,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,10));
    fixture.catalog->characterTraits[1]={tt::CharacterTraitBinding{9302,18},tt::CharacterTraitBinding{9303}};
    fixture.catalog->characterTraits[7]={tt::CharacterTraitBinding{9302,40}};
    tt::PartyRoster party(fixture.rules);
    party.recruit(1);
    party.recruit(7);
    party.setFormation({7,1,0,0,0,0,0,0});
    party.replaceRecord(1,party.characterAtLevel(1,17));

    const auto prepare=[&]{
        return fixture.rules.prepareBattle(512,0,{{party.character(7),0,false},{party.character(1),1,false}},{});
    };
    const auto before=prepare();
    check(before.party[0].level==40&&before.unitTraits[0]==tt::TraitBindings{9302,0,0},
          "Newly recruited level-40 Ma Chao lacked his unlocked trait");
    check(before.unitTraits[1]==tt::TraitBindings{0,9303,0},
          "Level-17 Liu Bei activated the gated trait or lost the ungated slot");

    const auto& record=party.character(1);
    const auto growth=fixture.rules.gainExperience(record,record.remainingXp);
    party.replaceRecord(1,tt::OriginalCharacter{growth.character,growth.character.maxHp,growth.character.maxMp});
    const auto after=prepare();
    check(after.party[1].level==18&&after.unitTraits[1]==tt::TraitBindings{9302,9303,0},
          "A new encounter at level 18 failed to activate Liu Bei's trait");
    check(before.unitTraits[1]==tt::TraitBindings{0,9303,0}&&after.traitState[1].slots[0].uses==0,
          "Unlock changed a previous encounter or inherited its trigger state");
}

void enemyThirdTrait(const tt::Content& content){
    Harness fixture(content);
    fixture.singleFormation();
    fixture.catalog->traits.push_back(trait(9301,tt::TraitEvent::BattleStart,tt::TraitEffectKind::FreeStrike));
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={0,0,9301};
    const auto hero=fixture.character();
    const auto setup=fixture.prepare({{hero,0,false}});
    check(setup.unitTraits[4][2]==9301,"Battle preparation lost the third enemy trait");
    fixture.runOpening();
    fixture.run([&]{return fixture.battle.state.units[0].hp<hero.hp;},400,
                "Third enemy trait did not land its opening strike");
    const auto& slots=fixture.battle.state.traitState[4].slots;
    check(slots[0].uses==0&&slots[1].uses==0&&slots[2].uses==1,"Third enemy trait used the wrong slot counter");
    check(fixture.battle.actionsCompleted==0,"Third enemy trait consumed a main action");
}

void counterStrikes(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9400,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::CounterStrike));
    fixture.bind(1,{9400,0});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={9400,0};
    fixture.prepare({{fixture.character(),0,false}});
    fixture.runOpening();
    fixture.pauseAll();
    const auto heroHp=fixture.battle.state.units[0].hp,enemyHp=fixture.enemyHp();
    const auto heroMeter=fixture.battle.state.clock.meters[0];
    unsigned heroHits=0,enemyHits=0;
    bool presented=false;
    for(unsigned frame=0;frame<500;++frame){
        const auto heroBefore=fixture.battle.state.units[0].hp,enemyBefore=fixture.enemyHp();
        presented=presented||fixture.battle.actionStage()!=tt::BattleActionStage::Idle;
        if(frame==0)fixture.ready(4);
        fixture.battle.step();
        if(fixture.battle.state.units[0].hp<heroBefore)++heroHits;
        if(fixture.enemyHp()<enemyBefore)++enemyHits;
    }
    check(fixture.battle.actionsCompleted==1,"Enemy fixture action did not complete exactly once");
    check(heroHits==1,"Counter fixture recorded the wrong number of enemy hits");
    check(enemyHits==1,"Counter and enemy counter traits recursed or failed");
    check(fixture.battle.state.units[0].hp<heroHp&&fixture.enemyHp()<enemyHp,"Counter fixture did not settle both strikes");
    check(fixture.battle.state.clock.meters[0]==heroMeter,"Counter changed the hero gauge");
    check(presented,"Counter strike skipped the action presentation");
}

void guardAndTwoTraits(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9500,tt::TraitEvent::AttackResolving,tt::TraitEffectKind::GuardSubstitute));
    fixture.catalog->traits.push_back(trait(9501,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::CounterStrike));
    const auto first=fixture.character(1),second=fixture.character(2);
    fixture.bind(1,{9500,9501});
    fixture.bind(2,{9500,9501});
    fixture.prepare({{first,0,false},{second,1,false}});
    fixture.runOpening();
    fixture.pauseAll();
    const auto firstHp=fixture.battle.state.units[0].hp,secondHp=fixture.battle.state.units[1].hp;
    const auto enemyHp=fixture.enemyHp();
    fixture.ready(4);
    fixture.run([&]{return fixture.battle.actionsCompleted>0;},4000,"Guard fixture action timed out");
    fixture.settle(300);
    const bool firstHit=fixture.battle.state.units[0].hp<firstHp,secondHit=fixture.battle.state.units[1].hp<secondHp;
    check(firstHit!=secondHit,"Guard substitution did not move the attack to the protecting ally");
    check(fixture.enemyHp()<enemyHp,"Guard trait did not combine with the counter trait");
    const auto& firstState=fixture.battle.state.traitState[0];
    const auto& secondState=fixture.battle.state.traitState[1];
    const bool firstCombined=firstState.slots[0].uses==1&&firstState.slots[1].uses==1;
    const bool secondCombined=secondState.slots[0].uses==1&&secondState.slots[1].uses==1;
    check(firstCombined!=secondCombined,("Two configured traits did not both activate for one character: "+
        std::to_string(firstState.slots[0].uses)+"/"+std::to_string(firstState.slots[1].uses)+" vs "+
        std::to_string(secondState.slots[0].uses)+"/"+std::to_string(secondState.slots[1].uses)).c_str());
}

void elementMemory(const tt::Content& content){
    Harness plain(content,false),enchanted(content,false);
    enchanted.catalog->traits.push_back(trait(9600,tt::TraitEvent::ActionStart,tt::TraitEffectKind::ElementEnchant,100));
    enchanted.bind(1,{9600,0});
    auto hero=plain.character();
    hero.tactics={1,30};
    hero.hp=hero.maxHp-1000;
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    plain.prepare(participants);
    enchanted.prepare(participants);
    auto castAndAttack=[&](Harness& harness){
        harness.runOpening();
        harness.pauseAll();
        const auto beforeSpell=harness.enemyHp();
        harness.ready(0);
        check(harness.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,30,4}}),"Could not queue elemental fixture spell");
        harness.run([&]{return harness.battle.actionsCompleted>0;},4000,"Elemental fixture spell timed out");
        const auto afterSpell=harness.enemyHp();
        const auto& memory=harness.battle.state.traitState[0].spellMemory;
        check(memory.element==5&&memory.hits>=1,"Elemental spell was not recorded in battle-local memory");
        check(memory.damage[0]==beforeSpell-afterSpell,"Spell memory recorded the wrong damage");
        harness.ready(0);
        check(harness.battleCommand(0,4),"Could not queue enchanted fixture attack");
        harness.run([&]{return harness.battle.actionsCompleted>1;},4000,"Enchanted fixture attack timed out");
        return afterSpell-harness.enemyHp();
    };
    const auto normal=castAndAttack(plain);
    const auto enchantedDamage=castAndAttack(enchanted);
    check(normal&&enchantedDamage==normal*2,"Element enchant did not add the recorded spell element damage");
    check(enchanted.battle.state.traitState[0].spellMemory.element==5,"Element memory did not survive to the next action");

    // A healing spell is not an offensive tactic and must not overwrite the
    // offensive memory established by the preceding fixture actions.
    const auto memoryBefore=enchanted.battle.state.traitState[0].spellMemory;
    enchanted.ready(0);
    check(enchanted.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,0}}),"Could not queue memory control heal");
    enchanted.run([&]{return enchanted.battle.actionsCompleted>2;},4000,"Memory control heal timed out");
    check(enchanted.battle.state.traitState[0].spellMemory.element==memoryBefore.element&&
          enchanted.battle.state.traitState[0].spellMemory.damage==memoryBefore.damage,
          "Healing spell overwrote offensive element memory");
}

void groupSpellMemory(const tt::Content& content){
    Harness fixture(content,false);
    fixture.doubleFormation();
    auto hero=fixture.character();
    hero.tactics={33};
    fixture.prepare({{hero,0,false}});
    fixture.runOpening();
    fixture.pauseAll();
    fixture.ready(0);
    check(fixture.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,33,4}}),"Could not queue group fixture spell");
    fixture.run([&]{return fixture.battle.actionsCompleted>0;},4000,"Group fixture spell timed out");
    const auto& memory=fixture.battle.state.traitState[0].spellMemory;
    check(memory.hits==2,"One group cast did not record each target separately");
    check(memory.targets[0]==4&&memory.targets[1]==5,"Group spell memory lost target ownership");
}

void postDamageEffects(const tt::Content& content){
    Harness lifesteal(content),reflection(content);
    lifesteal.catalog->traits.push_back(trait(9700,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::LifestealPercent,50));
    lifesteal.bind(1,{9700,0});
    BattleFixtureSetup wounded;
    wounded.allyHp=100;
    lifesteal.prepare({{lifesteal.character(),0,false}},0x5eed,wounded);
    lifesteal.runOpening();
    lifesteal.pauseAll();
    const auto enemyBefore=lifesteal.enemyHp();
    lifesteal.allyAttack();
    const auto lost=enemyBefore-lifesteal.enemyHp();
    check(lifesteal.battle.state.units[0].hp==100+lost/2,"Lifesteal did not recover half of the actual HP loss");

    reflection.catalog->traits.push_back(trait(9701,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::ReflectPercent,50));
    reflection.bind(1,{9701,0});
    reflection.prepare({{reflection.character(),0,false}});
    reflection.runOpening();
    reflection.pauseAll();
    const auto reflectedBefore=reflection.enemyHp();
    const auto heroBefore=reflection.battle.state.units[0].hp;
    unsigned heroHits=0;
    for(unsigned frame=0;frame<500;++frame){
        const auto before=reflection.battle.state.units[0].hp;
        if(frame==0)reflection.ready(4);
        reflection.battle.step();
        if(reflection.battle.state.units[0].hp<before)++heroHits;
    }
    const auto taken=heroBefore-reflection.battle.state.units[0].hp;
    check(heroHits==1,"Reflect fixture allowed more than the original enemy attack");
    check(reflectedBefore-reflection.enemyHp()==taken/2,"Trait reflection did not return half of the received loss");
}

void killAndDerivedRewards(const tt::Content& content){
    Harness combo(content),deadTarget(content);
    combo.singleFormation();
    deadTarget.singleFormation();
    combo.catalog->traits.push_back(trait(9800,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::ComboStrike));
    combo.bind(1,{9800,0});
    BattleFixtureSetup mortal;
    mortal.enemyHp=1;
    combo.prepare({{combo.character(),0,false}},0x5eed,mortal);
    combo.runOpening();
    combo.pauseAll();
    combo.ready(0);
    check(combo.battleCommand(0,4),"Could not queue combo fixture attack");
    combo.run([&]{return combo.battle.phase==tt::BattlePhase::Victory;},4000,"Combo kill did not finish the battle");
    const auto& enemy=combo.catalog->enemies.at(combo.battle.state.units[4].enemyId-1);
    check(combo.battle.actionsCompleted==1,"Combo derived action was counted as a main action");
    check(combo.battle.goldReward==enemy.goldReward&&combo.battle.xpReward==enemy.xpReward,
          "Derived kill duplicated enemy rewards");

    deadTarget.catalog->traits.push_back(trait(9801,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::ComboStrike));
    deadTarget.bind(1,{9801,0});
    deadTarget.prepare({{deadTarget.character(),0,false}},0x5eed,mortal);
    deadTarget.runOpening();
    deadTarget.pauseAll();
    deadTarget.allyAttack();
    deadTarget.run([&]{return deadTarget.battle.phase==tt::BattlePhase::Victory;},4000,
                   "Dead derived target did not finish the battle");
    check(deadTarget.battle.actionsCompleted==1,"Cancelled derived action disturbed the main action count");
}

void killHurry(const tt::Content& content){
    Harness plain(content),hurried(content);
    hurried.catalog->traits.push_back(trait(9900,tt::TraitEvent::EnemyDown,tt::TraitEffectKind::KillHurry));
    hurried.bind(1,{9900,0});
    const auto hero=plain.character();
    plain.doubleFormation();
    hurried.doubleFormation();
    BattleFixtureSetup hasteSetup;
    hasteSetup.enemyHp=1;
    hasteSetup.allyPeriod=50;
    hasteSetup.allyDelay=1;
    plain.prepare({{hero,0,false}},0x5eed,hasteSetup);
    hurried.prepare({{hero,0,false}},0x5eed,hasteSetup);
    auto attackFirst=[&](Harness& harness){
        harness.runOpening();
        harness.pauseAll();
        harness.resume(0);
        harness.allyAttack(4);
    };
    attackFirst(plain);
    attackFirst(hurried);
    for(auto* harness:{&plain,&hurried})for(unsigned frame=0;frame<2;++frame)harness->battle.step();
    check(!plain.battle.state.clock.ready(0),"Completed action immediately refilled the baseline gauge");
    check(hurried.battle.state.clock.ready(0),"Kill haste did not advance the killer gauge");
    check(hurried.battle.phase==tt::BattlePhase::Running,"Kill haste fixture ended before the second enemy acted");
}

void limitsProbabilityAndState(const tt::Content& content){
    Harness baseline(content),once(content),cooling(content);
    once.catalog->traits.push_back(trait(9910,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,100));
    once.catalog->traits.back().maxUses=1;
    once.bind(1,{9910,0});
    cooling.catalog->traits.push_back(trait(9911,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,100));
    cooling.catalog->traits.back().cooldownSteps=1000;
    cooling.bind(1,{9911,0});
    const auto hero=baseline.character();
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    auto twoAttacks=[&](Harness& harness){
        harness.prepare(participants);
        harness.runOpening();
        harness.pauseAll();
        const auto start=harness.enemyHp();
        harness.allyAttack();
        const auto first=start-harness.enemyHp();
        harness.allyAttack();
        return std::pair<uint64_t,uint64_t>{first,start-harness.enemyHp()-first};
    };
    const auto plain=twoAttacks(baseline);
    const auto limited=twoAttacks(once);
    const auto cooled=twoAttacks(cooling);
    check(limited.first==plain.first*2&&limited.second==plain.second,"Max-use limit did not stop the second activation");
    check(cooled.first==plain.first*2&&cooled.second==plain.second,"Cooldown did not stop the second activation");

    Harness chance(content);
    chance.catalog->traits.push_back(trait(9912,tt::TraitEvent::ActionStart,tt::TraitEffectKind::FinalDamagePercent,100,
                                           0,5));
    chance.bind(1,{9912,0});
    const auto setup=chance.prepare(participants);
    unsigned fired=0;
    for(unsigned seed=0;seed<100;++seed){
        chance.battle.beginPrepared(setup,tt::CombatRandom::fromRecordedState(uint16_t(seed*257+1),0));
        const auto before=chance.battle.random.snapshot();
        const auto modifiers=tt::combat_traits::actionStart(chance.battle.state,*chance.catalog,chance.battle.random,0,0);
        if(modifiers.finalPercent)fired++;
        else check(chance.battle.random.snapshot()==before,"Failed trait chance still consumed randomness");
    }
    check(fired>0&&fired<100,"Five-percent trait chance never varied");
    chance.catalog->traits.back().probability=100;
    for(unsigned seed=0;seed<20;++seed){
        chance.battle.beginPrepared(setup,tt::CombatRandom::fromRecordedState(uint16_t(seed*131+7),0));
        check(tt::combat_traits::actionStart(chance.battle.state,*chance.catalog,chance.battle.random,0,0).finalPercent==100,
              "Hundred-percent trait failed to activate");
        check(chance.battle.state.traitState[0].slots[0].uses==1,"Trait activation was not recorded");
    }
    chance.battle.beginPrepared(setup,{});
    check(chance.battle.state.traitState[0].slots[0].uses==0,"Battle-local trait state leaked into a new battle");
}
}

int main(int argc,char** argv){try{
    check(argc==2,"Expected compiled content directory");
    tt::Content content(tt::fs::u8path(argv[1]));
    check(content.combatCatalog()->traits.empty()&&content.combatCatalog()->characterTraits.empty()&&
          content.combatCatalog()->enemyTraits.empty(),"Production catalog unexpectedly contains battle traits");
    lockstepWithoutTraits(content,99);
    lockstepWithoutTraits(content,5000);
    attackModifiers(content);
    recoveryModifiers(content);
    openingStrike(content);
    characterTraitUnlock(content);
    enemyThirdTrait(content);
    counterStrikes(content);
    guardAndTwoTraits(content);
    elementMemory(content);
    groupSpellMemory(content);
    postDamageEffects(content);
    killAndDerivedRewards(content);
    killHurry(content);
    limitsProbabilityAndState(content);
    std::cout<<"Battle trait architecture checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
