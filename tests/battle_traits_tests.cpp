#include "tt/core/content.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/battle/battle.hpp"
#include "tt/battle/session.hpp"
#include "tt/inventory/inventory.hpp"
#include "inventory_fixture.hpp"
#include "source_fixture_bundle.hpp"
#include "tt/rules/combat_traits.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include "tt/ui/battle_hud_model.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

using Event=tt::TraitEvent;
using Effect=tt::TraitEffectKind;

tt::TraitEffect traitEffect(Event event,Effect kind,int primary=0,int secondary=0,uint8_t probability=100){
    tt::TraitEffect effect;
    effect.event=event;
    effect.effect=kind;
    effect.primary=primary;
    effect.secondary=secondary;
    effect.probability=probability;
    return effect;
}

tt::TraitDefinition trait(unsigned id,Event event,Effect effect,int primary=0,int secondary=0,uint8_t probability=100){
    return {uint16_t(id),"fixture trait","battle trait architecture fixture",
            {traitEffect(event,effect,primary,secondary,probability)}};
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
    std::optional<uint64_t> allyHp{};
    bool attacksAlwaysMiss=false;
    unsigned enemyDefense=0;
    tt::EnemyDecision enemyAction=tt::EnemyDecision::Attack;
    unsigned enemyElement=0;
    unsigned enemyStartingMp=99;
    unsigned enemyAttack=1;
};

struct Harness {
    std::shared_ptr<tt::CombatCatalog> catalog;
    InstantPlayback playback;
    tt::BattleRuntime battle;
    tt::CombatRules rules;

    explicit Harness(const tt::Content& content,bool instant=true)
        :catalog(std::make_shared<tt::CombatCatalog>(*content.combatCatalog())),
         battle(content,instant?&playback:nullptr),rules(catalog){
        catalog->traits.clear();
        catalog->characterTraits.clear();
        catalog->enemyTraits.clear();
        catalog->storySpecialEnemies.clear();
        battle.rules=rules;
    }

    tt::Character character(unsigned id=1) const {
        auto result=battle.rules.createCharacter(id,(id==2||id==3)?5000:99);
        result.tactics={1,30};
        for(unsigned slot=1;slot<result.equipment.size();++slot)result.equipment[slot]=0;
        result.maxHp=std::max<uint64_t>(result.maxHp,100000);
        result.maxMp=std::max<uint64_t>(result.maxMp,1000);
        result.hp=result.maxHp;
        result.mp=result.maxMp;
        return result;
    }
    void bind(unsigned characterId,std::initializer_list<uint16_t> ids){
        auto& bindings=catalog->characterTraits[characterId];
        bindings.clear();
        for(auto id:ids)bindings.push_back({id});
    }
    void makeDeterministic(uint64_t enemyHp){
        auto& accuracy=catalog->accuracy;
        std::fill(accuracy.partyLevelHitRates.begin(),accuracy.partyLevelHitRates.end(),100u);
        std::fill(accuracy.enemyLevelHitRates.begin(),accuracy.enemyLevelHitRates.end(),100u);
        for(auto& [id,item]:catalog->equipment){
            item.hitRate=100;
            item.criticalRate=0;
        }
        for(auto& enemy:catalog->enemies){
            enemy.attack=1;
            enemy.defense=0;
            enemy.level=1;
            enemy.element=0;
            enemy.hitRate=100;
            enemy.criticalRate=0;
            enemy.hp=enemyHp;
            enemy.ai={100,0,0,0};
        }
    }
    tt::CombatSetup prepare(const std::vector<tt::BattleParticipant>& source,uint32_t seed=0x5eed,
                            BattleFixtureSetup fixture={}){
        makeDeterministic(fixture.enemyHp);
        for(auto& enemy:catalog->enemies){
            enemy.defense=fixture.enemyDefense;
            enemy.element=fixture.enemyElement;
            enemy.attack=fixture.enemyAttack;
        }
        if(fixture.enemyAction!=tt::EnemyDecision::Attack){
            for(auto& enemy:catalog->enemies){
                if(fixture.enemyAction==tt::EnemyDecision::Cast){
                    enemy.skills={30};
                    enemy.maxMp=fixture.enemyStartingMp;
                }
                enemy.ai={fixture.enemyAction==tt::EnemyDecision::Attack?100u:0u,
                          fixture.enemyAction==tt::EnemyDecision::Wait?100u:0u,
                          fixture.enemyAction==tt::EnemyDecision::Escape?100u:0u,
                          fixture.enemyAction==tt::EnemyDecision::Cast?100u:0u};
            }
        }
        if(fixture.attacksAlwaysMiss){
            for(auto& [id,item]:catalog->equipment)item.hitRate=0;
            for(auto& enemy:catalog->enemies)enemy.hitRate=0;
        }
        auto participants=source;
        if(fixture.allyHp)participants.front().character.hp=*fixture.allyHp;
        auto random = tt::CombatRandom(uint16_t(seed));
        auto setup=battle.rules.prepareBattle(512,tt::FormationBattle{0},participants,random);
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

tt::Json snapshot(const tt::BattleRuntime& battle){
    tt::Json units=tt::Json::array(),meters=tt::Json::array();
    for(const auto& unit:battle.state.units)units.push_back({unit.hp,unit.mp,unit.active,unit.rear,
        unit.down(),unit.escaped(),unit.unavailable(),unsigned(unit.ailment.kind())});
    for(const auto& meter:battle.state.clock.meters)meters.push_back(meter);
    return {{"phase",unsigned(battle.phase)},{"completed",battle.actionsCompleted},{"elapsed",battle.elapsed},
        {"random",battle.random.snapshot()},{"units",units},{"meters",meters}};
}

void lockstepWithoutTraits(const tt::Content& content,unsigned level){
    Harness plain(content),augmented(content);
    augmented.catalog->traits.push_back(trait(9001,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,100));
    augmented.catalog->traits.push_back(trait(9002,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::CounterStrike));
    const tt::Character hero=plain.character();
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    const uint64_t enemyHp=level>99?1000000000000000ull:1000000000ull;
    const BattleFixtureSetup fixture{enemyHp};
    plain.prepare(participants,0x1234u+level,fixture);
    augmented.prepare(participants,0x1234u+level,fixture);
    check(plain.battle.state.traitsFor(0).bindings().empty()&&plain.battle.state.traitsFor(4).bindings().empty()&&
          augmented.battle.state.traitsFor(0).bindings().empty()&&augmented.battle.state.traitsFor(4).bindings().empty(),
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
    modified.catalog->traits.push_back(trait(9100,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,100));
    modified.bind(1,{9100});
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
    auto defenseCatalog=std::make_shared<tt::CombatCatalog>(modified.rules.definitions());
    defenseCatalog->enemy(defender.enemyId).defense = 100;
    const tt::CombatRules defenseRules(std::move(defenseCatalog));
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
    defenseRules.damage(pierced,nullptr,sample,piercedScratch,0,piercing);
    check(piercedScratch.damage>plainScratch.damage,"Defense piercing did not weaken the defense stage");
}

void accuracyAndPierce(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9101,tt::TraitEvent::AttackMissed,tt::TraitEffectKind::HitReroll));
    fixture.bind(1,{9101});
    BattleFixtureSetup setup;
    setup.attacksAlwaysMiss=true;
    fixture.prepare({{fixture.character(),0,false}},0x5eed,setup);
    const auto enemyHp=fixture.enemyHp();
    bool submitted=false;
    fixture.run([&]{
        if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
        return submitted&&fixture.battle.state.traitsFor(0).activations(9101,Event::AttackMissed,Effect::HitReroll)!=0&&
               fixture.battle.actionStage()==tt::BattleActionStage::Idle;
    });
    check(fixture.enemyHp()==enemyHp&&fixture.battle.state.traitsFor(0).activations(9101,Event::AttackMissed,Effect::HitReroll)==1,
          "A failed normal attack must retry once without applying damage on a second miss");

    unsigned procs=0;
    for(unsigned seed=0;seed<1000;++seed){
        tt::CombatRandom random(uint16_t(seed*37));
        check(random.attack().critical(100,35),"Critical chance above 100 percent did not cap");
        procs+=random.attack().critical(0,35);
    }
    check(procs>290&&procs<410,"Critical bonus was not applied in percentage points to a zero-chance attack");
    {
        tt::CombatRandom random(0);
        bool differed=false;
        for(unsigned i=0;i<32;++i){
            if(random.attack().variation()!=random.attackRetry().variation()){differed=true;break;}
        }
        check(differed,"An initial roll must not cause the retry to repeat the same stream");
    }

    auto defender=fixture.battle.state.units[4];
    fixture.catalog->enemy(defender.enemyId).defense = 200;
    const auto damage=[&](tt::DamageModifiers modifiers,bool critical){
        auto target=defender;
        tt::CombatRandom random(12);
        tt::AttackScratch attack;
        attack.hit=true;
        attack.critical=critical;
        attack.power=1000;
        attack.rawAttack=100;
        fixture.rules.damage(target,nullptr,random.attack(),attack,0,modifiers);
        return attack.damage;
    };
    const auto expectedDamage = [&](uint64_t effDefense, bool critical, int critBonusPercent) {
        tt::CombatRandom expectedRandom(12);
        auto value = tt::combat_arithmetic::hyperbolicDamage(1000, 1000, effDefense);
        value = std::max<uint64_t>(1, tt::combat_arithmetic::percent(value, 96u + expectedRandom.attack().variation()));
        if(critical) {
            value = tt::combat_arithmetic::boosted(value, 50);
            value = tt::combat_arithmetic::scaled(value, critBonusPercent);
        }
        return value;
    };
    tt::DamageModifiers capped;
    capped.cappedPiercePercent=15;
    capped.pierceAttackCapPercent=10;
    check(damage(capped, false) == expectedDamage(190, false, 0), "Defense pierce exceeded 10 percent of raw attack");
    tt::DamageModifiers criticalPierce;
    criticalPierce.defensePiercePercent=35;
    criticalPierce.criticalPiercePercent=20;
    criticalPierce.criticalDamagePercent=15;
    check(damage(criticalPierce, false) == expectedDamage(130, false, 0) &&
              damage(criticalPierce, true) == expectedDamage(90, true, 15),
          "Critical pierce did not select the higher tier or critical damage applied to an ordinary hit");
}

void recoveryModifiers(const tt::Content& content){
    Harness baseline(content,false),boosted(content,false);
    boosted.catalog->traits.push_back(trait(9200,tt::TraitEvent::HealCast,tt::TraitEffectKind::TacticHealthRecovery,100));
    boosted.bind(1,{9200});
    auto hero=baseline.character();
    hero.tactics={1};
    hero.hp=hero.maxHp-10000;
    const std::vector<tt::BattleParticipant> participants{{hero,0,false}};
    baseline.prepare(participants);
    boosted.prepare(participants);
    check(boosted.battle.state.traitsFor(0).bindings()==std::vector<uint16_t>{9200},"Recovery trait was not bound to the fixture caster");
    for(auto* harness:{&baseline,&boosted}){
        harness->runOpening();
        harness->pauseAll();
        const unsigned cost=harness->battle.rules.skill(1).mpCost;
        const auto mp=harness->battle.state.units[0].mp;
        harness->ready(0);
        check(harness->battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,0}}),"Could not queue fixture heal");
        harness->run([&]{return harness->battle.actionsCompleted>0;},4000,"Fixture spell heal timed out");
        check(harness->battle.state.units[0].mp==mp-cost,"Healing spent MP more than once");
        check(harness->battle.state.traitsFor(0).activations(9200,Event::HealCast,Effect::TacticHealthRecovery)==(harness==&boosted?1:0),
              "Recovery trait activation was not recorded");
    }
    const auto plain=baseline.battle.state.units[0].hp-(baseline.battle.state.party[0].maxHp-10000);
    const auto enhanced=boosted.battle.state.units[0].hp-(boosted.battle.state.party[0].maxHp-10000);
    check(plain&&enhanced==plain*2,("Recovery trait did not double spell healing: "+
        std::to_string(plain)+" vs "+std::to_string(enhanced)).c_str());

    Harness itemPlain(content,false),itemBoosted(content,false);
    itemBoosted.catalog->traits.push_back(trait(9201,tt::TraitEvent::HealCast,tt::TraitEffectKind::ItemRecovery,100));
    itemBoosted.bind(1,{9201});
    auto itemHero=itemPlain.character();
    itemHero.hp=itemHero.maxHp-1000;
    tt::Inventory plainBag(content),boostedBag(content);
    tt::test::installInventorySlots(plainBag,{{0,{1,3}}});
    tt::test::installInventorySlots(boostedBag,{{0,{1,3}}});
    itemPlain.prepare({{itemHero,0,false}});
    itemBoosted.prepare({{itemHero,0,false}});
    unsigned expected[2]{};
    auto runItem=[&](Harness& harness,tt::Inventory& bag){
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

void fullRestoreItem(const tt::Content& content) {
    // A full restore states the intent instead of the old 999 cap: the target
    // reaches its own ceiling even when that ceiling is above 999.
    Harness fixture(content, false);
    auto hero = fixture.character();
    check(hero.maxHp > 999, "Full restore fixture needs an HP ceiling above the old 999 cap");
    hero.hp = hero.maxHp - 1000;
    const auto* definition = fixture.rules.battleItem(4);
    check(definition && definition->fullHp && definition->operation == tt::BattleItemOperation::HealHealth,
          "Full restore item lost its explicit full HP contract");
    tt::Inventory bag(content);
    tt::test::installInventorySlots(bag, { { 0, { 4, 3 } } });
    fixture.prepare({ { hero, 0, false } });
    fixture.runOpening();
    fixture.pauseAll();
    fixture.battle.bindInventory(bag);
    const auto reference = bag.referenceAt(0);
    fixture.ready(0);
    check(fixture.battle.commandItem(0, 0, reference), "Could not queue the full restore battle item");
    fixture.run([&] { return fixture.battle.actionsCompleted > 0; }, 4000, "Full restore item timed out");
    fixture.settle(80);
    check(fixture.battle.state.units[0].hp == fixture.battle.state.party[0].maxHp,
          "Full restore item did not reach the HP ceiling");
    check(bag.quantity(4) == 2, "Full restore item consumed the wrong item count");
}

void healingSourcesAndDiscountedTactic(const tt::Content& content){
    Harness fixture(content,false);
    constexpr uint16_t healing=9202,discount=9203;
    fixture.catalog->traits.push_back({healing,"Recovery fixture","Ally and tactic recovery",{
        traitEffect(Event::HealCast,Effect::AllyHealthRecovery,30,50),
        traitEffect(Event::HealCast,Effect::TacticHealthRecovery,20)}});
    fixture.catalog->traits.push_back(trait(discount,Event::TacticCost,Effect::TacticMpReduction,30));
    fixture.bind(1,{healing,discount});
    auto healer=fixture.rules.createCharacter(1);
    healer.tactics={1,30};
    const auto normal=fixture.rules.skill(30).mpCost;
    const auto reduced=unsigned(tt::combat_arithmetic::reduced(normal,30));
    check(reduced<normal,"Discount test needs a tactic with a reducible MP cost");
    healer.mp=reduced;
    auto ally=fixture.rules.createCharacter(5);
    const auto threshold=ally.maxHp/2;
    BattleFixtureSetup initial;
    initial.enemyAction=tt::EnemyDecision::Wait;
    const auto evaluate=[&](uint64_t hp,tt::RecoverySource source,tt::RecoveryResource resource,unsigned target){
        ally.hp=hp;
        auto state=fixture.prepare({{healer,0,false},{ally,1,false}},0x5eed,initial);
        tt::CombatRandom random;
        uint64_t amount=100;
        tt::combat_traits::recoveryBoost(state,fixture.rules.definitions(),random,{0,target,source,resource},0,amount);
        return amount;
    };
    using Source=tt::RecoverySource;
    using Resource=tt::RecoveryResource;
    check(evaluate(threshold,Source::Spell,Resource::Health,1)==180&&
          evaluate(threshold+1,Source::Spell,Resource::Health,1)==156&&
          evaluate(threshold,Source::Item,Resource::Health,1)==150&&
          evaluate(threshold,Source::Special,Resource::Health,1)==150&&
          evaluate(threshold,Source::Item,Resource::Mana,1)==100,
          "Recovery bonuses used the wrong HP threshold, source or resource");
    check(evaluate(threshold,Source::Item,Resource::Health,0)==100,
          "Ally-only recovery boosted the caster's own treatment");

    const auto hp=fixture.enemyHp();
    bool submitted=false;
    fixture.run([&]{
        const auto& battle=fixture.battle;
        const auto ready=battle.readyAllies();
        if(!submitted&&std::find(ready.begin(),ready.end(),0u)!=ready.end()){
            const auto choices=battle.availableCommands(0);
            check(std::any_of(choices.tactics.begin(),choices.tactics.end(),[&](const tt::BattleSkillChoice& choice){
                return choice.id==30&&choice.cost==reduced;
            }),"The tactic menu omitted an affordable discounted spell");
            submitted=fixture.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,30,4}});
        }
        return submitted&&fixture.enemyHp()<hp;
    });
    check(fixture.battle.state.units[0].mp==0,"Tactic execution used a different cost than the menu");

    Harness enemyCaster(content,false);
    enemyCaster.singleFormation();
    enemyCaster.catalog->traits.push_back(trait(discount,Event::TacticCost,Effect::TacticMpReduction,30));
    for(const auto& enemy:enemyCaster.catalog->enemies)enemyCaster.catalog->enemyTraits[enemy.id]={discount};
    BattleFixtureSetup opponent;
    opponent.enemyAction=tt::EnemyDecision::Cast;
    opponent.enemyStartingMp=reduced;
    enemyCaster.prepare({{enemyCaster.rules.createCharacter(5),0,false}},0x5eed,opponent);
    enemyCaster.run([&]{return enemyCaster.battle.state.units[4].mp==0;},4000,
                    "Enemy AI did not choose the tactic affordable only through its discount");
}

void woundConsumedByEffectiveTreatment(const tt::Content& content){
    constexpr uint16_t wound=9204;
    Harness fixture(content,false);
    auto effect=traitEffect(Event::AttackLanded,Effect::Wound,35);
    effect.maxUses=1;
    fixture.catalog->traits.push_back({wound,"Wound fixture","Next effective HP treatment",{effect}});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={wound};
    fixture.singleFormation();
    auto hero=fixture.rules.createCharacter(4);
    hero.hp=hero.maxHp/2;
    fixture.prepare({{hero,0,false}});
    const auto& battle=fixture.battle;
    fixture.run([&]{return battle.state.traitsFor(0).woundReduction()==35;});
    auto trial=battle.state;
    tt::CombatRandom random;
    uint64_t mana=100;
    tt::combat_traits::recoveryBoost(trial,fixture.rules.definitions(),random,
        {0,0,tt::RecoverySource::Item,tt::RecoveryResource::Mana},0,mana);
    tt::combat_traits::healthRecoveryCompleted(trial,fixture.rules.definitions(),random,
        {0,0,tt::RecoverySource::Item,tt::RecoveryResource::Health},0,0);
    check(mana==100&&trial.traitsFor(0).woundReduction()==35,
          "Mana restoration or a zero-healing event consumed the wound");

    tt::Inventory bag(content);
    tt::test::installInventorySlots(bag,{{0,{1,2}}});
    fixture.battle.bindInventory(bag);
    const auto heal=[&](unsigned expected){
        bool queued=false;
        auto before=battle.state.units[0].hp;
        uint64_t observed=0;
        fixture.run([&]{
            const auto hp=battle.state.units[0].hp;
            if(queued&&hp>before){observed=hp-before;return true;}
            before=hp;
            if(!queued&&!battle.readyAllies().empty())queued=fixture.battle.commandItem(0,0,bag.referenceAt(0));
            return false;
        });
        check(observed==expected,"Treatment recovered an incorrect amount with the wound state");
    };
    heal(unsigned(tt::combat_arithmetic::reduced(50,35)));
    check(battle.state.traitsFor(0).woundReduction()==0,"Effective HP treatment left the wound active");
    heal(50);
}

void activeTeamDamageAfterTreatment(const tt::Content& content){
    constexpr uint16_t leadership=9205;
    Harness fixture(content,false);
    fixture.doubleFormation();
    fixture.catalog->traits.push_back({leadership,"Leadership fixture","Living aura and two attacks after treatment",{
        traitEffect(Event::AllyActiveAttack,Effect::TeamActiveDamage,18),
        traitEffect(Event::EffectiveAllyTreatment,Effect::HealAttackBoost,30,2)}});
    fixture.bind(1,{leadership});
    auto healer=fixture.rules.createCharacter(1);
    healer.tactics={1};
    auto friendInNeed=fixture.rules.createCharacter(5);
    friendInNeed.hp/=2;
    BattleFixtureSetup initial;
    initial.enemyAction=tt::EnemyDecision::Wait;
    fixture.prepare({{healer,0,false},{friendInNeed,1,false}},0x5eed,initial);
    bool queued=false;
    fixture.run([&]{
        const auto ready=fixture.battle.readyAllies();
        if(!queued&&std::find(ready.begin(),ready.end(),0u)!=ready.end())
            queued=fixture.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,1}});
        return queued&&fixture.battle.state.units[1].hp>friendInNeed.hp;
    });
    auto observedBattle=fixture.battle.state;
    tt::CombatRandom random;
    const auto resolve=[&](unsigned attacker,unsigned target,std::optional<unsigned> serial){
        const tt::DamageContext hit{attacker,target,tt::DamageOrigin::Tactic,5,false,serial};
        return tt::combat_traits::settleDamage(observedBattle,fixture.rules.definitions(),random,hit,0,1000);
    };
    check(observedBattle.traitsFor(1).attackBoostRemaining()==2&&resolve(1,4,std::nullopt)==1000,
          "Effective treatment failed to grant two attacks or a derived cast spent the bonus");
    check(resolve(1,4,1)==1480&&resolve(1,5,1)==1480&&resolve(1,4,2)==1480&&
          resolve(1,4,3)==1180&&resolve(0,4,4)==1000,
          "Team and treatment bonuses did not add or expired once per target instead of per action");
}

void intelligenceBoostsGroupAttackItem(const tt::Content& content){
    constexpr uint16_t strategy=9206;
    constexpr unsigned groupItem=27;
    Harness fixture(content,false);
    fixture.doubleFormation();
    auto tactic=traitEffect(Event::DamageDealt,Effect::DamagePercent,5);
    tactic.damageFilter=tt::DamageFilter::Tactic;
    fixture.catalog->traits.push_back({strategy,"Item strategy fixture","Enhance the total item power before splitting",{
        traitEffect(Event::AttackItemPower,Effect::ItemAttackPower,30,100),tactic}});
    fixture.bind(4,{strategy});
    const auto scholar=fixture.rules.createCharacter(4);
    BattleFixtureSetup initial;
    initial.enemyAction=tt::EnemyDecision::Wait;
    fixture.prepare({{scholar,0,false}},0x5eed,initial);
    const auto itemSkill=fixture.rules.battleItem(groupItem)->skill;
    const auto base=fixture.rules.skill(itemSkill).offensivePower;
    const auto intelligence=tt::combat_arithmetic::adjusted(scholar.intelligence,
        fixture.rules.equipmentStats(scholar).intelligence);
    const auto total = base + tt::combat_arithmetic::percent(base, 30) + intelligence;
    const auto perTarget = tt::combat_arithmetic::percent(total, 70);
    const auto enemyMDef = fixture.rules.enemy(fixture.battle.state.units[4].enemyId).magicDefense;
    const auto expected = tt::combat_arithmetic::hyperbolicDamage(perTarget, total, enemyMDef);
    tt::Inventory bag(content);
    tt::test::installInventorySlots(bag,{{0,{groupItem,1}}});
    fixture.battle.bindInventory(bag);
    bool submitted=false;
    const auto before=fixture.enemyHp();
    fixture.run([&]{
        if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battle.commandItem(0,4,bag.referenceAt(0));
        return submitted&&fixture.enemyHp(5)<before;
    });
    check(before-fixture.enemyHp(4)==expected&&before-fixture.enemyHp(5)==expected&&
          fixture.battle.state.units[0].mp==scholar.mp&&bag.quantity(groupItem)==0,
          "Item power was not split once, used the tactic bonus or spent the wrong resources");
}

void tacticMarkExpiresOnMarkedAction(const tt::Content& content){
    constexpr uint16_t insight=9207;
    for(const bool useItem:{false,true}){
        Harness fixture(content,false);
        fixture.doubleFormation();
        fixture.catalog->traits.push_back(trait(insight,Event::OffensiveActionHit,Effect::WeakenNextTactic,20));
        fixture.bind(4,{insight});
        auto scholar=fixture.rules.createCharacter(4);
        scholar.tactics={33};
        BattleFixtureSetup initial;
        initial.enemyAction=tt::EnemyDecision::Wait;
        fixture.prepare({{scholar,0,false}},0x5eed,initial);
        tt::Inventory bag(content);
        tt::test::installInventorySlots(bag,{{0,{27,1}}});
        fixture.battle.bindInventory(bag);
        bool queued=false;
        fixture.run([&]{
            if(!queued&&!fixture.battle.readyAllies().empty())
                queued=useItem?fixture.battle.commandItem(0,4,bag.referenceAt(0)):
                    fixture.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,33,4}});
            return fixture.battle.state.traitsFor(0).tacticMark().has_value();
        });
        auto trial=fixture.battle.state;
        const auto mark=*trial.traitsFor(0).tacticMark();
        check(mark.target==4&&mark.reduction==20&&fixture.enemyHp(5)<initial.enemyHp,
              "The offensive group action did not mark exactly its first surviving hit");
        tt::CombatRandom random;
        const auto resolve=[&](unsigned attacker,tt::DamageOrigin origin,std::optional<unsigned> serial){
            return tt::combat_traits::settleDamage(trial,fixture.rules.definitions(),random,
                {attacker,0,origin,5,false,serial},0,1000);
        };
        check(resolve(4,tt::DamageOrigin::Tactic,1)==800&&resolve(5,tt::DamageOrigin::Tactic,1)==1000&&
              resolve(4,tt::DamageOrigin::NormalAttack,1)==1000&&resolve(4,tt::DamageOrigin::Tactic,std::nullopt)==1000,
              "The mark modified a different combatant, attack kind or derived action");
        tt::combat_traits::markOffensiveTarget(trial,fixture.rules.definitions(),random,0,5,0);
        check(resolve(4,tt::DamageOrigin::Tactic,1)==1000&&resolve(5,tt::DamageOrigin::Tactic,1)==800,
              "A new hit did not replace the original marked opponent");
        // Mark persists across non-casting actions and clears after 3 direct hits or casting.
        for(int h=0;h<3;++h)
            tt::combat_traits::settleDamage(trial,fixture.rules.definitions(),random,{0,5,tt::DamageOrigin::NormalAttack,0,false,uint8_t(h+2)},0,100);
        check(!trial.traitsFor(0).tacticMark().has_value(),"Kan Po mark did not expire after 3 direct hits");
    }
}

void elementalAttackExchange(const tt::Content& content){
    constexpr uint16_t exchange=9208,elementBonus=9209;
    Harness fixture(content,false);
    fixture.doubleFormation();
    fixture.catalog->traits.push_back(trait(exchange,Event::ActionMemory,Effect::ExchangeAttackElement,25,25));
    fixture.catalog->traits.push_back(trait(elementBonus,Event::DamageDealt,Effect::ElementalDamage,10,15));
    fixture.bind(8,{exchange,elementBonus});
    auto jiangWei=fixture.rules.createCharacter(8);
    jiangWei.tactics={33};
    const auto& skill=fixture.rules.skill(33);
    fixture.catalog->elementalDefense[skill.element-1][0]=2;
    BattleFixtureSetup initial;
    initial.enemyAction=tt::EnemyDecision::Wait;
    initial.enemyElement=1;
    const auto setup=fixture.prepare({{jiangWei,0,false}},0x5eed,initial);
    const auto base=fixture.rules.spellAmounts(33,setup.units[0],&setup.party[0],{setup.units[4],setup.units[5]},{},
                                               false).unsplit;
    const auto withWeakness = [&](uint64_t amount) {
        const auto resisted = tt::combat_arithmetic::boosted(amount, 35);
        return resisted+tt::combat_arithmetic::percent(resisted,25);
    };
    const auto attack=[&](bool cast){
        bool queued=false;
        const std::array<uint64_t,2> before{{fixture.enemyHp(4),fixture.enemyHp(5)}};
        fixture.run([&]{
            if(!queued&&!fixture.battle.readyAllies().empty())
                queued=cast?fixture.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,33,4}}):
                    fixture.battleCommand(0,4);
            return queued&&fixture.enemyHp()<before[0]&&fixture.battle.actionStage()==tt::BattleActionStage::Idle;
        });
        return std::array<uint64_t,2>{before[0]-fixture.enemyHp(4),before[1]-fixture.enemyHp(5)};
    };
    const auto enemyMDef = fixture.rules.enemy(setup.units[4].enemyId).magicDefense;
    const auto afterMDef =
        tt::combat_arithmetic::hyperbolicDamage(tt::combat_arithmetic::percent(base, 70), base, enemyMDef);
    const auto first=attack(true);
    const auto& traits=fixture.battle.state.traitsFor(0);
    check(traits.storedTacticMemory() && traits.storedTacticMemory()->baseDamage == base &&
              traits.storedTacticMemory()->element == skill.element && first[0] == withWeakness(afterMDef) &&
              first[1] == first[0],
          "The stored tactic included final affinity, trait damage or the group divisor");
    const auto normal=attack(false);
    const auto normalBase=traits.storedNormalAttackDamage();
    check(!traits.storedTacticMemory()&&normalBase&&
          normal[0]==normalBase+withWeakness(tt::combat_arithmetic::percent(base,25))&&normal[1]==0,
          "The follow-up on a normal attack reused final damage or applied the bonus more than once");
    const auto group=attack(true);
    const auto expected = withWeakness(afterMDef) + withWeakness(tt::combat_arithmetic::percent(normalBase, 25) / 2);
    check(traits.storedNormalAttackDamage()==0&&group[0]==expected&&group[1]==expected,
          "The stored normal damage was not consumed and split once before elemental settlement");
}

void atbAndSpecialGaugeTraits(const tt::Content& content){
    constexpr uint16_t pressure=9210;
    Harness plain(content),boosted(content);
    boosted.catalog->traits.push_back({pressure,"Pressure fixture","Opening ATB and on-hit drains",{
        traitEffect(Event::OpeningAtb,Effect::InitialAtb,8),
        traitEffect(Event::AttackLanded,Effect::DrainAtb,6),
        traitEffect(Event::AttackLanded,Effect::DrainSpecialGauge,6)}});
    for(const auto& enemy:boosted.catalog->enemies)boosted.catalog->enemyTraits[enemy.id]={pressure};
    auto defender=plain.rules.createCharacter(5);
    defender.recoveryMeter=3;
    const auto baseline=plain.prepare({{defender,0,false}});
    auto prepared=boosted.prepare({{defender,0,false}});
    check(prepared.clock.meters[4]==std::min(33u,unsigned(baseline.clock.meters[4])+8),
          "Opening bonus did not add to the ordinary sampled ATB");
    tt::BattleActions commands;
    prepared.clock.markReady(0);
    check(prepared.clock.queueAlly(0,tt::BattleGuard{},commands),"Could not queue the gauge fixture action");
    const auto prior=prepared.clock.meters[0];
    tt::CombatRandom random;
    tt::combat_traits::attackLanded(prepared,boosted.rules.definitions(),random,4,0,0,tt::StrikeOrigin::ActiveAttack,0,1);
    check(prepared.party[0].recoveryMeter==3&&prepared.clock.meters[0]==std::max(0,int(prior)-6),
          "A hit with no HP loss depleted special gauge or failed to adjust ATB");
    tt::combat_traits::attackLanded(prepared,boosted.rules.definitions(),random,4,0,1,tt::StrikeOrigin::ActiveAttack,1,2);
    check(prepared.party[0].recoveryMeter==0&&prepared.clock.queued(0)&&prepared.clock.acquire()==0&&
          std::holds_alternative<tt::BattleGuard>(commands[0]),
          "Gauge drain went below zero or canceled an already queued command");
}

void enemyTargetAndKillRefund(const tt::Content& content){
    constexpr uint16_t targeting=9211,refund=9212;
    const auto run=[&](bool withRefund){
        Harness fixture(content);
        fixture.singleFormation();
        fixture.catalog->traits.push_back(trait(targeting,Event::EnemyAttackTarget,Effect::PreferLowHpTarget,50));
        fixture.catalog->traits.push_back(trait(refund,Event::EnemyDown,Effect::RefundKillAtb,10));
        for(const auto& enemy:fixture.catalog->enemies)
            fixture.catalog->enemyTraits[enemy.id]=withRefund?std::vector<uint16_t>{targeting,refund}:std::vector<uint16_t>{targeting};
        auto weak=fixture.rules.createCharacter(1);
        const auto healthy=fixture.rules.createCharacter(5);
        weak.hp=weak.maxHp-weak.maxHp/2;
        BattleFixtureSetup initial;
        initial.enemyAttack=20000;
        auto boundary=fixture.prepare({{weak,0,false},{healthy,1,false}},0x5eed,initial);
        tt::CombatRandom random;
        check(tt::combat_traits::preferredEnemyTargets(boundary,fixture.rules.definitions(),random,4,0,{0,1}).empty(),
              "The low-HP selector did not fall back at or above half HP");
        weak.hp=1;
        fixture.prepare({{weak,0,false},{healthy,1,false}},0x5eed,initial);
        const auto& battle=fixture.battle;
        fixture.run([&]{return battle.actionsCompleted==1;});
        check(battle.state.units[0].down()&&battle.state.units[1].hp==healthy.hp&&battle.xpReward==0,
              "The enemy failed to choose its low-health opponent or awarded party XP");
        return battle.state.clock.meters[4];
    };
    const auto plain=run(false),boosted=run(true);
    check(boosted==std::min(33u,unsigned(plain)+10),"Defeating an opponent did not refund enemy ATB after reset");
}

void poisonDurationAndEndOfActionRecovery(const tt::Content& content){
    constexpr uint16_t venom=9213,resilience=9214,recovery=9215;
    Harness fixture(content);
    fixture.singleFormation();
    fixture.catalog->traits.push_back(trait(venom,Event::AttackLanded,Effect::PoisonOnHit));
    fixture.catalog->traits.push_back(trait(resilience,Event::AilmentDuration,Effect::ShortenAilment,50));
    fixture.catalog->traits.push_back({recovery,"Recovery fixture","Clear ailment and regenerate at end of turn",{
        traitEffect(Event::ActionEnd,Effect::CleanseOnActionEnd),
        traitEffect(Event::ActionEnd,Effect::RegenerateOnActionEnd,2)}});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={venom};
    fixture.bind(5,{resilience,recovery});
    fixture.catalog->effectChance.minPercent=100;
    auto defender=fixture.rules.createCharacter(5);
    defender.hp/=2;
    auto immune=defender;
    immune.equipment[4]=349;
    auto guarded=fixture.prepare({{immune,0,false}});
    tt::CombatRandom random;
    auto rolls=random.statuses();
    check(fixture.rules.tryAilment(guarded,4,0,tt::SkillOperation::Poison,rolls)!=tt::AilmentAttempt::Applied&&
          !guarded.units[0].ailment.present(),"Venom's status path ignored ailment immunity");
    fixture.prepare({{defender,0,false}});
    const auto& battle=fixture.battle;
    fixture.run([&]{return battle.actionsCompleted==1;});
    const auto turns=battle.state.units[0].ailment.turns();
    check(battle.state.units[0].ailment.has(tt::CombatStatus::Poison)&&turns>0&&turns<=10&&
          tt::combat_traits::shortenedAilmentDuration(battle.state,fixture.rules.definitions(),0,3)==1,
          "The on-hit poison missed the shared ailment rules or rounded duration incorrectly");
    fixture.run([&]{return battle.actionsCompleted==2;});
    check(battle.state.units[0].ailment.turns()==turns&&
          battle.state.traitsFor(4).activations(venom,Event::AttackLanded,Effect::PoisonOnHit)==1,
          "A second poison attack spent a roll or refreshed an existing ailment");
    bool guarding=false;
    uint64_t before=0;
    fixture.run([&]{
        if(!guarding&&!battle.readyAllies().empty()){
            before=battle.state.units[0].hp;
            guarding=fixture.battle.command({0,tt::BattleGuard{}});
        }
        return guarding&&!battle.state.units[0].ailment.present();
    });
    check(battle.state.units[0].hp==before+tt::combat_arithmetic::percent(defender.maxHp,2),
          "Action-end cleansing or capped regeneration failed");
}

void traitSealActsOnTheOpeningHit(const tt::Content& content){
    constexpr uint16_t opening=9216,seal=9217,defenses=9218;
    const auto setup=[&](Harness& fixture,bool storySpecial,uint64_t hp=1){
        fixture.singleFormation();
        fixture.catalog->traits.push_back(trait(opening,Event::BattleStart,Effect::FreeStrike));
        fixture.catalog->traits.push_back(trait(seal,Event::NormalAttackHit,Effect::SealCombatTraits,3));
        auto endure=traitEffect(Event::LethalDamage,Effect::SurviveLethalDamage,1);
        endure.maxUses=1;
        fixture.catalog->traits.push_back({defenses,"Seal fixture","Final damage, lethal protection and counter",{
            traitEffect(Event::DamageTaken,Effect::DamagePercent,-50),endure,
            traitEffect(Event::AttackReceived,Effect::CounterStrike,60)}});
        for(const auto& enemy:fixture.catalog->enemies){
            fixture.catalog->enemyTraits[enemy.id]={defenses};
            if(storySpecial)fixture.catalog->storySpecialEnemies.insert(enemy.id);
        }
        fixture.bind(7,{opening,seal});
        BattleFixtureSetup initial;
        initial.enemyHp=hp;
        initial.enemyAction=tt::EnemyDecision::Wait;
        fixture.prepare({{fixture.rules.createCharacter(7),0,false}},0x5eed,initial);
    };
    Harness vulnerable(content),protectedScene(content);
    setup(vulnerable,false);
    vulnerable.run([&]{return vulnerable.battle.phase==tt::BattlePhase::Victory;});
    const auto& battle=vulnerable.battle;
    const auto& opponent=battle.state.traitsFor(4);
    check(battle.actionsCompleted==0&&battle.state.units[4].down()&&
          battle.state.traitsFor(0).activations(seal,Event::NormalAttackHit,Effect::SealCombatTraits)==1&&
          opponent.activations(defenses,Event::DamageTaken,Effect::DamagePercent)==0&&
          opponent.activations(defenses,Event::LethalDamage,Effect::SurviveLethalDamage)==0,
          "Opening seal did not suppress final damage and lethal protection on the triggering hit");
    setup(protectedScene,true);
    protectedScene.run([&]{
        return protectedScene.battle.state.traitsFor(4).activations(defenses,Event::LethalDamage,Effect::SurviveLethalDamage)==1;
    });
    check(protectedScene.enemyHp()==1&&!protectedScene.battle.state.traitsFor(4).sealed()&&
          protectedScene.battle.state.traitsFor(0).activations(seal,Event::NormalAttackHit,Effect::SealCombatTraits)==0,
          "A story-special enemy lost protection to the seal");

    Harness nextAction(content);
    setup(nextAction,false,1000000);
    nextAction.run([&]{return nextAction.battle.state.traitsFor(4).sealed();});
    check(nextAction.battle.actionsCompleted==0,"Opening attack consumed a main action");
    nextAction.run([&]{return nextAction.battle.actionsCompleted==1;});
    const auto& after1=nextAction.battle.state.traitsFor(4);
    check(after1.sealed(),"Seal expired prematurely after only 1 target turn");
    nextAction.run([&]{return nextAction.battle.actionsCompleted==3;});
    const auto& after3=nextAction.battle.state.traitsFor(4);
    check(!after3.sealed(),"The target's third active turn did not end the opening seal");
}

void traitSealExpiryAndRecovery(const tt::Content& content){
    constexpr uint16_t seal=9219,defenses=9220;
    Harness fixture(content);
    fixture.singleFormation();
    fixture.catalog->traits.push_back(trait(seal,Event::NormalAttackHit,Effect::SealCombatTraits,3));
    fixture.catalog->traits.push_back({defenses,"Seal recovery fixture","Resistance and counter",{
        traitEffect(Event::PhysicalDefense,Effect::PhysicalDefensePercent,60),
        traitEffect(Event::AttackReceived,Effect::CounterStrike,60),
        traitEffect(Event::ActionEnd,Effect::CleanseOnActionEnd)}});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={defenses};
    fixture.bind(7,{seal});
    fixture.catalog->effectChance.minPercent=100;
    auto battle=fixture.prepare({{fixture.rules.createCharacter(7),0,false},{fixture.rules.createCharacter(5),1,false}});
    const auto& catalog=fixture.rules.definitions();
    tt::CombatRandom random;
    auto rolls=random.statuses();
    check(fixture.rules.tryAilment(battle,0,4,tt::SkillOperation::Poison,rolls)==tt::AilmentAttempt::Applied,
          "The seal fixture could not establish an existing poison status");
    const auto hit=[&](unsigned action){tt::combat_traits::sealOnNormalHit(battle,catalog,random,0,4,0,action);};
    const auto finish=[&](unsigned actor,unsigned action){tt::combat_traits::advanceTraitSeals(battle,actor,action);};
    const auto& opponent=battle.traitsFor(4);
    const auto uses=[&]{return battle.traitsFor(0).activations(seal,Event::NormalAttackHit,Effect::SealCombatTraits);};
    hit(10);
    // Allied actions do not decrement the target's 3-turn seal.
    finish(0,10);
    finish(1,11);
    finish(1,12);
    finish(0,13);
    hit(13);
    check(opponent.sealed()&&uses()==1&&tt::combat_traits::physicalDefenseBonus(battle,catalog,random,4,0)==0,
          "Seal counted allied turns, refreshed from a hit or left defense active");
    std::vector<tt::DerivedAction> reactions;
    uint64_t reflected=0;
    tt::combat_traits::attackReceived(battle,catalog,random,4,0,50,tt::StrikeOrigin::ActiveAttack,0,12,reflected,reactions);
    tt::combat_traits::actionEnd(battle,catalog,random,4,0,14,reactions);
    check(reactions.empty()&&battle.units[4].ailment.has(tt::CombatStatus::Poison),
          "Seal allowed a counter or removed an existing ailment");

    finish(4,14);
    check(opponent.sealed(),"Seal expired after 1 target turn");
    finish(4,15);
    check(opponent.sealed(),"Seal expired after 2 target turns");
    finish(4,16);
    check(!opponent.sealed()&&opponent.canBeSealed()&&
          tt::combat_traits::physicalDefenseBonus(battle,catalog,random,4,0)==60,
          "Target's third action did not expire the seal");
    hit(17);
    check(opponent.sealed()&&uses()==2,"Seal could not be reapplied after expiry");
}

void openingStrike(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9300,tt::TraitEvent::BattleStart,tt::TraitEffectKind::FreeStrike));
    fixture.bind(1,{9300});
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
    fixture.catalog->traits.push_back(trait(9302,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,20));
    fixture.catalog->traits.push_back(trait(9303,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,10));
    fixture.catalog->characterTraits[1]={tt::CharacterTraitBinding{9302,18},tt::CharacterTraitBinding{9303}};
    fixture.catalog->characterTraits[7]={tt::CharacterTraitBinding{9302,40}};
    tt::PartyRoster party(fixture.rules);
    party.recruit(1);
    party.recruit(7);
    party.setFormation({7,1,0,0,0,0,0,0});
    party.replaceRecord(1,party.characterAtLevel(1,17));

    const auto prepare = [&] {
        tt::CombatRandom random;
        return fixture.rules.prepareBattle(512, tt::FormationBattle{ 0 },
                                           { { party.character(7), 0, false }, { party.character(1), 1, false } },
                                           random);
    };
    const auto before=prepare();
    check(before.party[0].level==55&&before.traitsFor(0).bindings()==std::vector<uint16_t>{9302},
          "Newly recruited level-55 Ma Chao lacked his unlocked trait");
    check(before.traitsFor(1).bindings()==std::vector<uint16_t>{9303},
          "Level-17 Liu Bei activated the gated trait or lost the ungated trait");

    const auto& record=party.character(1);
    const auto growth=fixture.rules.gainExperience(record,record.remainingXp);
    party.replaceRecord(1,tt::Character{growth.character,growth.character.maxHp,growth.character.maxMp});
    const auto after=prepare();
    check(after.party[1].level==18&&after.traitsFor(1).bindings()==std::vector<uint16_t>{9302,9303},
          "A new encounter at level 18 failed to activate Liu Bei's trait");
    check(before.traitsFor(1).bindings()==std::vector<uint16_t>{9303}&&after.traitsFor(1).activations(9302,Event::DamageDealt,Effect::DamagePercent)==0,
          "Unlock changed a previous encounter or inherited its trigger state");
}

void enemyThirdTrait(const tt::Content& content){
    Harness fixture(content);
    fixture.singleFormation();
    fixture.catalog->traits.push_back(trait(9301,tt::TraitEvent::BattleStart,tt::TraitEffectKind::FreeStrike));
    fixture.catalog->traits.push_back(trait(9350,Event::HealCast,Effect::TacticHealthRecovery,10));
    fixture.catalog->traits.push_back(trait(9351,Event::AttackMissed,Effect::HitReroll));
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={9350,9351,9301};
    const auto hero=fixture.character();
    const auto setup=fixture.prepare({{hero,0,false}});
    check(setup.traitsFor(4).bindings()==std::vector<uint16_t>{9350,9351,9301},"Battle preparation lost the third enemy trait");
    fixture.runOpening();
    fixture.run([&]{return fixture.battle.state.units[0].hp<hero.hp;},400,
                "Third enemy trait did not land its opening strike");
    const auto& traits=fixture.battle.state.traitsFor(4);
    check(traits.activations(9350,Event::HealCast,Effect::TacticHealthRecovery)==0&&
          traits.activations(9351,Event::AttackMissed,Effect::HitReroll)==0&&
          traits.activations(9301,Event::BattleStart,Effect::FreeStrike)==1,"Opening attack used the wrong effect counter");
    check(fixture.battle.actionsCompleted==0,"Third enemy trait consumed a main action");
}

void counterStrikes(const tt::Content& content){
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(9400,tt::TraitEvent::AttackReceived,tt::TraitEffectKind::CounterStrike));
    fixture.bind(1,{9400});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={9400};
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
    const auto protectedAndCountered=[](const tt::CombatantTraits& traits){
        return traits.activations(9500,Event::AttackResolving,Effect::GuardSubstitute)==1&&
               traits.activations(9501,Event::AttackReceived,Effect::CounterStrike)==1;
    };
    check(protectedAndCountered(fixture.battle.state.traitsFor(0))!=
          protectedAndCountered(fixture.battle.state.traitsFor(1)),
          "Both configured traits should activate for exactly one character");
}

void conditionalGuard(const tt::Content& content){
    Harness fixture(content);
    constexpr uint16_t rescue=9502;
    auto guard=traitEffect(Event::AttackResolving,Effect::GuardSubstitute,30,40,0);
    guard.lowHpGuardProbability=100;
    fixture.catalog->traits.push_back({rescue,"Guard fixture","Protect a low-health ally",{guard}});
    fixture.bind(5,{rescue});
    auto ally=fixture.rules.createCharacter(1);
    auto protector=fixture.rules.createCharacter(5);
    const auto targetAtMost=tt::combat_arithmetic::percent(ally.maxHp,30);
    const auto protectorMinimum=tt::combat_arithmetic::percent(protector.maxHp,40);
    const auto protectedCombatant=[&](uint64_t allyHp,uint64_t protectorHp){
        ally.hp=allyHp;
        protector.hp=protectorHp;
        auto setup=fixture.prepare({{ally,0,false},{protector,1,false}});
        tt::DamageModifiers modifiers;
        tt::CombatRandom random;
        return tt::combat_traits::resolveAttack(setup,fixture.rules.definitions(),random,4,0,0,modifiers);
    };
    check(protectedCombatant(targetAtMost,protectorMinimum+1)==1&&
          protectedCombatant(targetAtMost+1,protectorMinimum+1)==0&&
          protectedCombatant(targetAtMost,protectorMinimum)==0,
          "Guard did not respect the protected ally's inclusive HP and the protector's exclusive HP thresholds");
}

void followUpReplacesDefeatedTarget(const tt::Content& content){
    constexpr uint16_t followUp=9680;
    Harness fixture(content);
    fixture.doubleFormation();
    auto extra=traitEffect(Event::AttackLanded,Effect::ComboStrike,100);
    extra.replaceDefeatedTarget=true;
    fixture.catalog->traits.push_back({followUp,"Follow-up fixture","Retarget a defeated opponent",{extra}});
    fixture.bind(2,{followUp});
    BattleFixtureSetup initial;
    initial.enemyHp=1;
    const auto guanYu=fixture.character(2);
    check(guanYu.level==5000,"Follow-up fixture uses level-5000 Guan Yu");
    fixture.prepare({{guanYu,0,false}},0x5eed,initial);
    const auto& enemy=fixture.rules.enemy(fixture.battle.state.units[4].enemyId);
    bool submitted=false;
    fixture.run([&]{
        if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
        return fixture.battle.phase==tt::BattlePhase::Victory;
    },4000,"Follow-up did not defeat the second opponent after the original target fell");
    const auto& battle=fixture.battle;
    check(submitted&&battle.actionsCompleted==1&&battle.xpReward==2ull*enemy.xpReward&&
          battle.goldReward==2u*enemy.goldReward,"Two opponents did not settle once in the same main action");
    check(battle.state.traitsFor(0).activations(followUp,Event::AttackLanded,Effect::ComboStrike)==1,
          "A follow-up attack triggered another follow-up");
}

void splashAfterFollowUp(const tt::Content& content){
    constexpr uint16_t cleave=9684,followUp=9685,stubborn=9686;
    Harness fixture(content);
    auto extra=traitEffect(Event::AttackLanded,Effect::ComboStrike,100);
    extra.replaceDefeatedTarget=true;
    auto survive=traitEffect(Event::LethalDamage,Effect::SurviveLethalDamage,1);
    survive.maxUses=1;
    fixture.catalog->traits.push_back(trait(cleave,Event::AttackLanded,Effect::SplashAttack,50,2));
    fixture.catalog->traits.push_back({followUp,"Follow-up fixture","Replace defeated target",{extra}});
    fixture.catalog->traits.push_back({stubborn,"Survival fixture","First fatal hit",{survive}});
    for(auto& encounter:fixture.catalog->formations){
        if(encounter.kind!=0||encounter.members.empty())continue;
        const auto primary=encounter.members.front();
        auto secondary=primary;
        secondary.enemy=7;
        encounter.members={primary,secondary,secondary};
        fixture.catalog->enemyTraits[secondary.enemy]={stubborn};
    }
    fixture.bind(2,{cleave,followUp});
    BattleFixtureSetup initial;
    initial.enemyHp=1;
    const auto guanYu=fixture.character(2);
    check(guanYu.level==5000,"Splash fixture uses level-5000 Guan Yu");
    fixture.prepare({{guanYu,0,false}},0x5eed,initial);
    bool submitted=false,sawFirstSplash=false;
    fixture.run([&]{
        if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
        const auto& battle=fixture.battle;
        if(battle.state.units[4].down()&&battle.state.units[5].hp==1&&battle.state.units[6].hp==1)
            sawFirstSplash=battle.state.traitsFor(5).activations(stubborn,Event::LethalDamage,Effect::SurviveLethalDamage)==1&&
                           battle.state.traitsFor(6).activations(stubborn,Event::LethalDamage,Effect::SurviveLethalDamage)==1;
        return battle.phase==tt::BattlePhase::Victory;
    });
    const auto& battle=fixture.battle;
    const auto& traits=battle.state.traitsFor(0);
    check(sawFirstSplash&&battle.actionsCompleted==1&&
          traits.activations(cleave,Event::AttackLanded,Effect::SplashAttack)==2&&
          traits.activations(followUp,Event::AttackLanded,Effect::ComboStrike)==1,
          "Splash was limited by main HP, recursed, or failed to trigger on the follow-up");
}

void splashUsesEachTargetsDefense(const tt::Content& content){
    constexpr uint16_t splash=9687,armor=9688;
    Harness fixture(content);
    fixture.catalog->traits.push_back(trait(splash,Event::AttackLanded,Effect::SplashAttack,50,2));
    fixture.catalog->traits.push_back(trait(armor,Event::PhysicalDefense,Effect::PhysicalDefensePercent,100));
    for(auto& encounter:fixture.catalog->formations){
        if(encounter.kind!=0||encounter.members.empty())continue;
        const auto primary=encounter.members.front();
        auto protectedTarget=primary;
        protectedTarget.enemy=7;
        encounter.members={primary,primary,protectedTarget};
    }
    fixture.catalog->enemyTraits[7]={armor};
    fixture.bind(2,{splash});
    BattleFixtureSetup initial;
    initial.enemyDefense = 10000;
    fixture.prepare({{fixture.character(2),0,false}},0x5eed,initial);
    bool submitted=false;
    fixture.run([&]{
        if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
        return fixture.enemyHp(6)<initial.enemyHp;
    });
    const auto primaryLoss=initial.enemyHp-fixture.enemyHp(4);
    const auto unarmoredLoss=initial.enemyHp-fixture.enemyHp(5);
    const auto armoredLoss=initial.enemyHp-fixture.enemyHp(6);
    // Secondary targets take 50% of damage recomputed against their own defense (100 vs 200) with 96%..103% float.
    const auto splashMin = tt::combat_arithmetic::percent(primaryLoss, 46);
    const auto splashMax = tt::combat_arithmetic::percent(primaryLoss, 54);
    check(unarmoredLoss >= splashMin && unarmoredLoss <= splashMax && armoredLoss > 0 && armoredLoss < unarmoredLoss,
          "Splash did not apply its damage percentage after each secondary target's own defense");
}

void derivedAttackPower(const tt::Content& content){
    const auto run=[&](unsigned power){
        Harness fixture(content);
        fixture.singleFormation();
        fixture.catalog->traits.push_back(trait(9681,Event::AttackLanded,Effect::ComboStrike,power));
        fixture.bind(1,{9681});
        fixture.prepare({{fixture.character(),0,false}});
        bool submitted=false;
        std::vector<uint64_t> losses;
        auto previousHp=fixture.enemyHp();
        fixture.run([&]{
            if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
            if(const auto hp=fixture.enemyHp();hp<previousHp){
                losses.push_back(previousHp-hp);
                previousHp=hp;
            }
            return losses.size()==2&&fixture.battle.actionStage()==tt::BattleActionStage::Idle;
        });
        check(fixture.battle.state.traitsFor(0).activations(9681,Event::AttackLanded,Effect::ComboStrike)==1,
              "Power fixture triggered more than one follow-up");
        return losses;
    };
    const auto full=run(100),reduced=run(60);
    check(full[0]==reduced[0]&&reduced[1]==tt::combat_arithmetic::percent(full[1],60),
          "Derived attack power affected the main attack or failed to scale the follow-up");
}

void firstLethalHit(const tt::Content& content){
    constexpr uint16_t stubborn=9683;
    Harness fixture(content);
    fixture.singleFormation();
    auto protect=traitEffect(Event::LethalDamage,Effect::SurviveLethalDamage,1);
    protect.maxUses=1;
    fixture.catalog->traits.push_back({stubborn,"Survival fixture","First fatal hit",{protect}});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={stubborn};
    BattleFixtureSetup initial;
    initial.enemyHp=5;
    const auto zhangFei=fixture.character(3);
    check(zhangFei.level==5000,"Lethal-hit fixture uses level-5000 Zhang Fei");
    fixture.prepare({{zhangFei,0,false}},0x5eed,initial);
    const auto strikeUntil=[&](auto reached){
        bool queued=false;
        fixture.run([&]{
            if(!queued&&!fixture.battle.readyAllies().empty())queued=fixture.battleCommand(0,4);
            return queued&&reached();
        });
    };
    strikeUntil([&]{return fixture.enemyHp()==1&&fixture.battle.actionStage()==tt::BattleActionStage::Idle;});
    const auto& battle=fixture.battle;
    check(battle.xpReward==0&&battle.goldReward==0&&battle.phase==tt::BattlePhase::Running&&
          battle.state.traitsFor(4).activations(stubborn,Event::LethalDamage,Effect::SurviveLethalDamage)==1,
          "First lethal attack did not preserve the opponent with no rewards");
    strikeUntil([&]{return battle.phase==tt::BattlePhase::Victory;});
    const auto& enemy=fixture.rules.enemy(battle.state.units[4].enemyId);
    check(battle.xpReward==enemy.xpReward&&battle.goldReward==enemy.goldReward&&battle.state.units[4].down(),
          "Defeat after lethal protection did not settle the opponent once");
}

void postDamageEffects(const tt::Content& content){
    Harness lifesteal(content),reflection(content);
    lifesteal.catalog->traits.push_back(trait(9700,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::LifestealPercent,50));
    lifesteal.bind(1,{9700});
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
    reflection.bind(1,{9701});
    auto composed=traitEffect(Event::DamageTaken,Effect::DamagePercent,-35);
    composed.damageFilter=tt::DamageFilter::PhysicalOrTactic;
    reflection.catalog->traits.push_back({9702,"Composure fixture","Direct damage reduction",{composed}});
    for(const auto& enemy:reflection.catalog->enemies)reflection.catalog->enemyTraits[enemy.id]={9702};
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
    check(reflection.battle.state.traitsFor(4).activations(9702,Event::DamageTaken,Effect::DamagePercent)==0,
          "Independent reflection triggered physical or tactic reduction");

    Harness capped(content);
    capped.catalog->traits.push_back(trait(9703,Event::AttackReceived,Effect::ReflectPercent,10,15));
    for(const auto& enemy:capped.catalog->enemies)capped.catalog->enemyTraits[enemy.id]={9703};
    const auto attacker=capped.character();
    auto prepared=capped.prepare({{attacker,0,false}});
    uint64_t reflected=0;
    std::vector<tt::DerivedAction> requests;
    tt::CombatRandom random;
    tt::combat_traits::attackReceived(prepared,capped.rules.definitions(),random,4,0,attacker.maxHp*2,
                                    tt::StrikeOrigin::ActiveAttack,0,1,reflected,requests);
    check(reflected==tt::combat_arithmetic::percent(attacker.maxHp,15)&&requests.empty(),
          "Physical reflection exceeded its attacker maximum HP cap");
}

void rendingAttack(const tt::Content& content){
    constexpr uint16_t rend=9689,stubborn=9690;
    const auto hit = [](Harness& fixture, uint64_t targetHp, uint8_t initialStacks = 3) {
        fixture.singleFormation();
        BattleFixtureSetup initial;
        initial.enemyHp = targetHp;
        const auto hero = fixture.character(3);
        check(hero.level == 5000, "Rending attack fixture uses level-5000 Zhang Fei");
        fixture.prepare({ { hero, 0, false } }, 0x5eed, initial);
        if(initialStacks) fixture.battle.state.traitsFor(4).applyIntimidate(initialStacks);
        bool submitted = false;
        fixture.run([&] {
            if(!submitted && !fixture.battle.readyAllies().empty()) submitted = fixture.battleCommand(0, 4);
            return submitted && fixture.enemyHp() < targetHp;
        });
        return fixture.enemyHp();
    };
    const auto bind = [&](Harness& fixture) {
        auto exec = traitEffect(Event::PrimaryAttackSettled, Effect::ExecuteThreshold, 15, 5);
        exec.bossStrengthMultiplier = 4;
        fixture.catalog->traits.push_back(
            { rend,
              "Rending fixture",
              "Intimidate detonation and threshold execution",
              { traitEffect(Event::PrimaryAttackSettled, Effect::IntimidateDetonate, 9, 300), exec } });
        fixture.bind(3, { rend });
    };
    Harness baseline(content), capped(content), normal(content), story(content), protectedTarget(content);
    constexpr uint64_t highHp = 1000000000;
    const auto primary = highHp - hit(baseline, highHp, 0);
    bind(capped);
    const auto hero = capped.character(3);
    const auto strength = hero.strength + capped.rules.equipmentStats(hero).attack;
    check(hit(capped, highHp, 3) == highHp - primary - strength * 3 &&
              capped.battle.state.traitsFor(4).intimidate() == 0,
          "Intimidate detonation did not cap at 300% total strength or clear stacks");
    const auto woundedHp = primary + primary / 10;
    bind(normal);
    check(hit(normal, woundedHp, 0) == 0, "Normal enemy execution did not resolve below 15% max HP");
    bind(story);
    for(const auto& enemy : story.catalog->enemies) story.catalog->storySpecialEnemies.insert(enemy.id);
    const auto remaining = woundedHp - primary;
    check(hit(story, woundedHp, 3) == remaining - remaining * 9 / 100,
          "A story-special enemy was executed or lost its intimidate detonation damage");
    auto thresholdFixture = story.battle.state;
    auto bossCatalog = *story.catalog;
    bossCatalog.storySpecialEnemies.clear();
    bossCatalog.enemy(thresholdFixture.units[4].enemyId).role = tt::rules::EnemyRole::Boss;
    thresholdFixture.units[4].hp = tt::combat_arithmetic::percent(woundedHp, 5);
    const auto minimumStrength = (thresholdFixture.units[4].hp + 3) / 4;
    tt::CombatRandom random;
    check(!tt::combat_traits::executeAfterNormalAttack(thresholdFixture, bossCatalog, random, 0, 4, minimumStrength - 1,
                                                       0) &&
              tt::combat_traits::executeAfterNormalAttack(thresholdFixture, bossCatalog, random, 0, 4, minimumStrength,
                                                          0),
          "Boss execution did not enforce the four-times-strength threshold");
    auto healthyTarget = capped.battle.state;
    check(!tt::combat_traits::executeAfterNormalAttack(healthyTarget, capped.rules.definitions(), random, 0, 4,
                                                       std::numeric_limits<uint64_t>::max(), 0),
          "Execution ignored the maximum HP threshold");
    bind(protectedTarget);
    auto survive = traitEffect(Event::LethalDamage, Effect::SurviveLethalDamage, 1);
    survive.maxUses = 1;
    protectedTarget.catalog->traits.push_back({ stubborn, "Survival fixture", "First lethal attack", { survive } });
    for(const auto& enemy : protectedTarget.catalog->enemies)
        protectedTarget.catalog->enemyTraits[enemy.id] = { stubborn };
    check(hit(protectedTarget, woundedHp, 0) == 1 && protectedTarget.battle.xpReward == 0,
          "Execution skipped first-lethal protection or credited rewards early");
}

void defenseBonusAndRepeatedTactic(const tt::Content& content){
    constexpr uint16_t dragon=9691,repeat=9692;
    Harness baseline(content),modified(content),spell(content,false);
    const auto bindDragon = [&](Harness& fixture) {
        fixture.catalog->traits.push_back({ dragon,
                                            "Defense fixture",
                                            "Direct reduction, defense-to-attack and 80% counter",
                                            { traitEffect(Event::DamageTaken, Effect::DamagePercent, -25),
                                              traitEffect(Event::AttackResolving, Effect::DefenseToAttackPercent, 35),
                                              traitEffect(Event::DirectDamageReceived, Effect::CounterStrike, 80) } });
        fixture.bind(5,{dragon});
    };
    const auto hero=baseline.rules.createCharacter(5);
    const auto normalDamage=[&](Harness& fixture){
        fixture.singleFormation();
        BattleFixtureSetup initial;
        initial.enemyAction=tt::EnemyDecision::Wait;
        fixture.prepare({{hero,0,false}},0x5eed,initial);
        bool submitted=false;
        const auto before=fixture.enemyHp();
        fixture.run([&]{
            if(!submitted&&!fixture.battle.readyAllies().empty())submitted=fixture.battleCommand(0,4);
            return submitted&&fixture.enemyHp()<before;
        });
        return before-fixture.enemyHp();
    };
    bindDragon(modified);
    const auto plainHit=normalDamage(baseline),dragonHit=normalDamage(modified);
    check(dragonHit > plainHit, ("Defense-to-attack did not increase damage: " + std::to_string(dragonHit) + " vs " +
                                 std::to_string(plainHit))
                                    .c_str());

    bindDragon(spell);
    spell.singleFormation();
    spell.catalog->traits.push_back(trait(repeat,Event::OffensiveTacticLanded,Effect::RepeatOffensiveTactic,50));
    for(const auto& enemy:spell.catalog->enemies)spell.catalog->enemyTraits[enemy.id]={repeat};
    BattleFixtureSetup initial;
    initial.enemyAction=tt::EnemyDecision::Cast;
    const auto setup=spell.prepare({{hero,0,false}},0x5eed,initial);
    const auto amount=[&](unsigned power){
        const auto raw=spell.rules.spellAmounts(30,setup.units[4],nullptr,{setup.units[0]},{setup.party[0]},false,
                                               power).perTarget.front();
        return tt::combat_arithmetic::reduced(raw, 25);
    };
    unsigned hits=0;
    auto previousHp=hero.hp;
    spell.run([&]{
        const auto& battle=spell.battle;
        if(const auto hp=battle.state.units[0].hp;hp<previousHp){
            ++hits;
            const auto expected=hits==1?amount(100):amount(50);
            check(previousHp-hp==expected,"Tactic power or direct-damage reduction was applied at the wrong stage");
            previousHp=hp;
        }
        return hits==2&&battle.actionStage()==tt::BattleActionStage::Idle;
    });
    const auto& battle=spell.battle;
    check(battle.actionsCompleted==1&&battle.state.units[4].mp==setup.units[4].mp-spell.rules.skill(30).mpCost&&
          battle.state.traitsFor(4).activations(repeat,Event::OffensiveTacticLanded,Effect::RepeatOffensiveTactic)==1,
          "The extra tactic consumed a main action, charged MP again or recursed");
    check(battle.state.traitsFor(0).activations(dragon, Event::DirectDamageReceived, Effect::CounterStrike) == 1 &&
              spell.enemyHp() < setup.units[4].hp,
          "Direct-damage counter did not trigger exactly once after surviving the enemy spell");
}

void killAndDerivedRewards(const tt::Content& content){
    Harness combo(content),deadTarget(content);
    combo.singleFormation();
    deadTarget.singleFormation();
    combo.catalog->traits.push_back(trait(9800,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::ComboStrike));
    combo.bind(1,{9800});
    BattleFixtureSetup mortal;
    mortal.enemyHp=1;
    combo.prepare({{combo.character(),0,false}},0x5eed,mortal);
    combo.runOpening();
    combo.pauseAll();
    combo.ready(0);
    check(combo.battleCommand(0,4),"Could not queue combo fixture attack");
    combo.run([&]{return combo.battle.phase==tt::BattlePhase::Victory;},4000,"Combo kill did not finish the battle");
    const auto& enemy = combo.catalog->enemy(combo.battle.state.units[4].enemyId);
    check(combo.battle.actionsCompleted==1,"Combo derived action was counted as a main action");
    check(combo.battle.goldReward==enemy.goldReward&&combo.battle.xpReward==enemy.xpReward,
          "Derived kill duplicated enemy rewards");

    deadTarget.catalog->traits.push_back(trait(9801,tt::TraitEvent::AttackLanded,tt::TraitEffectKind::ComboStrike));
    deadTarget.bind(1,{9801});
    deadTarget.prepare({{deadTarget.character(),0,false}},0x5eed,mortal);
    deadTarget.runOpening();
    deadTarget.pauseAll();
    deadTarget.allyAttack();
    deadTarget.run([&]{return deadTarget.battle.phase==tt::BattlePhase::Victory;},4000,
                   "Dead derived target did not finish the battle");
    check(deadTarget.battle.actionsCompleted==1,"Cancelled derived action disturbed the main action count");
}

void limitsProbabilityAndState(const tt::Content& content){
    Harness baseline(content),once(content),cooling(content);
    once.catalog->traits.push_back(trait(9910,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,100));
    once.catalog->traits.back().effects.front().maxUses=1;
    once.bind(1,{9910});
    cooling.catalog->traits.push_back(trait(9911,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,100));
    cooling.catalog->traits.back().effects.front().cooldownSteps=1000;
    cooling.bind(1,{9911});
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
    chance.catalog->traits.push_back(trait(9912,tt::TraitEvent::DamageDealt,tt::TraitEffectKind::DamagePercent,100,
                                           0,5));
    chance.bind(1,{9912});
    const auto setup=chance.prepare(participants);
    const tt::DamageContext hit{0,4,tt::DamageOrigin::NormalAttack};
    unsigned fired=0;
    for(unsigned seed=0;seed<100;++seed){
        chance.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(uint16_t(seed*257+1))));
        const auto before=chance.battle.random.snapshot();
        const auto settled=tt::combat_traits::settleDamage(chance.battle.state,*chance.catalog,chance.battle.random,hit,0,100);
        if(settled==200)fired++;
        else
            check(chance.battle.random.snapshot() != before, "Failed trait chance did not consume randomness");
    }
    check(fired>0&&fired<100,"Five-percent trait chance never varied");
    chance.catalog->traits.back().effects.front().probability=100;
    for(unsigned seed=0;seed<20;++seed){
        chance.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(uint16_t(seed*131+7))));
        check(tt::combat_traits::settleDamage(chance.battle.state,*chance.catalog,chance.battle.random,hit,0,100)==200,
              "Hundred-percent trait failed to activate");
        check(chance.battle.state.traitsFor(0).activations(9912,Event::DamageDealt,Effect::DamagePercent)==1,"Trait activation was not recorded");
    }
    chance.battle.beginPrepared(setup,{});
    check(chance.battle.state.traitsFor(0).activations(9912,Event::DamageDealt,Effect::DamagePercent)==0,"Battle-local trait state leaked into a new battle");
}

void widenedTraitLimitsPreserveCounterOrder(const tt::Content& content) {
    constexpr uint16_t first = 9970, second = 9971;
    Harness fixture(content);
    auto early = traitEffect(Event::AttackReceived, Effect::CounterStrike, 60);
    auto late = traitEffect(Event::AttackReceived, Effect::CounterStrike, 80);
    early.priority = -129;
    early.maxUses = 256;
    late.priority = 128;
    late.cooldownSteps = 65536;
    fixture.catalog->traits.push_back({ first, "First counter", "Fixture", { early } });
    fixture.catalog->traits.push_back({ second, "Second counter", "Fixture", { late } });
    fixture.bind(1, { first, second });
    const auto setup = fixture.prepare({ { fixture.character(), 0, false } });
    const auto counter = [&](tt::CombatSetup& battle, unsigned elapsed) {
        tt::CombatRandom random(12);
        const auto before = random.snapshot();
        uint64_t reflected = 0;
        std::vector<tt::DerivedAction> actions;
        tt::combat_traits::attackReceived(battle, *fixture.catalog, random, 0, 4, 1, tt::StrikeOrigin::ActiveAttack,
                                          elapsed, elapsed, reflected, actions);
        check(reflected == 0 && random.snapshot() == before, "Counter limits changed reflection or random sampling");
        std::vector<unsigned> power;
        for(const auto& action : actions) {
            check(action.origin == tt::StrikeOrigin::Counter && action.target == 4 && action.sourceSerial == elapsed,
                  "Counter no longer emitted a derived strike with its source and target");
            power.push_back(action.powerPercent);
        }
        return power;
    };
    auto battle = setup;
    constexpr unsigned start = UINT32_MAX - 100;
    check(counter(battle, start) == std::vector<unsigned>{ 80, 60 }, "Wide priorities were sorted as signed bytes");
    for(unsigned tick = 1; tick < 256; ++tick)
        check(counter(battle, start + tick) == std::vector<unsigned>{ 60 }, "Wide max-use or cooldown fired too early");
    check(counter(battle, start + 256).empty(), "Counter kept firing after all 256 uses");
    check(counter(battle, start + 65535).empty(), "Counter resumed one tick before the cooldown boundary");
    check(counter(battle, start + 65536) == std::vector<unsigned>{ 80 },
          "Counter did not resume after the wide cooldown");
    fixture.catalog->traits.front().effects.front().priority = late.priority;
    battle = setup;
    check(counter(battle, 0) == std::vector<unsigned>{ 60, 80 }, "Equal priority changed declared counter order");

    auto protect = traitEffect(Event::LethalDamage, Effect::SurviveLethalDamage);
    protect.primary = 5000000000LL;
    protect.maxUses = 1;
    fixture.catalog->traits.front().effects = { protect };
    auto hero = fixture.character();
    hero.hp = hero.maxHp = 6000000000ULL;
    battle = fixture.prepare({ { hero, 0, false } });
    tt::CombatRandom random;
    check(tt::combat_traits::protectFromLethalDamage(battle, *fixture.catalog, random, 0, 0, hero.hp + 1) ==
              1000000000ULL,
          "Absolute HP retention was truncated");
}

void groupedTraitEffects(const tt::Content& content){
    constexpr uint16_t id=9913;
    Harness fixture(content);
    auto bonus=traitEffect(Event::DamageDealt,Effect::DamagePercent,100);
    bonus.maxUses=1;
    auto recovery=traitEffect(Event::AttackLanded,Effect::LifestealPercent,10);
    recovery.cooldownSteps=1000;
    auto critical=traitEffect(Event::AttackResolving,Effect::CriticalChancePoints,100);
    fixture.catalog->traits.push_back({id,"Grouped fixture","Independent effects",{bonus,recovery,critical}});
    fixture.bind(1,{id});
    const auto hero=fixture.character();
    BattleFixtureSetup initial;
    initial.allyHp=hero.maxHp/2;
    fixture.prepare({{hero,0,false}},0x5eed,initial);
    unsigned submitted=0;
    fixture.run([&]{
        const auto& battle=fixture.battle;
        if(submitted<2&&!battle.readyAllies().empty()&&fixture.battleCommand(0,4))++submitted;
        return battle.state.traitsFor(0).activations(id,Event::AttackResolving,Effect::CriticalChancePoints)==2&&
               battle.actionStage()==tt::BattleActionStage::Idle;
    });
    const auto& traits=fixture.battle.state.traitsFor(0);
    check(traits.bindings()==std::vector<uint16_t>{id}&&
          traits.activations(id,Event::DamageDealt,Effect::DamagePercent)==1&&
          traits.activations(id,Event::AttackLanded,Effect::LifestealPercent)==1&&
          traits.activations(id,Event::AttackResolving,Effect::CriticalChancePoints)==2,
          "Effects of one trait shared uses or cooldown");
}

void damageStages(const tt::Content& content){
    constexpr uint16_t armor=9914,alert=9915,ward=9916;
    Harness plain(content), armorOnly(content), defended(content);
    armorOnly.catalog->traits.push_back(
        { armor,
          "Armor stat fixture",
          "Stat bonus only",
          { traitEffect(Event::PhysicalDefense, Effect::PhysicalDefensePercent, 60) } });
    auto physical=traitEffect(Event::DamageTaken,Effect::DamagePercent,-25);
    physical.damageFilter=tt::DamageFilter::Physical;
    defended.catalog->traits.push_back({armor,"Armor fixture","Stat bonus and final physical reduction",
        {traitEffect(Event::PhysicalDefense,Effect::PhysicalDefensePercent,60),physical}});
    auto first=traitEffect(Event::DamageTaken,Effect::DamagePercent,-65);
    first.maxUses=1;
    first.damageFilter=tt::DamageFilter::PhysicalOrTactic;
    defended.catalog->traits.push_back({alert,"Alert fixture","First valid hit",{first}});
    auto spell=traitEffect(Event::DamageTaken,Effect::DamagePercent,-35);
    spell.damageFilter=tt::DamageFilter::Tactic;
    defended.catalog->traits.push_back({ward,"Ward fixture","Tactic damage only",{spell}});
    for(const auto& enemy : armorOnly.catalog->enemies) armorOnly.catalog->enemyTraits[enemy.id] = { armor };
    for(const auto& enemy:defended.catalog->enemies)defended.catalog->enemyTraits[enemy.id]={armor,alert,ward};
    BattleFixtureSetup initial;
    initial.enemyDefense=100;
    plain.prepare({{plain.character(),0,false}},0x5eed,initial);
    armorOnly.prepare({ { armorOnly.character(), 0, false } }, 0x5eed, initial);
    auto isolated=defended.prepare({{defended.character(),0,false}},0x5eed,initial);
    tt::CombatRandom random;
    const tt::DamageContext item{0,4,tt::DamageOrigin::Item,5,true};
    const tt::DamageContext attack{0,4,tt::DamageOrigin::NormalAttack};
    check(tt::combat_traits::settleDamage(isolated,defended.rules.definitions(),random,attack,0,0)==0&&
          tt::combat_traits::settleDamage(isolated,defended.rules.definitions(),random,item,0,1000)==1000&&
          isolated.traitsFor(4).activations(alert,Event::DamageTaken,Effect::DamagePercent)==0,
          "Zero damage or an item consumed a first physical/tactic hit");
    const auto run=[](Harness& harness){
        const auto startingHp=harness.enemyHp();
        unsigned submitted=0;
        uint64_t afterAttack=0;
        harness.run([&]{
            if(submitted<2&&!harness.battle.readyAllies().empty()){
                if(!submitted){
                    if(harness.battleCommand(0,4))++submitted;
                }else{
                    afterAttack=harness.enemyHp();
                    if(harness.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,30,4}}))++submitted;
                }
            }
            return submitted==2&&harness.enemyHp()<afterAttack&&harness.battle.actionStage()==tt::BattleActionStage::Idle;
        });
        return std::pair{startingHp-afterAttack,afterAttack-harness.enemyHp()};
    };
    const auto baseline=run(plain);
    const auto armored = run(armorOnly);
    const auto modified=run(defended);
    using tt::combat_arithmetic::reduced;
    check(baseline.first > armored.first && armored.first > 70 &&
              modified.first == reduced(reduced(armored.first, 25), 65),
          ("Physical defense stat and final reductions applied in the wrong stages: baseline=" +
           std::to_string(baseline.first) + " armored=" + std::to_string(armored.first) +
           " modified=" + std::to_string(modified.first))
              .c_str());
    check(baseline.second>0&&modified.second==reduced(baseline.second,35),
          "Tactic reduction did not isolate the spell action");
    check(defended.battle.state.traitsFor(4).activations(alert,Event::DamageTaken,Effect::DamagePercent)==1,
          "First-hit reduction consumed more than one attack");
    const auto maximum=std::numeric_limits<uint64_t>::max();
    check(tt::combat_arithmetic::ratioPercent(maximum,40,maximum-2,maximum)==7378697629483820645ull&&
          tt::combat_arithmetic::ratioPercent(1000,30,16,33)==145,
          "Fractional health or ATB scaling overflowed or rounded early");
}

void conditionalDamage(const tt::Content& content){
    constexpr uint16_t health=9917,element=9918,formation=9919,target=9920;
    Harness fixture(content);
    fixture.doubleFormation();
    auto rage=traitEffect(Event::DamageDealt,Effect::OwnerHpAtMostDamage,25,50);
    rage.damageFilter=tt::DamageFilter::Physical;
    auto caution=traitEffect(Event::DamageTaken,Effect::OwnerHighHpDamage,-40,50);
    caution.damageFilter=tt::DamageFilter::PhysicalOrTactic;
    const auto timid=traitEffect(Event::DamageTaken,Effect::OwnerLowHpDamage,-15,30);
    fixture.catalog->traits.push_back(
        { health, "Health fixture", "Before-impact thresholds", { rage, caution, timid } });
    fixture.catalog->traits.push_back({element,"Element fixture","Attack-only weakness bonus", {
        traitEffect(Event::DamageDealt,Effect::ElementalDamage,10,15)}});
    fixture.catalog->traits.push_back({formation,"Formation fixture","Living companions", {
        traitEffect(Event::DamageTaken,Effect::FormationDamage,20,40)}});
    fixture.catalog->traits.push_back({target,"Target fixture","Current HP and ATB", {
        traitEffect(Event::DamageDealt,Effect::TargetLowHpDamage,30,30),
        traitEffect(Event::DamageDealt,Effect::TargetAtbScaledDamage,30)}});
    fixture.bind(1,{health,element});
    for(const auto& enemy:fixture.catalog->enemies)fixture.catalog->enemyTraits[enemy.id]={formation,target};
    const auto hero=fixture.character();
    BattleFixtureSetup initial;
    const auto prepared=[&](uint64_t hp){
        initial.allyHp=hp;
        return fixture.prepare({{hero,0,false}},0x5eed,initial);
    };
    auto half=prepared(hero.maxHp/2);
    auto above=prepared(hero.maxHp/2+1);
    auto low=prepared(hero.maxHp*3/10);
    auto belowLow=prepared(hero.maxHp*3/10-1);
    tt::CombatRandom random;
    const auto resolve=[&](tt::CombatSetup& state,tt::DamageContext hit){
        return tt::combat_traits::settleDamage(state,fixture.rules.definitions(),random,hit,0,1000);
    };
    const tt::DamageContext physical{0,4,tt::DamageOrigin::NormalAttack};
    check(resolve(half, physical) == 1000 && resolve(above, physical) == 800,
          "Physical bonuses did not use the attacker's current HP before the hit");
    const tt::DamageContext weak{0,4,tt::DamageOrigin::Tactic,5,true};
    const tt::DamageContext neutral{0,4,tt::DamageOrigin::Tactic,5,false};
    const tt::DamageContext item{0,4,tt::DamageOrigin::Item,5,true};
    check(resolve(half,weak)==1000&&resolve(half,neutral)==880&&resolve(half,item)==800,
          "Elemental weakness bonus did not add or affected an attack item");
    const auto atbBonus=[](const tt::CombatSetup& setup,uint64_t base){
        return tt::combat_arithmetic::ratioPercent(base,30,33u-setup.clock.meters[0],33);
    };
    const tt::DamageContext incoming{4,0,tt::DamageOrigin::DerivedAttack};
    check(resolve(half,incoming)==1000+atbBonus(half,1000)&&
          resolve(above,incoming)==tt::combat_arithmetic::reduced(1000+atbBonus(above,1000),40),
          "High-health protection used the wrong pre-impact threshold");
    check(resolve(low,incoming)==1300+atbBonus(low,1300),"Low target HP or target ATB bonus used the wrong boundary");
    check(resolve(belowLow,incoming)==tt::combat_arithmetic::reduced(1300+atbBonus(belowLow,1300),15),
          "Strict 30 percent mitigation must apply only below the boundary");
}
}

void authoredAndPreparedTraitLimits(const tt::Content& content) {
    const auto catalog = content.combatCatalog();
    check(catalog->characterTraits.size() == 9, "Expected the nine published character trait definitions");
    for(const auto& entry : catalog->characterTraits)
        check(entry.second.size() == tt::characterTraitCapacity,
              "A published character does not fill both trait slots");
    const tt::CombatRules rules(catalog);
    tt::PartyRoster party(rules);
    party.recruit(7);
    party.replaceRecord(7, party.characterAtLevel(7, 40));
    tt::BattlePrepared prepared;
    prepared.setup =
        rules.prepareBattle(512, tt::FormationBattle{ 25 }, { { party.character(7), 0, false } }, prepared.random);
    tt::BattleSession session(content);
    const auto reject = [](const auto& operation, const char* diagnostic) {
        try {
            operation();
        } catch(const std::runtime_error& error) {
            check(std::string(error.what()).find(diagnostic) != std::string::npos, error.what());
            return;
        }
        throw std::runtime_error(std::string("Expected trait rejection: ") + diagnostic);
    };
    for(const unsigned slot : { 0u, 4u }) {
        auto invalid = prepared;
        invalid.setup.traitsFor(slot).bind(prepared.setup.traitsFor(slot).bindings().front());
        reject([&] { session.beginPrepared(party, invalid); }, "exceeds its trait capacity");
    }
    auto excessEnemies = prepared;
    excessEnemies.setup.clock.enemyCount = 5;
    reject([&] { session.beginPrepared(party, excessEnemies); }, "Invalid prepared battle slot count");
    session.beginPrepared(party, prepared);
    check(session.runtime().state.traitsFor(0).bindings().size() == tt::characterTraitCapacity &&
              session.runtime().state.traitsFor(4).bindings().size() == tt::enemyTraitCapacity,
          "Legal trait capacities did not reach battle presentation");

    const tt::ResourceBundle resources(content);
    const auto& registry = resources.json("character_packages.json");
    const auto characterFile = registry.at("characters").front().at("definition_file").get<std::string>();
    const auto original = resources.json(characterFile);
    auto tooMany = original;
    tooMany["traits"].push_back(tooMany.at("traits").front());
    const auto document = [](const std::string& path, const tt::Json& value) {
        return tt::Json{ { "schema", 2 }, { "resources", { { path, value } } } };
    };
    const auto root =
        tt::test::sourceFixtureBundle(content.root, "test-output/des04-trait-limits", document(characterFile, tooMany));
    reject([&] { tt::Content(root).combatCatalog(); }, "Character trait capacity exceeded");
    auto duplicate = original;
    duplicate["traits"][1] = duplicate.at("traits").front();
    tt::test::updateSourceFixtureResources(root, document(characterFile, duplicate));
    reject([&] { tt::Content(root).combatCatalog(); }, "Duplicate character trait binding");
    tt::test::updateSourceFixtureResources(root, document(characterFile, original));
    auto enemies = resources.json("enemies.json");
    auto& rows = enemies.at("enemies");
    const auto boss = std::find_if(rows.begin(), rows.end(), [](const auto& row) { return row.at("id") == 55; });
    check(boss != rows.end(), "Missing production three-trait enemy");
    auto& traits = boss->at("traits");
    traits.push_back(traits.front());
    tt::test::updateSourceFixtureResources(root, document("enemies.json", enemies));
    reject([&] { tt::Content(root).combatCatalog(); }, "Enemy trait capacity exceeded");
    traits.erase(traits.size() - 1);
    traits[1] = traits.front();
    tt::test::updateSourceFixtureResources(root, document("enemies.json", enemies));
    reject([&] { tt::Content(root).combatCatalog(); }, "Duplicate enemy trait binding");
}

void seatsAndGaugeThresholds(const tt::Content& content) {
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    catalog->characterTraits.clear();
    catalog->enemyTraits.clear();
    const tt::CombatRules rules(catalog);
    std::vector<tt::BattleParticipant> participants;
    for(unsigned id : { 1u, 2u, 3u, 4u }) participants.push_back({ rules.createCharacter(id, 80), id - 1, false });
    participants.front().character.recoveryMeter = 30;
    participants.front().character.recoveryQueue = 4;
    tt::CombatRandom random;
    auto full = rules.prepareBattle(512, tt::FormationBattle{ 15 }, participants, random);
    check(full.clock.allyCount == 4 && full.clock.enemyCount == 4, "A full 4-on-4 formation lost a combatant");
    const auto openSeats =
        rules.prepareBattle(512, tt::FormationBattle{ 15 }, { participants.front(), participants.back() }, random);
    check(openSeats.clock.allyCount == 2 && !openSeats.units[2].active && !openSeats.units[3].active &&
              openSeats.x[1] == full.x[3] && openSeats.party[1].id == participants.back().character.id,
          "A sparse formation filled an empty seat or moved its surviving combatant");
    auto tooMany = participants;
    tooMany.push_back({ rules.createCharacter(5, 80), 4, false });
    bool rejected = false;
    try {
        rules.prepareBattle(512, tt::FormationBattle{ 15 }, tooMany, random);
    } catch(const std::runtime_error&) { rejected = true; }
    check(rejected, "A fifth active ally entered combat");

    full.clock.meters[0] = 31;
    full.clock.rates[0] = tt::CombatClock::pointScale;
    for(unsigned slot = 1; slot < 8; ++slot) full.clock.pause(slot);
    InstantPlayback playback;
    tt::BattleRuntime battle(content, &playback);
    battle.rules = rules;
    battle.beginPrepared(std::move(full), random);
    for(unsigned frame = 0; frame < 1000 && battle.phase == tt::BattlePhase::Opening; ++frame) battle.step();
    check(battle.phase == tt::BattlePhase::Running, "Gauge fixture did not open");
    const auto verifyGauge = [&](unsigned action, unsigned charge, bool ready) {
        const auto hud = tt::buildBattleHud(battle, {});
        check(hud.allies.size() == 4 && hud.enemies.size() == 4 && hud.allies.front().meter == action &&
                  hud.allies.front().recoveryMeter == charge && hud.allies.front().ready == ready &&
                  battle.availableCommands(0).allows(tt::BattleCommandKind::Attack) == ready,
              "Battle HUD or command eligibility used the wrong action or charge boundary");
    };
    battle.step();
    verifyGauge(32, 31, false);
    battle.step();
    verifyGauge(33, 32, true);
    check(battle.availableCommands(0).special.empty(), "An action-ready ally could use a special at partial charge");
    battle.step();
    verifyGauge(33, 33, true);
    battle.step();
    verifyGauge(33, 33, true);
    const auto options = battle.availableCommands(0);
    check(!options.special.empty(), "A legal special move was unavailable at full charge");
    const auto skill = options.special.front().id;
    const auto targets = rules.skillTargetPolicy(skill).candidates(battle.state, 0);
    check(!targets.empty() &&
              battle.command({ 0, tt::BattleSkill{ tt::BattleSkillKind::Special, skill, targets.front() } }),
          "The fully charged special move could not be commanded");
    for(unsigned frame = 0; frame < 1000 && battle.state.party[0].recoveryMeter; ++frame) battle.step();
    check(!battle.state.party[0].recoveryMeter && !battle.state.party[0].recoveryQueue,
          "Confirming a special move did not spend its charge and clear queued progress");
}

void productionTraits(const tt::Content& content){
    const auto catalog=content.combatCatalog();
    const tt::CombatRules rules(catalog);
    tt::PartyRoster party(rules);
    for(const unsigned id:{2,3,7})party.recruit(id);
    // Extended progression acceptance uses the two level-5000 records.
    for(const unsigned id:{2,3})party.replaceRecord(id,party.characterAtLevel(id,5000));
    const auto participants=[&]{
        return std::vector<tt::BattleParticipant>{
            {party.character(7),0,false},{party.character(2),1,false},{party.character(3),2,false}};
    };
    auto plain=std::make_shared<tt::CombatCatalog>(*catalog);
    plain->enemyTraits.clear();
    const tt::CombatRules withoutEnemyTraits(plain);
    auto random = tt::CombatRandom(uint16_t(0x5eed));
    const auto verifyAgility = [&](unsigned kind, unsigned identity, unsigned bonus, tt::CombatRandom& seed) {
        auto setupSeed = seed;
        auto baselineSeed = seed;
        const auto setup = rules.prepareBattle(512, tt::FormationBattle{ uint16_t(kind) }, participants(), setupSeed);
        const auto baseline =
            withoutEnemyTraits.prepareBattle(512, tt::FormationBattle{ uint16_t(kind) }, participants(), baselineSeed);
        bool observed=false;
        for(unsigned combatant=4;combatant<4u+setup.clock.enemyCount;++combatant){
            if(setup.units[combatant].enemyId!=identity||baseline.clock.meters[combatant]>33-bonus)continue;
            check(setup.clock.meters[combatant]==baseline.clock.meters[combatant]+bonus,
                  "Production enemy did not apply its category's Agility bonus");
            observed=true;
        }
        return observed;
    };
    bool ordinaryAgility=false,bossAgility=false;
    for(unsigned seed=1;seed<=256&&!(ordinaryAgility&&bossAgility);++seed){
        auto sample = tt::CombatRandom(uint16_t(seed * 257));
        ordinaryAgility=ordinaryAgility||verifyAgility(8,22,4,sample); // Flying cats
        bossAgility=bossAgility||verifyAgility(13,27,8,sample);       // Zhang Liao
    }
    check(ordinaryAgility&&bossAgility,"Production formations did not exercise both Agility variants");

    party.replaceRecord(7,party.characterAtLevel(7,39));
    check(rules.prepareBattle(512,tt::FormationBattle{74},participants(),random).traitsFor(0).bindings().empty(),
          "Ma Chao activated his traits before level 40");
    party.replaceRecord(7,party.characterAtLevel(7,40));
    auto boss=rules.prepareBattle(512,tt::FormationBattle{74},participants(),random);
    check(boss.traitsFor(0).bindings()==std::vector<uint16_t>({13,14}),
          "Ma Chao did not unlock both traits at level 40");
    check(boss.units[4].enemyId == 138 && boss.traitsFor(4).bindings() == std::vector<uint16_t>({ 155, 157 }),
          "Sima Yi did not receive his Zhonghu and Quanmou traits");
    auto samples = random;
    const tt::DamageContext normal{ 0, 4, tt::DamageOrigin::NormalAttack };
    const tt::DamageContext tactic{ 0, 4, tt::DamageOrigin::Tactic };
    const auto bonus = tt::combat_arithmetic::ratioPercent(1000, 45, 33u - boss.clock.meters[4], 33);
    check(tt::combat_traits::settleDamage(boss, *catalog, samples, normal, 0, 1000) == 1000 + bonus &&
              tt::combat_traits::settleDamage(boss, *catalog, samples, tactic, 0, 1000) == 750,
          "Sima Yi did not apply 25% tactic reduction or Ma Chao lost his ATB attack bonus");
    check(tt::combat_traits::adjustAtbDrain(boss, *catalog, 4, 6) == 3,
          "Sima Yi Zhonghu did not halve incoming ATB drain");
    for(const unsigned kind:{3,67}){
        auto story=rules.prepareBattle(512,tt::FormationBattle{uint16_t(kind)},participants(),random);
        for(unsigned target=4;target<4u+story.clock.enemyCount;++target){
            const auto& enemy=catalog->enemy(story.units[target].enemyId);
            check(enemy.role == tt::rules::EnemyRole::StorySpecial && story.traitsFor(target).bindings().empty(),
                  "Scripted fight classified an enemy as a trait holder");
            const auto before=samples.snapshot();
            tt::combat_traits::sealOnNormalHit(story,*catalog,samples,0,target,0,1);
            check(!story.traitsFor(target).sealed()&&samples.snapshot()==before,"Ma Chao rolled a seal on a scripted enemy");
        }
    }
    InstantPlayback playback;
    tt::BattleRuntime battle(content,&playback);
    bool sealedOnOpening=false;
    for(unsigned trial=1;trial<=32&&!sealedOnOpening;++trial){
        auto seed = tt::CombatRandom(uint16_t(trial * 257));
        const auto setup=rules.prepareBattle(512,tt::FormationBattle{74},participants(),seed);
        battle.beginPrepared(setup,seed);
        for(unsigned frame=0;frame<400&&battle.actionsCompleted==0;++frame){
            battle.step();
            if(battle.state.units[4].hp<setup.units[4].hp&&battle.state.traitsFor(4).sealed()){
                sealedOnOpening=battle.state.traitsFor(0).activations(13,Event::BattleStart,Effect::FreeStrike)==1;
                break;
            }
        }
    }
    check(sealedOnOpening,"Ma Chao's opening strike did not damage and seal Sima Yi before the first main action");
}

void structuredSettlementEvents(const tt::Content& content){
    // 1. Healing split: baseAmount + bonusRestored == actual restored, 0 when cap reached by base.
    {
        Harness h(content);
        h.catalog->traits.push_back(trait(9501,Event::HealCast,Effect::AllyHealthRecovery,30,50));
        h.bind(1,{9501});
        auto caster=h.character(1);
        auto ally=h.character(2); // level 5000 Guan Yu via h.character(2)
        caster.tactics={1};
        BattleFixtureSetup fx;fx.enemyHp=1000000;
        auto setup=h.prepare({{caster,0,false},{ally,1,false}},0x101,fx);
        const uint64_t baseSpellHeal=h.battle.rules.spellAmounts(1,setup.units[0],&setup.party[0],
            {setup.units[1]},{},false).perTarget.at(0);
        const uint64_t missing=baseSpellHeal+10;
        setup.units[1].hp=setup.party[1].maxHp-missing;
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x101)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,1}}),"Could not queue healing event check");
        h.run([&]{return h.battle.actionsCompleted==1;});
        const auto heal=std::find_if(h.battle.settlementEvents().begin(),h.battle.settlementEvents().end(),
            [](const auto& ev){return std::holds_alternative<tt::HealingSettlementEvent>(ev);});
        check(heal!=h.battle.settlementEvents().end(),"Missing HealingSettlementEvent");
        const auto& hs=std::get<tt::HealingSettlementEvent>(*heal);
        check(hs.target==1&&hs.baseAmount==baseSpellHeal&&hs.bonusRestored==10&&
              hs.baseAmount+hs.bonusRestored==missing,"Healing split did not sum to actual restored HP");

        // Zero-bonus when missing HP <= base heal
        auto setupCap=h.prepare({{caster,0,false},{ally,1,false}},0x102,fx);
        setupCap.units[1].hp=setupCap.party[1].maxHp-20;
        h.battle.beginPrepared(setupCap,tt::CombatRandom(uint16_t(0x102)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,1}}),"Could not queue capped healing event check");
        h.run([&]{return h.battle.actionsCompleted==1;});
        const auto capHeal=std::find_if(h.battle.settlementEvents().begin(),h.battle.settlementEvents().end(),
            [](const auto& ev){return std::holds_alternative<tt::HealingSettlementEvent>(ev);});
        check(capHeal!=h.battle.settlementEvents().end(),"Missing capped HealingSettlementEvent");
        const auto& chs=std::get<tt::HealingSettlementEvent>(*capHeal);
        check(chs.baseAmount==20&&chs.bonusRestored==0,"Capped heal should report 0 bonusRestored");
    }
    // 2. Attack guard substitution, miss retry, crit pierce, ATB/execute split.
    {
        Harness h(content);
        h.catalog->traits.push_back(trait(9502,Event::AttackResolving,Effect::GuardSubstitute,30,10));
        h.catalog->traits.push_back(trait(9503,Event::AttackMissed,Effect::HitReroll));
        h.catalog->traits.push_back(trait(9504,Event::AttackResolving,Effect::CriticalDefensePierce,35,55));
        h.catalog->traits.push_back(trait(9505,Event::DamageDealt,Effect::TargetAtbScaledDamage,30));
        auto execTrait = traitEffect(Event::PrimaryAttackSettled, Effect::ExecuteThreshold, 15, 5);
        execTrait.bossStrengthMultiplier = 4;
        h.catalog->traits.push_back({ 9506, "Execute fixture", "Threshold execution", { execTrait } });
        h.bind(1,{9503,9504});
        h.bind(3,{9505,9506}); // level 5000 Zhang Fei via h.character(3)
        h.bind(5,{9502});
        const auto liubei=h.character(1),zhangfei=h.character(3),zhaoyun=h.character(5);
        // 2a. Guard substitute
        BattleFixtureSetup fx;fx.enemyHp=1000000;fx.enemyAttack=50;
        auto setup=h.prepare({{liubei,0,false},{zhaoyun,1,false}},0x202,fx);
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x202)));
        h.runOpening();h.pauseAll();h.ready(4);
        h.run([&]{return h.battle.actionsCompleted==1;});
        bool sawGuard=false;
        for(const auto& ev:h.battle.settlementEvents())
            if(const auto* atk=std::get_if<tt::AttackSettlementEvent>(&ev))
                if(atk->actor==4&&atk->guarded&&atk->originalTarget==0&&atk->actualTarget==1)sawGuard=true;
        check(sawGuard,"AttackSettlementEvent did not record guard originalTarget/actualTarget");
        // 2b. Miss retry + crit pierce
        fx.attacksAlwaysMiss=true;
        auto setupMiss=h.prepare({{liubei,0,false}},0x203,fx);
        h.battle.beginPrepared(setupMiss,tt::CombatRandom(uint16_t(0x203)));
        h.runOpening();h.pauseAll();h.allyAttack();
        bool sawRetry=false;
        for(const auto& ev:h.battle.settlementEvents())
            if(const auto* atk=std::get_if<tt::AttackSettlementEvent>(&ev))
                if(atk->actor==0&&atk->retriedAfterMiss&&!atk->hit)sawRetry=true;
        check(sawRetry,"AttackSettlementEvent did not record retriedAfterMiss");
        // 2c. ATB bonus + execute split
        fx.attacksAlwaysMiss=false;fx.enemyHp=10000000;
        auto setupExec=h.prepare({{zhangfei,0,false}},0x204,fx);
        const uint64_t execStartHp=zhangfei.strength*3;
        setupExec.units[4].hp=execStartHp;
        setupExec.clock.meters[4]=0;
        h.battle.beginPrepared(setupExec,tt::CombatRandom(uint16_t(0x204)));
        h.runOpening();h.pauseAll();h.allyAttack();
        bool sawExec=false;
        for(const auto& ev:h.battle.settlementEvents())
            if(const auto* atk=std::get_if<tt::AttackSettlementEvent>(&ev))
                if(atk->actor==0&&atk->hit&&atk->executed&&atk->baseDamage>0&&atk->traitBonusDamage>0&&
                   atk->baseDamage+atk->traitBonusDamage==execStartHp)sawExec=true;
        check(sawExec,"AttackSettlementEvent did not record execute + ATB bonus split");
    }
    // 3. Skill event (item intelligence bonus + tactic mark) and enemy sudden trait trigger event.
    {
        Harness h(content);
        h.catalog->traits.push_back(trait(9507,Event::AttackItemPower,Effect::ItemAttackPower,30,100));
        h.catalog->traits.push_back(trait(9508,Event::OffensiveActionHit,Effect::WeakenNextTactic,20));
        auto survive=trait(9509,Event::LethalDamage,Effect::SurviveLethalDamage,1);
        survive.effects[0].maxUses=1;
        h.catalog->traits.push_back(std::move(survive));
        h.bind(4,{9507,9508});
        const auto kongming=h.character(4);
        BattleFixtureSetup fx;fx.enemyHp=100;
        auto setup=h.prepare({{kongming,0,false}},0x303,fx);
        setup.traitsFor(4).bind(9509);
        tt::Inventory bag(content);
        tt::test::installInventorySlots(bag,{{0,{27,5}}});
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x303)));
        h.battle.bindInventory(bag);
        h.runOpening();h.pauseAll();h.ready(0);
        const auto choices=h.battle.availableCommands(0).items;
        check(!choices.empty()&&h.battle.commandItem(0,4,choices.front().entry),"Could not queue attack item");
        h.run([&]{return h.battle.actionsCompleted==1;});
        bool sawSkill=false,sawEnemyFlash=false;
        for(const auto& ev:h.battle.settlementEvents()){
            if(const auto* sk=std::get_if<tt::SkillSettlementEvent>(&ev)){
                if(sk->fromItem&&sk->markedTarget==4&&!sk->targets.empty()&&sk->targets[0].target==4&&
                   sk->targets[0].baseDamage>0&&sk->targets[0].traitBonusDamage>0)sawSkill=true;
            }
            if(const auto* ef=std::get_if<tt::EnemyTraitTriggerEvent>(&ev)){
                if(ef->combatant==4&&ef->traitId==9509)sawEnemyFlash=true;
            }
        }
        check(sawSkill&&sawEnemyFlash,"SkillSettlementEvent or EnemyTraitTriggerEvent missing");
    }
}

void vfx03LiuGuanZhang(const tt::Content& content){
    // 1. Liu Bei (Ren De): dual heal popup when bonus > 0, single popup when bonus == 0.
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.bind(1,{1,2});
        auto liubei=h.character(1);
        auto guanyu=h.character(2); // level 5000 via h.character(2)
        liubei.tactics={1};
        BattleFixtureSetup fx;fx.enemyHp=1000000;
        auto setup=h.prepare({{liubei,0,false},{guanyu,1,false}},0x401,fx);
        const uint64_t baseHeal=h.battle.rules.spellAmounts(1,setup.units[0],&setup.party[0],
            {setup.units[1]},{},false).perTarget.at(0);
        const uint64_t missing=baseHeal+15;
        setup.units[1].hp=setup.party[1].maxHp-missing;
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x401)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,1}}),"Could not queue Ren De heal");
        bool sawDualHeal=false;
        unsigned frames=0;
        while(h.battle.actionsCompleted==0&&frames<600){
            h.battle.step();
            const auto popups=h.battle.view.activePopups(1);
            if(popups.size()==2&&popups[0].amount==baseHeal&&popups[1].amount==15)sawDualHeal=true;
            ++frames;
        }
        check(h.battle.actionsCompleted==1&&sawDualHeal,"Ren De dual heal popup did not appear concurrently");

        // Zero bonus omitted
        auto setupCap=h.prepare({{liubei,0,false},{guanyu,1,false}},0x402,fx);
        setupCap.units[1].hp=setupCap.party[1].maxHp-20;
        h.battle.beginPrepared(setupCap,tt::CombatRandom(uint16_t(0x402)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,1}}),"Could not queue capped Ren De heal");
        size_t maxPopups=0;
        for(unsigned i=0;i<300&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            maxPopups=std::max(maxPopups,h.battle.view.activePopups(1).size());
        }
        check(h.battle.actionsCompleted==1&&maxPopups==1,"Capped Ren De heal should omit second popup");
    }
    // 2. Guan Yu (Qing Long + Wu Sheng): splash on secondary target + combo clip after target replacement.
    {
        bool testedCombo=false;
        for(uint32_t seed=1;seed<40&&!testedCombo;++seed){
            Harness h(content,false);
            h.catalog->traits=content.combatCatalog()->traits;
            h.doubleFormation();
            h.bind(2,{3,4});
            auto guanyu=h.character(2); // level 5000
            BattleFixtureSetup fx;fx.enemyHp=1000000;
            auto setup=h.prepare({{guanyu,0,false}},seed,fx);
            setup.units[4].hp=1; // first hit kills enemy 0, combo must switch to enemy 1
            h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(seed)));
            h.runOpening();h.pauseAll();h.ready(0);
            check(h.battle.command({0,tt::BattleAttack{4}}),"Could not queue Guan Yu attack");
            bool sawComboPose=false,sawComboAtPos=false;
            unsigned firstActionFrame=0,comboPoseFrame=0;
            for(unsigned i=0;i<500&&h.battle.actionsCompleted<2;++i){
                h.battle.step();
                if(h.battle.actionsCompleted==1&&!firstActionFrame)firstActionFrame=i+1;
                if(h.battle.actionsCompleted==1&&h.battle.actionStage()==tt::BattleActionStage::StartSwing){
                    if(h.battle.view.isAtAttackPosition(0))sawComboAtPos=true;
                }
                if(h.battle.view.actorFrames()[0]==37||h.battle.view.actorFrames()[0]==24)
                    if(h.battle.actionsCompleted>=1){
                        if(!comboPoseFrame)comboPoseFrame=i+1;
                        sawComboPose=true;
                    }
            }
            std::vector<const tt::AttackSettlementEvent*> attacks;
            for(const auto& ev:h.battle.settlementEvents())
                if(const auto* atk=std::get_if<tt::AttackSettlementEvent>(&ev))attacks.push_back(atk);
            if(attacks.size()>=2&&attacks[0]->actualTarget==4&&attacks[0]->targetDefeated&&
               !attacks[0]->splashTargets.empty()&&attacks[1]->actualTarget==5){
                check(sawComboAtPos&&sawComboPose,"Wu Sheng combo did not chain from attack position using combo_clip");
                check(comboPoseFrame>=firstActionFrame&&comboPoseFrame-firstActionFrame<=2,
                      "Wu Sheng combo stalled between first hit and second swing");
                testedCombo=true;
            }
        }
        check(testedCombo,"Could not observe Wu Sheng combo + target replacement within seed range");
    }
    // 3. Zhang Fei (Da He + Wan Ren Di): plain attack (<3 stacks) vs 3-stack detonate VFX vs low-HP execute.
    {
        for(const bool detonate : { false, true }) {
            Harness h(content, false);
            h.catalog->traits = content.combatCatalog()->traits;
            h.singleFormation();
            h.bind(3, { 5, 6 });
            auto zhangfei = h.character(3); // level 5000
            BattleFixtureSetup fx;
            fx.enemyHp = 10000000;
            auto setup = h.prepare({ { zhangfei, 0, false } }, 1, fx);
            h.battle.beginPrepared(setup, tt::CombatRandom(uint16_t(1)));
            h.runOpening();
            h.pauseAll();
            check(h.battle.view.transientVfxCount() > 0 && h.battle.view.hasTargetFlash(4) &&
                      h.battle.view.battleShakeOffsetY() != 0,
                  "Zhang Fei opening Da He roar did not trigger VFX, flash, and shake");
            h.settle(60);
            if(detonate) h.battle.state.traitsFor(4).applyIntimidate(1); // 1 from opening + 1 = 2; hit reaches 3
            h.ready(0);
            check(h.battle.command({ 0, tt::BattleAttack{ 4 } }), "Could not queue Zhang Fei attack");
            bool hadVfx = false, hadShake = false, hadDual = false;
            for(unsigned i = 0; i < 500 && h.battle.actionsCompleted == 0; ++i) {
                h.battle.step();
                if(h.battle.view.transientVfxCount() > 0) hadVfx = true;
                if(h.battle.view.battleShakeOffsetY() != 0) hadShake = true;
                if(h.battle.view.activePopups(4).size() >= 2) hadDual = true;
            }
            check(h.battle.actionsCompleted == 1, "Zhang Fei attack did not complete");
            const auto& evs = h.battle.settlementEvents();
            check(!evs.empty() && std::holds_alternative<tt::AttackSettlementEvent>(evs.back()),
                  "Missing Zhang Fei AttackSettlementEvent");
            const auto& atk = std::get<tt::AttackSettlementEvent>(evs.back());
            if(!detonate) {
                check(atk.traitBonusDamage == 0 && !hadVfx && !hadShake && !hadDual,
                      "Plain Zhang Fei attack should not trigger Wan Ren Di detonate VFX");
            } else {
                check(atk.traitBonusDamage > 0 && !atk.executed && hadVfx && hadShake && hadDual,
                      "Wan Ren Di detonate attack missing ChargeRing/SparkBurst/shake/dual popup");
            }
        }

        // Low-HP execute path
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        h.bind(3,{5,6});
        auto zhangfei=h.character(3);
        BattleFixtureSetup fx;fx.enemyHp=10000000;fx.enemyDefense=2000000u;
        auto setup=h.prepare({{zhangfei,0,false}},0x505,fx);
        setup.units[4].hp=zhangfei.strength*7;
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x505)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleAttack{4}}),"Could not queue Zhang Fei execute");
        bool sawFlash=false,sawStrongShake=false,sawBurst=false;
        for(unsigned i=0;i<500&&h.battle.phase==tt::BattlePhase::Running;++i){
            h.battle.step();
            if(h.battle.view.hasTargetFlash(4))sawFlash=true;
            if(std::abs(h.battle.view.battleShakeOffsetY())>=4)sawStrongShake=true;
            if(h.battle.view.transientVfxCount()>0)sawBurst=true;
        }
        if(!(h.battle.phase==tt::BattlePhase::Victory&&sawFlash&&sawStrongShake&&sawBurst)){
            throw std::runtime_error("Po Jun execute path failed: phase="+std::to_string(int(h.battle.phase))+
                " stage="+std::to_string(int(h.battle.actionStage()))+
                " completed="+std::to_string(h.battle.actionsCompleted)+
                " flash="+std::to_string(sawFlash)+" shake="+std::to_string(sawStrongShake)+
                " burst="+std::to_string(sawBurst));
        }
    }
}

void vfx04ZhaoYunMaChao(const tt::Content& content){
    // 1. Zhao Yun (Zhong Yong + Long Dan): guard leap for adjacent, 1-gap, 2-gap + counter + return; direct hit has no leap.
    for(unsigned zhaoSlot:{1u,2u,3u}){
        bool sawGuard=false;
        for(uint32_t seed=1;seed<60&&!sawGuard;++seed){
            Harness h(content,false);
            h.catalog->traits=content.combatCatalog()->traits;
            h.singleFormation();
            h.bind(5,{9,10});
            auto liubei=h.character(1);
            auto guanyu=h.character(2); // level 5000
            auto zhangfei=h.character(3); // level 5000
            auto zhaoyun=h.character(5);
            std::vector<tt::BattleParticipant> party{{liubei,0,false}};
            if(zhaoSlot>=2)party.push_back({guanyu,1,false});
            if(zhaoSlot>=3)party.push_back({zhangfei,2,false});
            party.push_back({zhaoyun,zhaoSlot,false});
            BattleFixtureSetup fx;fx.enemyHp=1000000;fx.enemyAttack=5000;
            auto setup=h.prepare(party,seed,fx);
            h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(seed)));
            h.runOpening();h.pauseAll();h.ready(4);
            bool moved = false, sawGuardFrame = false, sawPopupWhileGuarding = false, sawCounterWhileDisplaced = false;
            for(unsigned i=0;i<400&&h.battle.actionsCompleted==0;++i){
                h.battle.step();
                const bool displaced=h.battle.view.actorOffsetX()[zhaoSlot]!=0||h.battle.view.actorOffsetY()[zhaoSlot]!=0;
                if(displaced)moved=true;
                if(h.battle.view.actorFrames()[zhaoSlot]==41)sawGuardFrame=true;
                if(displaced&&h.battle.view.actorFrames()[zhaoSlot]==41&&!h.battle.view.activePopups(zhaoSlot).empty())
                    sawPopupWhileGuarding=true;
                if(displaced &&
                   (h.battle.view.actorFrames()[zhaoSlot] == 22 || h.battle.view.actorFrames()[zhaoSlot] == 26))
                    sawCounterWhileDisplaced = true;
                check(!h.battle.view.activeEnemyTraitNotice(),"Ally guard must not show trait notice banner");
            }
            for(const auto& ev:h.battle.settlementEvents())
                if(const auto* atk=std::get_if<tt::AttackSettlementEvent>(&ev))
                    if(atk->actor==4&&atk->guarded&&atk->originalTarget==0&&atk->actualTarget==zhaoSlot)sawGuard=true;
            if(sawGuard){
                for(unsigned i = 0; i < 240; ++i) {
                    h.battle.step();
                    const bool displaced =
                        h.battle.view.actorOffsetX()[zhaoSlot] != 0 || h.battle.view.actorOffsetY()[zhaoSlot] != 0;
                    if(displaced &&
                       (h.battle.view.actorFrames()[zhaoSlot] == 22 || h.battle.view.actorFrames()[zhaoSlot] == 26))
                        sawCounterWhileDisplaced = true;
                    if(!h.battle.view.hasActiveGuardLeap(zhaoSlot) &&
                       h.battle.actionStage() == tt::BattleActionStage::Idle &&
                       h.battle.view.actorOffsetX()[zhaoSlot] == 0 && h.battle.view.actorOffsetY()[zhaoSlot] == 0)
                        break;
                }
                check(moved && sawGuardFrame && sawPopupWhileGuarding && sawCounterWhileDisplaced,
                      "Zhong Yong guard leap must leap, guard through damage popup, counter in place beside teammate, "
                      "and return");
                check(h.enemyHp() < fx.enemyHp, "Zhong Yong + Long Dan guard counter did not damage the attacker");
                check(h.battle.view.actorOffsetX()[zhaoSlot]==0&&h.battle.view.actorOffsetY()[zhaoSlot]==0,
                      "Zhong Yong did not return to original slot");
            }
        }
        check(sawGuard,"Could not trigger Zhong Yong guard for seat distance");
    }
    // Direct hit on Zhao Yun: no guard leap displacement
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        h.bind(5,{9,10});
        auto zhaoyun=h.character(5);
        BattleFixtureSetup fx;fx.enemyHp=1000000;fx.enemyAttack=50;
        auto setup=h.prepare({{zhaoyun,0,false}},0x601,fx);
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x601)));
        h.runOpening();h.pauseAll();h.ready(4);
        bool moved=false;
        for(unsigned i=0;i<300&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            if(h.battle.view.actorOffsetY()[0]!=0)moved=true;
        }
        check(!moved,"Direct hit on Zhao Yun should not trigger guard leap");
    }
    // 2. Ma Chao (Ben Xi + Tie Qi): 7-frame flat dash + afterimages + dual popup + zero-bonus omission + seal icon coexistence.
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        h.bind(7,{13,14});
        auto machao=h.character(7);
        BattleFixtureSetup fx;fx.enemyHp=10000000;
        auto setup=h.prepare({{machao,0,false}},0x701,fx);
        setup.clock.meters[4]=0;
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x701)));
        h.runOpening();
        h.pauseAll();
        bool sawActive=false,sawAfterimage=false,sawVerticalLeap=false,sawDualPopup=false;
        for(unsigned i=0;i<400;++i){
            h.battle.step();
            if(h.battle.actionStage()!=tt::BattleActionStage::Idle)sawActive=true;
            if(h.battle.actionStage()==tt::BattleActionStage::Leap&&h.battle.view.actorOffsetY()[0]!=0)
                sawVerticalLeap=true;
            if(h.battle.view.hasAfterimage(0))sawAfterimage=true;
            if(h.battle.view.activePopups(4).size()>=2)sawDualPopup=true;
            if(sawActive&&h.battle.actionStage()==tt::BattleActionStage::Idle&&h.battle.view.activePopups(4).empty())break;
        }
        check(sawActive&&!sawVerticalLeap&&sawAfterimage&&sawDualPopup,
              "Ben Xi opening strike missing flat dash, afterimage, or dual popup");

        // Full ATB enemy: bonus is 0 so second popup is omitted
        h.ready(0);
        h.battle.state.clock.meters[4]=tt::CombatClock::fullMeter;
        check(h.battle.command({0,tt::BattleAttack{4}}),"Could not queue Ma Chao full-ATB attack");
        size_t maxPopups=0;
        uint64_t p0=0,p1=0;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            const auto pops=h.battle.view.activePopups(4);
            if(pops.size()>=2){p0=pops[0].amount;p1=pops[1].amount;}
            maxPopups=std::max(maxPopups,pops.size());
        }
        if(!(h.battle.actionsCompleted==1&&maxPopups==1)){
            std::string msg="Ben Xi full-ATB failed: completed="+std::to_string(h.battle.actionsCompleted)+
                " maxPopups="+std::to_string(maxPopups)+" p0="+std::to_string(p0)+" p1="+std::to_string(p1)+" evs=";
            for(const auto& e:h.battle.settlementEvents())
                if(const auto* a=std::get_if<tt::AttackSettlementEvent>(&e))
                    msg+="["+std::to_string(a->actor)+":"+std::to_string(a->baseDamage)+"+"+std::to_string(a->traitBonusDamage)+"]";
            throw std::runtime_error(msg);
        }

        // Tie Qi seal icon coexists with Poison and clears on expiry
        bool sawSeal=false;
        for(uint32_t seed=1;seed<40&&!sawSeal;++seed){
            Harness hs(content,false);
            hs.catalog->traits=content.combatCatalog()->traits;
            hs.singleFormation();
            hs.bind(7,{14});
            auto mc=hs.character(7);
            auto st=hs.prepare({{mc,0,false}},seed,fx);
            st.traitsFor(4).bind(120);
            st.units[4].ailment.apply(tt::CombatStatus::Poison,3,
                uint16_t(hs.catalog->statusFrames.at(unsigned(tt::CombatStatus::Poison))));
            hs.battle.beginPrepared(st,tt::CombatRandom(uint16_t(seed)));
            hs.runOpening();hs.pauseAll();hs.ready(0);
            check(hs.battle.command({0,tt::BattleAttack{4}}),"Could not queue Tie Qi attack");
            hs.run([&]{return hs.battle.actionsCompleted==1;});
            if(hs.battle.state.traitsFor(4).sealed()){
                sawSeal=true;
                const auto sealedImg=hs.battle.render();
                check(sealedImg.size()==320*224,"Failed to render sealed enemy with poison");
                hs.battle.state.traitsFor(4).advanceSeal(true,false,99);
                hs.battle.state.traitsFor(4).advanceSeal(true,false,100);
                hs.battle.state.traitsFor(4).advanceSeal(true,false,101);
                check(!hs.battle.state.traitsFor(4).sealed(),"Seal did not clear after 3 enemy own actions");
            }
        }
        check(sawSeal,"Could not observe Tie Qi seal within seed range");
    }
}

void vfx05ZhugeHuangJiang(const tt::Content& content){
    // 1. Zhuge Liang (Shen Ji + Kan Po): item_cast shimmer, dual heal/attack item popups, star spark & 'po' mark expiry.
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        h.bind(4,{7,8});
        auto kongming=h.character(4);
        BattleFixtureSetup fx;fx.enemyHp=1000000;
        auto setup=h.prepare({{kongming,0,false}},0x801,fx);
        unsigned healItemId=0;
        for(unsigned id=1;id<64;++id){
            if(const auto* def=h.battle.rules.battleItem(id)){
                if(def->operation==tt::BattleItemOperation::HealHealth){healItemId=id;break;}
            }
        }
        check(healItemId!=0,"Could not find a HealHealth battle item");
        const uint64_t baseHeal = h.battle.rules.battleItem(healItemId)->hp;
        setup.units[0].hp=setup.party[0].maxHp-(baseHeal+25);
        tt::Inventory bag(content);
        tt::test::installInventorySlots(bag,{{0,{27,5}},{1,{uint16_t(healItemId),5}}});
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0x801)));
        h.battle.bindInventory(bag);
        h.runOpening();h.pauseAll();h.ready(0);
        const auto healChoice=h.battle.availableCommands(0).items[1];
        check(h.battle.commandItem(0,0,healChoice.entry),"Could not queue Shen Ji heal item");
        bool sawCasterFlash=false,sawDualHeal=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            if(h.battle.view.hasTargetFlash(0))sawCasterFlash=true;
            if(h.battle.view.activePopups(0).size()>=2)sawDualHeal=true;
        }
        check(h.battle.actionsCompleted==1&&sawCasterFlash&&sawDualHeal,
              "Shen Ji heal item missing cast shimmer or dual heal popup");

        // Attack item: dual damage popup + Kan Po star spark + 'po' icon + expiry on enemy action
        h.ready(0);
        const auto atkChoice=h.battle.availableCommands(0).items[0];
        check(h.battle.commandItem(0,4,atkChoice.entry),"Could not queue Shen Ji attack item");
        bool sawDualDmg=false,sawStar=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==1;++i){
            h.battle.step();
            if(h.battle.view.activePopups(4).size()>=2)sawDualDmg=true;
            if(h.battle.view.transientVfxCount()>0)sawStar=true;
        }
        check(h.battle.actionsCompleted==2&&sawDualDmg&&sawStar,
              "Shen Ji/Kan Po attack item missing dual damage or star spark");
        check(h.battle.state.traitsFor(0).tacticMark().has_value(),"Kan Po mark not applied");
        const auto markedImg=h.battle.render();
        check(markedImg.size()==320*224,"Failed to render Kan Po 'po' status icon");
        h.ready(4);
        h.run([&]{return h.battle.actionsCompleted==3;});
        check(h.battle.state.traitsFor(0).tacticMark().has_value(),"Kan Po mark expired on non-casting enemy action");
        tt::combat_traits::expireTacticMarks(h.battle.state,4);
        check(!h.battle.state.traitsFor(0).tacticMark().has_value(),"Kan Po mark did not expire on enemy cast");
    }
    // 2. Huang Zhong (Lie Gong + Ding Jun): sharp arrow stacks + bow/hit recolor + charged sniper shot ATB drain.
    {
        Harness hc(content, false);
        hc.catalog->traits = content.combatCatalog()->traits;
        hc.singleFormation();
        hc.bind(6, { 11, 12 });
        auto hz = hc.character(6);
        BattleFixtureSetup fxc;
        fxc.enemyHp = 1000000;
        auto setupC = hc.prepare({ { hz, 0, false } }, 0x902, fxc);
        for(auto& [id, item] : hc.catalog->equipment) item.criticalRate = 100;
        setupC.clock.meters[4] = 12;
        hc.battle.beginPrepared(setupC, tt::CombatRandom(uint16_t(0x902)));
        hc.runOpening();
        hc.pauseAll();
        hc.ready(0);
        check(hc.battle.command({ 0, tt::BattleAttack{ 4 } }), "Could not queue Huang Zhong crit attack");
        bool sawBeam = false, sawFlash = false;
        for(unsigned i = 0; i < 400 && hc.battle.actionsCompleted == 0; ++i) {
            hc.battle.step();
            if(hc.battle.view.transientVfxCount() > 0) sawBeam = true;
            if(hc.battle.view.hasTargetFlash(4)) sawFlash = true;
        }
        const auto& cev = std::get<tt::AttackSettlementEvent>(hc.battle.settlementEvents().back());
        check(hc.battle.actionsCompleted == 1 && cev.criticalPierceTriggered && sawBeam && sawFlash &&
                  hc.battle.state.traitsFor(0).sharpArrows() == 2 && hc.battle.state.clock.meters[4] == 12,
              "Ding Jun crit missing beam, warm target flash, or 2 Sharp Arrow stacks");
        const auto recoloredBowImg = hc.battle.render();
        check(recoloredBowImg.size() == 320 * 224, "Failed to render Huang Zhong Sharp Arrow recolored bow");

        // Reach 3 stacks and trigger charged sniper shot: consumes all 3 stacks and drains 8 ATB (12 -> 4).
        hc.battle.state.traitsFor(0).addSharpArrows(1);
        check(hc.battle.state.traitsFor(0).sharpArrows() == 3, "Expected 3 Sharp Arrow stacks");
        hc.ready(0);
        check(hc.battle.command({ 0, tt::BattleAttack{ 4 } }), "Could not queue Huang Zhong charged sniper attack");
        bool sawChargedBeam = false;
        for(unsigned i = 0; i < 400 && hc.battle.actionsCompleted == 1; ++i) {
            hc.battle.step();
            if(hc.battle.view.transientVfxCount() > 0) sawChargedBeam = true;
        }
        const auto& cev2 = std::get<tt::AttackSettlementEvent>(hc.battle.settlementEvents().back());
        check(hc.battle.actionsCompleted == 2 && cev2.critical && cev2.criticalPierceTriggered && sawChargedBeam &&
                  hc.battle.state.traitsFor(0).sharpArrows() == 0 && hc.battle.state.clock.meters[4] == 6,
              "Huang Zhong 3-stack charged sniper shot did not consume stacks, fire beam, or drain 6 ATB");
    }
    // 3. Jiang Wei (Wen Wu + Zhi Ji): spear recolor + impact tint + sword qi + weakness flash.
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        h.bind(8,{15,16});
        auto jiangwei=h.character(8);
        unsigned elemSkill=0,elemId=0;
        for(const auto id:jiangwei.tactics){
            if(!id)continue;
            const auto& sk=h.battle.rules.skill(id);
            if(sk.operation==tt::SkillOperation::ElementalDamage&&sk.element>0){elemSkill=id;elemId=sk.element;break;}
        }
        check(elemSkill!=0,"Jiang Wei missing elemental tactic");
        BattleFixtureSetup fx;fx.enemyHp=10000000;
        // Set enemy element to trigger weakness if available, or test both paths
        for(unsigned cand=1;cand<=5;++cand){
            fx.enemyElement=cand;
            auto probe=h.prepare({{jiangwei,0,false}},0xa01,fx);
            if(h.battle.rules.spellAffinity(elemId,probe.units[0],probe.units[4],nullptr)==2)break;
        }
        auto setup=h.prepare({{jiangwei,0,false}},0xa01,fx);
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0xa01)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,elemSkill,4}}),"Could not queue Jiang Wei tactic");
        bool sawWeakFlash=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            if(h.battle.view.hasTargetFlash(4))sawWeakFlash=true;
        }
        check(h.battle.actionsCompleted==1&&h.battle.state.traitsFor(0).storedTacticMemory().has_value(),
              "Wen Wu did not store tactic element");
        check(sawWeakFlash,"Zhi Ji weakness hit missing 2-frame target flash");
        const auto recoloredImg=h.battle.render();
        check(recoloredImg.size()==320*224,"Failed to render Jiang Wei recolored spear");

        // Normal attack detonates stored element: impact_tint + dual popup + spear restores
        h.ready(0);
        check(h.battle.command({0,tt::BattleAttack{4}}),"Could not queue Jiang Wei detonation attack");
        bool sawImpactTint=false,sawDual=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==1;++i){
            h.battle.step();
            if(h.battle.view.transientVfxCount()>0)sawImpactTint=true;
            if(h.battle.view.activePopups(4).size()>=2)sawDual=true;
        }
        check(h.battle.actionsCompleted==2&&sawImpactTint&&sawDual&&
              !h.battle.state.traitsFor(0).storedTacticMemory().has_value(),
              "Wen Wu normal attack detonation missing impact tint, dual popup, or spear restore");

        // Tactic detonates stored normal attack: sword_qi + dual popup
        h.ready(0);
        check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,elemSkill,4}}),"Could not queue Jiang Wei tactic detonation");
        bool sawSwordQi=false,sawSkillDual=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==2;++i){
            h.battle.step();
            if(h.battle.view.transientVfxCount()>0)sawSwordQi=true;
            if(h.battle.view.activePopups(4).size()>=2)sawSkillDual=true;
        }
        check(h.battle.actionsCompleted==3&&sawSwordQi&&sawSkillDual,
              "Wen Wu tactic detonation missing sword qi or dual popup");
    }
}

void vfx06EnemyTraitsAndInspect(const tt::Content& content){
    // 1. Enemy trait 120 (Zhong Cheng) uses formation_damage instead of guard_substitute.
    {
        const auto* t120=content.combatCatalog()->trait(120);
        check(t120!=nullptr&&t120->effects.size()==1&&
              t120->effects[0].effect==Effect::FormationDamage&&
              t120->effects[0].primary==10&&t120->effects[0].secondary==30&&
              t120->bossEffects&&t120->bossEffects->at(0).primary==15&&t120->bossEffects->at(0).secondary==45,
              "Trait 120 Zhong Cheng did not switch to formation_damage");

        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        for(auto& formation:h.catalog->formations){
            if(formation.kind!=0||formation.members.empty())continue;
            const auto member=formation.members.front();
            formation.members.assign(3,member);
        }
        const auto guanyu=h.character(2); // level 5000
        BattleFixtureSetup fx;fx.enemyHp=10000000;
        auto setup=h.prepare({{guanyu,0,false}},0xb01,fx);
        setup.traitsFor(4).bind(120);
        auto setupBase=setup;
        setupBase.traitsFor(4)=tt::CombatantTraits{};

        const tt::DamageContext hit{0,4,tt::DamageOrigin::NormalAttack,0,false,1};
        auto r1=h.battle.random,r2=h.battle.random;
        const uint64_t baseDmg=tt::combat_traits::settleDamage(setupBase,*h.catalog,r1,hit,0,1000);
        const uint64_t loyalDmg=tt::combat_traits::settleDamage(setup,*h.catalog,r2,hit,0,1000);
        check(baseDmg==1000&&loyalDmg==800,"Trait 120 Zhong Cheng should reduce direct damage by 20% with 2 living allies");
    }
    // 2. Level-1 Liu Bei has Inspect (skill 29), and inspectPanel shows single/multi/sealed/none traits.
    {
        auto runInspect=[&](std::initializer_list<uint16_t> enemyTraits,bool sealed,const std::string& expected){
            Harness h(content,false);
            h.catalog->traits=content.combatCatalog()->traits;
            h.singleFormation();
            auto liubei1=h.battle.rules.createCharacter(1,1);
            liubei1.mp=50;
            check(std::find(liubei1.tactics.begin(),liubei1.tactics.end(),29)!=liubei1.tactics.end(),
                  "Level-1 Liu Bei missing Inspect tactic 29");
            BattleFixtureSetup fx;fx.enemyHp=1000;
            auto setup=h.prepare({{liubei1,0,false}},0xb02,fx);
            for(const auto tid:enemyTraits)setup.traitsFor(4).bind(tid);
            if(sealed)setup.traitsFor(4).applySeal(true,1,3);
            h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0xb02)));
            h.runOpening();h.pauseAll();h.ready(0);
            const auto opts=h.battle.availableCommands(0);
            check(std::any_of(opts.tactics.begin(),opts.tactics.end(),[](const auto& t){return t.id==29;}),
                  "Level-1 Liu Bei cannot select Inspect tactic 29");
            check(h.battle.command({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,29,4}}),"Could not queue Inspect 29");
            bool sawTraits=false;
            for(unsigned i=0;i<600&&h.battle.actionsCompleted==0;++i){
                h.battle.step();
                if(!h.battle.view.activeInspectTraits().empty()){
                    check(h.battle.view.activeInspectTraits()==expected,"Inspect panel trait text mismatch");
                    const auto img=h.battle.render();
                    check(img.size()==320*224,"Inspect panel render failed");
                    sawTraits=true;
                }
            }
            check(h.battle.actionsCompleted==1&&sawTraits,"Inspect panel did not display enemy traits");
        };
        runInspect({101},false,"暴躁");
        runInspect({101,102,135},false,"暴躁、迅猛、戒备");
        runInspect({101},true,"暴躁（封）");
        runInspect({},false,"无特性");
    }
    // 3. Enemy sudden trait top-left non-blocking flash (e.g. 116 Wan Qiang).
    {
        Harness h(content,false);
        h.catalog->traits=content.combatCatalog()->traits;
        h.singleFormation();
        const auto guanyu=h.character(2); // level 5000
        BattleFixtureSetup fx;fx.enemyHp=100;
        auto setup=h.prepare({{guanyu,0,false}},0xb03,fx);
        setup.traitsFor(4).bind(116);
        h.battle.beginPrepared(setup,tt::CombatRandom(uint16_t(0xb03)));
        h.runOpening();h.pauseAll();h.ready(0);
        check(h.battle.command({0,tt::BattleAttack{4}}),"Could not queue attack against Wan Qiang enemy");
        bool sawNotice=false;
        for(unsigned i=0;i<400&&h.battle.actionsCompleted==0;++i){
            h.battle.step();
            if(const auto n=h.battle.view.activeEnemyTraitNotice()){
                check(*n=="顽强","Enemy trait notice text mismatch");
                sawNotice=true;
            }
        }
        check(h.battle.actionsCompleted==1&&sawNotice,"Enemy sudden trait top-left notice did not appear");
        for(unsigned i=0;i<25;++i)h.battle.step();
        check(!h.battle.view.activeEnemyTraitNotice(),"Enemy sudden trait notice did not expire");
    }
}

void weiYanKuangguAndQimou(const tt::Content& content){
    const auto prodCatalog=content.combatCatalog();
    const auto* kuangguDef=prodCatalog->trait(17);
    const auto* qimouDef=prodCatalog->trait(18);
    check(kuangguDef && kuangguDef->effects.size() == 2 && kuangguDef->effects[0].effect == Effect::MissingHpDamage &&
              kuangguDef->effects[0].primary == 80 && kuangguDef->effects[0].secondary == 60 &&
              kuangguDef->effects[1].effect == Effect::ActionChainRecovery && kuangguDef->effects[1].primary == 35 &&
              kuangguDef->effects[1].secondary == 15 &&
              kuangguDef->effects[1].resourceMode == tt::ChainRecoveryResourceMode::HpFirstThenMp,
          "Kuanggu production trait config mismatch");
    check(qimouDef && qimouDef->effects.size() == 1 && qimouDef->effects[0].effect == Effect::QimouFollowUp &&
              qimouDef->effects[0].primary == 15 && qimouDef->effects[0].secondary == 120 &&
              qimouDef->effects[0].probability == 45 && qimouDef->effects[0].freeCostHpPercent == 20 &&
              qimouDef->effects[0].replaceDefeatedTarget,
          "Qimou production trait config mismatch");
    const auto& wyDef=prodCatalog->characters.at(9);
    check(wyDef.traits.size()==2&&wyDef.traits[0].id==17&&wyDef.traits[0].minLevel==30&&
          wyDef.traits[1].id==18&&wyDef.traits[1].minLevel==30,
          "WeiYan trait bindings or unlock levels mismatch");

    // Direct rule checks: HP cost floor/min-1, HP<=1 no trigger, 0-damage no Kuanggu,
    // 25% floor, missing-resource cap, HP-first then MP when HP full.
    {
        Harness fixture(content);
        fixture.catalog->traits.push_back(*kuangguDef);
        fixture.catalog->traits.push_back(*qimouDef);
        fixture.bind(9,{17,18});
        auto wy=fixture.battle.rules.createCharacter(9,99);
        auto setup=fixture.prepare({{wy,0,false}});
        tt::CombatRandom rng;
        // 1) HP <= 20% maxHp triggers Qimou for free (0 HP cost) and converts 15% maxHp * 120% into flatPowerBonus
        for(auto& t : fixture.catalog->traits)
            if(t.id == 18) t.effects[0].probability = 100;
        setup.units[0].hp=1;
        std::vector<tt::DerivedAction> strikes;
        const auto costAt1=tt::combat_traits::qimouFollowUp(setup,*fixture.catalog,rng,0,std::nullopt,false,4,true,1,1,strikes);
        const auto expectedFreeBonus =
            tt::combat_arithmetic::percent(tt::combat_arithmetic::percent(setup.party[0].maxHp, 15), 120);
        check(costAt1 == 0 && strikes.size() == 1 && strikes[0].isQimouFollowUp &&
                  strikes[0].flatPowerBonus == expectedFreeBonus && setup.units[0].hp == 1,
              "Qimou low-HP free-cost follow-up or 120% power conversion mismatch");
        strikes.clear();

        // 2) Above 20% maxHp: costs 15% current HP and converts 120% of cost into flatPowerBonus
        const uint64_t highHp = setup.party[0].maxHp;
        setup.units[0].hp = highHp;
        const auto costHigh = tt::combat_traits::qimouFollowUp(setup, *fixture.catalog, rng, 0, std::nullopt, false, 4,
                                                               true, 2, 2, strikes);
        const uint64_t expectedCost = tt::combat_arithmetic::percent(highHp, 15);
        const uint64_t expectedPaidBonus = tt::combat_arithmetic::percent(expectedCost, 120);
        check(costHigh == expectedCost && setup.units[0].hp == highHp - expectedCost && strikes.size() == 1 &&
                  strikes[0].isQimouFollowUp && strikes[0].flatPowerBonus == expectedPaidBonus,
              "Qimou 15% HP cost or 120% power conversion mismatch");
        strikes.clear();

        // 3) 0 damage does not trigger Kuanggu
        setup.units[0].hp=100;
        const auto zeroRec=tt::combat_traits::actionChainRecovery(setup,*fixture.catalog,rng,0,0,4);
        check(zeroRec.healHp==0&&zeroRec.healMp==0,"Kuanggu triggered on 0 damage");

        // 4) 35% HP floor & uncapped up to missing HP
        setup.units[0].hp=500;
        const auto smallRec=tt::combat_traits::actionChainRecovery(setup,*fixture.catalog,rng,0,67,5);
        check(smallRec.healHp == 23 && smallRec.healMp == 0, "Kuanggu 35% floor mismatch (floor(67*0.35)=23)");
        const auto cappedRec=tt::combat_traits::actionChainRecovery(setup,*fixture.catalog,rng,0,10000,6);
        const uint64_t expectedMissingHp=setup.party[0].maxHp-500;
        check(cappedRec.healHp==expectedMissingHp&&cappedRec.healMp==0,"Kuanggu uncapped HP recovery mismatch");

        // 5) Full HP recovers MP at 15% up to missing MP
        setup.units[0].hp=setup.party[0].maxHp;
        setup.units[0].mp=100;
        const auto mpRec=tt::combat_traits::actionChainRecovery(setup,*fixture.catalog,rng,0,10000,7);
        const uint64_t expectedMissingMp=setup.party[0].maxMp-100;
        check(mpRec.healHp == 0 && mpRec.healMp == std::min<uint64_t>(1500, expectedMissingMp),
              "Kuanggu full-HP 15% MP recovery mismatch");
    }

    // Battle integration: normal attack + Qimou follow-up shares one Kuanggu cap and does not recurse.
    {
        Harness fixture(content);
        fixture.singleFormation();
        fixture.catalog->traits.push_back(*kuangguDef);
        fixture.catalog->traits.push_back(*qimouDef);
        fixture.bind(9,{17,18});
        for(auto& t:fixture.catalog->traits)if(t.id==18)t.effects[0].probability=100;
        auto wy=fixture.battle.rules.createCharacter(9,99);
        fixture.prepare({{wy,0,false}});
        fixture.battle.state.units[4].hp=50000;
        fixture.battle.state.units[0].hp=500;
        fixture.runOpening();
        fixture.pauseAll();
        fixture.ready(0);
        fixture.allyAttack(4);
        fixture.run([&]{return fixture.battle.actionsCompleted>=1&&fixture.battle.actionStage()==tt::BattleActionStage::Idle;},
                    2000,"WeiYan Qimou+Kuanggu attack chain timed out");
        fixture.settle(200);
        // Qimou triggered exactly once (no infinite chain), deducted 50 HP (500 -> 450),
        // then Kuanggu healed once capped only by missing HP.
        check(fixture.battle.state.traitsFor(0).activations(18,Event::ActionEnd,Effect::QimouFollowUp)==1,
              "Qimou did not trigger exactly once on normal attack");
        check(fixture.battle.state.traitsFor(0).activations(17,Event::ActionEnd,Effect::ActionChainRecovery)==1,
              "Kuanggu did not settle exactly once for the combined action chain");
        check(fixture.battle.state.units[0].hp>450&&fixture.battle.state.units[0].hp<=fixture.battle.state.party[0].maxHp,
              "Combined attack+Qimou chain did not apply Kuanggu recovery");
    }
}

void qimouPlaybackStaysInPlace(const tt::Content& content) {
    using Stage = tt::BattleActionStage;
    using Skill = tt::BattleSkill;
    for(const bool cast : { false, true }) {
        Harness fixture(content, false);
        fixture.singleFormation();
        fixture.makeDeterministic(50000);
        fixture.catalog->traits.push_back(*content.combatCatalog()->trait(18));
        fixture.catalog->traits.back().effects.front().probability = 100;
        fixture.bind(9, { 18 });
        constexpr unsigned counterTrait = 9601;
        fixture.catalog->traits.push_back(trait(counterTrait, Event::DirectDamageReceived, Effect::CounterStrike, 60));
        for(const auto& enemy : fixture.catalog->enemies) fixture.catalog->enemyTraits[enemy.id] = { { counterTrait } };

        auto hero = fixture.character(9);
        auto random = tt::CombatRandom(0x5eed);
        auto prepared = fixture.rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, random);
        for(unsigned slot = 1; slot < prepared.units.size(); ++slot) prepared.clock.pause(slot);
        prepared.clock.markReady(0);
        auto& battle = fixture.battle;
        battle.beginPrepared(std::move(prepared), random);
        fixture.runOpening();
        const tt::BattleAction action = cast ? tt::BattleAction{ Skill{ tt::BattleSkillKind::Tactic, 30, 4 } }
                                             : tt::BattleAction{ tt::BattleAttack{ 4 } };
        check(battle.command({ 0, action }), "Could not queue the Qimou playback fixture");

        const auto* art = content.battleArtCatalog()->party(9);
        const auto& normalFrames = art->clips.at("attack").frames;
        const auto& comboFrames = art->clips.at("combo").frames;
        size_t strikes = 0;
        size_t observedEvents = 0;
        int actionX = 0;
        bool sawCost = false, sawComboFrame = false, sawRetreat = false;
        fixture.run(
            [&] {
                const int x = battle.view.actorOffsetX()[0];
                const auto& events = battle.settlementEvents();
                for(; observedEvents < events.size(); ++observedEvents) {
                    const auto* attack = std::get_if<tt::AttackSettlementEvent>(&events[observedEvents]);
                    const auto* skill = std::get_if<tt::SkillSettlementEvent>(&events[observedEvents]);
                    if(!(cast ? (skill && skill->actor == 0) : (attack && attack->actor == 0))) continue;
                    if(++strikes == 1)
                        actionX = x;
                    else
                        check(sawCost, "Qimou started before the red HP cost was displayed");
                }
                for(const auto& popup : battle.view.activePopups(0)) {
                    if(sawCost || !popup.color) continue;
                    check(popup.amount == hero.hp - battle.state.units[0].hp && popup.amount > 0,
                          "Qimou did not show the paid HP cost");
                    const auto ink = *popup.color;
                    check((ink >> 16) > 180 && ((ink >> 8) & 255) < 80 && (ink & 255) < 80,
                          "Qimou HP cost did not use red ink");
                    const auto pixels = battle.render();
                    check(std::find(pixels.begin(), pixels.end(), ink) != pixels.end(),
                          "Qimou HP cost was not drawn in red");
                    sawCost = true;
                }
                if(strikes && !sawRetreat) {
                    check(x == actionX && actionX < 0, "Qimou moved away before the follow-up finished");
                    const auto frame = battle.view.actorFrames()[0];
                    const auto usesFrame = [frame](const auto& entry) { return entry.frame == frame; };
                    sawComboFrame =
                        sawComboFrame || (std::any_of(comboFrames.begin(), comboFrames.end(), usesFrame) &&
                                          std::none_of(normalFrames.begin(), normalFrames.end(), usesFrame));
                    if(battle.actionStage() == Stage::Retreat) {
                        check(strikes == 2, "Retreat started before Qimou's second strike");
                        sawRetreat = true;
                    }
                }
                return sawRetreat && x == 0 && battle.actionStage() == Stage::Idle;
            },
            2000, "Qimou playback did not return after the follow-up");
        check(cast || sawComboFrame, "Qimou's follow-up used the normal blade frames");
        check(battle.state.traitsFor(4).activations(counterTrait, Event::DirectDamageReceived, Effect::CounterStrike) >
                  0,
              "The playback fixture did not queue the competing counterattack");
    }
}

void worldFrameSeedsPreserveHighBits() {
    const auto trace = [](uint32_t frame) {
        auto random = tt::CombatRandom::fromWorldFrame(frame);
        std::vector<uint32_t> result{ random.snapshot(), random.presentationPhase() };
        result.push_back(random.formationChoice(331));
        auto opening = random.opening();
        for(unsigned seat = 0; seat < 8; ++seat) result.push_back(opening.index(33));
        for(unsigned i = 0; i < 16; ++i) {
            random.clockStep();
            result.push_back(random.snapshot());
            result.push_back(random.enemyDecision(100));
            result.push_back(random.spellTarget(4));
            auto status = random.statuses();
            result.push_back(status.index(100));
            result.push_back(random.effectChancePercent());
            result.push_back(random.traitChanceIndex(i));
            result.push_back(random.poisonDamage({ 3, 20 }));
            result.push_back(random.enemyRecoveryIndex(33));
            auto attack = random.attack();
            result.push_back(attack.chancePercent(75));
            result.push_back(attack.variation());
            result.push_back(random.presentationPhase());
        }
        return result;
    };
    for(const uint32_t frame : { 0u, 1u, 65535u, 65536u, 65537u, 0x80000001u }) {
        const auto sampled = trace(frame);
        const auto replay = trace(frame);
        check(sampled == replay && sampled.front() == (frame ? frame : 0x9e3779b9u),
              "World battle seed was truncated or no longer replays consistently");
    }
    for(const uint32_t frame : { 0u, 1u, 65535u }) {
        const auto early = trace(frame);
        const auto later = trace(frame + 65536u);
        check(!std::equal(early.begin() + 2, early.end(), later.begin() + 2),
              "A full opening and action trace repeated after 65,536 world frames");
    }
    const auto early = trace(1);
    const auto high = trace(0x80000001u);
    check(!std::equal(early.begin() + 2, early.end(), high.begin() + 2),
          "The highest world frame bit did not affect the battle sequence");
}

void zhangFeiIntimidateAndWanRenDi(const tt::Content& content) {
    Harness fixture(content);
    fixture.catalog->traits = content.combatCatalog()->traits;
    fixture.catalog->characterTraits = content.combatCatalog()->characterTraits;
    fixture.doubleFormation();
    const auto zhangFei = fixture.rules.createCharacter(3, 50);
    BattleFixtureSetup initial;
    initial.enemyHp = 100000;
    initial.enemyAction = tt::EnemyDecision::Wait;
    fixture.prepare({ { zhangFei, 0, false } }, 0x5eed, initial);
    fixture.runOpening();
    // 1. BattleStart applies 1 stack of Intimidate to 1 living enemy.
    const unsigned stacks4 = fixture.battle.state.traitsFor(4).intimidate();
    const unsigned stacks5 = fixture.battle.state.traitsFor(5).intimidate();
    check(stacks4 + stacks5 == 1 && (stacks4 == 1 || stacks5 == 1),
          "Zhang Fei BattleStart did not intimidate exactly one enemy by 1 stack");
    const unsigned targetSlot = stacks4 ? 4u : 5u;
    const unsigned otherSlot = stacks4 ? 5u : 4u;
    check(fixture.battle.render().size() == 320 * 224, "Failed to render Zhang Fei opening roar and she1 badge");

    // 2. Intimidate damage scales +12% / +24% / +36% on physical hits.
    tt::CombatRandom random;
    auto dmgState = fixture.battle.state;
    dmgState.traitsFor(4).clearIntimidate();
    dmgState.traitsFor(4).applyIntimidate(1);
    check(tt::combat_traits::settleDamage(dmgState, fixture.rules.definitions(), random,
                                          { 0, 4, tt::DamageOrigin::NormalAttack }, 0, 1000) == 1120,
          "1 stack of Intimidate did not grant +12% physical damage");
    dmgState.traitsFor(4).applyIntimidate(1);
    check(tt::combat_traits::settleDamage(dmgState, fixture.rules.definitions(), random,
                                          { 0, 4, tt::DamageOrigin::NormalAttack }, 0, 1000) == 1240,
          "2 stacks of Intimidate did not grant +24% physical damage");
    dmgState.traitsFor(4).applyIntimidate(5); // capped at 3
    check(dmgState.traitsFor(4).intimidate() == 3 &&
              tt::combat_traits::settleDamage(dmgState, fixture.rules.definitions(), random,
                                              { 0, 4, tt::DamageOrigin::NormalAttack }, 0, 1000) == 1360,
          "3 stacks of Intimidate did not cap at 3 or grant +36% physical damage");

    // 3. Active attack stacks +1 before damage; 2nd active attack hits 3 stacks and detonates, clearing to 0.
    fixture.pauseAll();
    const auto doAttack = [&](unsigned slot) {
        const auto done = fixture.battle.actionsCompleted;
        fixture.ready(0);
        check(fixture.battleCommand(0, slot), "Could not queue Zhang Fei attack");
        fixture.run([&] { return fixture.battle.actionsCompleted > done; });
    };
    doAttack(targetSlot);
    check(fixture.battle.state.traitsFor(targetSlot).intimidate() == 2,
          "First active attack did not raise target Intimidate from 1 to 2");
    doAttack(targetSlot);
    check(fixture.battle.state.traitsFor(targetSlot).intimidate() == 0,
          "Second active attack reaching 3 stacks did not detonate and clear Intimidate");

    // 4. Kill refunds +10 ATB and spreads +1 Intimidate to remaining living enemies.
    fixture.battle.state.units[targetSlot].hp = 1;
    fixture.battle.state.clock.meters[0] = 0;
    const unsigned otherBefore = fixture.battle.state.traitsFor(otherSlot).intimidate();
    doAttack(targetSlot);
    check(fixture.battle.state.units[targetSlot].outOfFight() && fixture.battle.state.clock.meters[0] >= 10 &&
              fixture.battle.state.traitsFor(otherSlot).intimidate() == otherBefore + 1,
          "Zhang Fei kill did not refund 10 ATB and spread 1 Intimidate stack to remaining enemies");
}

void huangZhongSharpArrowAndDingJun(const tt::Content& content) {
    Harness fixture(content);
    fixture.catalog->traits = content.combatCatalog()->traits;
    fixture.catalog->characterTraits = content.combatCatalog()->characterTraits;
    fixture.singleFormation();
    const auto huangZhong = fixture.rules.createCharacter(6, 50);
    BattleFixtureSetup initial;
    initial.enemyHp = 50000;
    initial.enemyAction = tt::EnemyDecision::Wait;
    fixture.prepare({ { huangZhong, 0, false } }, 0x5eed, initial);
    fixture.runOpening();

    tt::CombatRandom random;
    // 1. 0 stacks: +35 crit chance, 35% normal / 55% crit pierce, not charged.
    tt::DamageModifiers mods{};
    tt::combat_traits::resolveAttack(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 0, mods, nullptr,
                                     true);
    check(mods.criticalChancePoints == 35 && mods.defensePiercePercent == 35 && mods.criticalPiercePercent == 20 &&
              !mods.chargedSniperShot,
          "Huang Zhong 0-stack modifiers (+35 crit, 35%/55% pierce) incorrect");

    // 2. Active non-crit hit gains 1 Sharp Arrow (+10 crit); derived attack does not gain stacks.
    fixture.battle.state.clock.meters[4] = 10;
    tt::combat_traits::attackLanded(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 100,
                                    tt::StrikeOrigin::FollowUp, 0, 1, false, false);
    check(fixture.battle.state.traitsFor(0).sharpArrows() == 0, "Derived attack should not grant Sharp Arrow stacks");
    tt::combat_traits::attackLanded(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 100,
                                    tt::StrikeOrigin::ActiveAttack, 0, 2, false, false);
    check(fixture.battle.state.traitsFor(0).sharpArrows() == 1 && fixture.battle.state.clock.meters[4] == 10,
          "Active non-crit hit did not grant 1 Sharp Arrow stack without ATB drain");
    mods = {};
    tt::combat_traits::resolveAttack(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 0, mods, nullptr,
                                     true);
    check(mods.criticalChancePoints == 45 && !mods.chargedSniperShot,
          "1 Sharp Arrow stack did not add +10 crit chance");

    // 3. Active crit hit gains 2 Sharp Arrow stacks (capped at 3).
    tt::combat_traits::attackLanded(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 100,
                                    tt::StrikeOrigin::ActiveAttack, 0, 3, true, false);
    check(fixture.battle.state.traitsFor(0).sharpArrows() == 3, "Active crit hit did not raise Sharp Arrows to 3");

    // 4. Derived attack at 3 stacks gets +30 crit bonus without consuming stacks.
    mods = {};
    tt::combat_traits::resolveAttack(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 0, mods, nullptr,
                                     false);
    check(mods.criticalChancePoints == 65 && !mods.chargedSniperShot &&
              fixture.battle.state.traitsFor(0).sharpArrows() == 3,
          "Derived attack at 3 stacks should keep stacks and apply +30 crit bonus");

    // 5. Active attack at 3 stacks consumes all 3 -> guaranteed crit, 80% pierce, +35% crit dmg, drains 6 ATB, no
    // regain.
    mods = {};
    tt::combat_traits::resolveAttack(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 0, mods, nullptr,
                                     true);
    check(mods.chargedSniperShot && mods.criticalChancePoints == 100 && mods.defensePiercePercent == 80 &&
              mods.criticalPiercePercent == 0 && mods.criticalDamagePercent == 35 &&
              fixture.battle.state.traitsFor(0).sharpArrows() == 0,
          "3-stack charged sniper shot modifiers or stack consumption incorrect");
    tt::combat_traits::attackLanded(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 100,
                                    tt::StrikeOrigin::ActiveAttack, 0, 4, true, true);
    check(fixture.battle.state.clock.meters[4] == 4 && fixture.battle.state.traitsFor(0).sharpArrows() == 0,
          "Charged sniper shot did not drain 6 ATB or wrongly regained stacks");
    tt::combat_traits::attackLanded(fixture.battle.state, fixture.rules.definitions(), random, 0, 4, 100,
                                    tt::StrikeOrigin::ActiveAttack, 0, 5, true, true);
    check(fixture.battle.state.clock.meters[4] == 0, "Charged sniper ATB drain did not clamp at 0");
}

int main(int argc,char** argv){try{
        worldFrameSeedsPreserveHighBits();
        check(argc == 2, "Expected compiled content directory");
        tt::Content content(tt::fs::u8path(argv[1]));
        authoredAndPreparedTraitLimits(content);
        seatsAndGaugeThresholds(content);
        productionTraits(content);
        zhangFeiIntimidateAndWanRenDi(content);
        huangZhongSharpArrowAndDingJun(content);
        weiYanKuangguAndQimou(content);
        qimouPlaybackStaysInPlace(content);
        lockstepWithoutTraits(content, 99);
        lockstepWithoutTraits(content, 5000);
        structuredSettlementEvents(content);
        vfx03LiuGuanZhang(content);
        vfx04ZhaoYunMaChao(content);
        vfx05ZhugeHuangJiang(content);
        vfx06EnemyTraitsAndInspect(content);
        attackModifiers(content);
        accuracyAndPierce(content);
        recoveryModifiers(content);
        fullRestoreItem(content);
        healingSourcesAndDiscountedTactic(content);
        woundConsumedByEffectiveTreatment(content);
        activeTeamDamageAfterTreatment(content);
        intelligenceBoostsGroupAttackItem(content);
        tacticMarkExpiresOnMarkedAction(content);
        elementalAttackExchange(content);
        atbAndSpecialGaugeTraits(content);
        enemyTargetAndKillRefund(content);
        poisonDurationAndEndOfActionRecovery(content);
        traitSealActsOnTheOpeningHit(content);
        traitSealExpiryAndRecovery(content);
        openingStrike(content);
        characterTraitUnlock(content);
        enemyThirdTrait(content);
        counterStrikes(content);
        guardAndTwoTraits(content);
        conditionalGuard(content);
        followUpReplacesDefeatedTarget(content);
        splashAfterFollowUp(content);
        splashUsesEachTargetsDefense(content);
        derivedAttackPower(content);
        firstLethalHit(content);
        rendingAttack(content);
        defenseBonusAndRepeatedTactic(content);
        postDamageEffects(content);
        killAndDerivedRewards(content);
        limitsProbabilityAndState(content);
        widenedTraitLimitsPreserveCounterOrder(content);
        groupedTraitEffects(content);
        damageStages(content);
        conditionalDamage(content);
        std::cout << "Battle trait architecture checks passed\n";
        return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
