#include "tt/battle/session.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/render/interface_view.hpp"
#include "tt/ui/battle_interaction.hpp"
#include "tt/ui/battle_hud_model.hpp"
#include "source_fixture_bundle.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if(!ok) throw std::runtime_error(message);
}
template <class Action> void rejects(Action action) {
    bool rejected = false;
    try {
        action();
    } catch(const std::exception&) { rejected = true; }
    check(rejected, "Invalid battle transaction accepted");
}
void characterBindings(const tt::Content& content, const tt::CombatRules& rules) {
    tt::PartyRoster party(rules);
    for(auto id : { 7u, 6u, 4u, 8u }) {
        party.recruit(id);
        auto character = rules.createCharacter(id, 60);
        character.recoveryMeter = 33;
        party.replaceRecord(id, character);
    }
    party.setFormation({ 7, 6, 4, 8, 0, 0, 0, 0 });
    party.setRear(6, true);
    tt::BattleSession battle(content);
    battle.begin({ 4355, tt::FormationBattle{ 27 }, {} }, party, {});
    const auto& runtime = battle.runtime();
    check(runtime.state.characterOrder() == std::array<uint32_t, 4>{ 7, 6, 4, 8 },
          "Battle replaced character IDs with actor numbers");
    check(runtime.state.units[1].rear && !runtime.state.units[0].rear, "Rear rank was not carried by the combat unit");
    check(runtime.view.frameLibrary(0) == "machao" && runtime.view.frameLibrary(1) == "huangzhong" &&
              runtime.view.frameLibrary(2) == "kongming",
          "Battle art was not selected by character");
    // Original BIN table at 0x105A00, indexed by original battle actors 6, 4, 7.
    check(rules.specialSkills(runtime.state.party[0]) == std::vector<unsigned>({ 79, 84, 83 }),
          "Ma Chao received another character's skills");
    check(rules.specialSkills(runtime.state.party[1]) == std::vector<unsigned>({ 82, 86 }),
          "Huang Zhong received another character's skills");
    check(rules.specialSkills(runtime.state.party[2]) == std::vector<unsigned>({ 79 }),
          "Kongming received another character's skills");
    for(unsigned slot = 0; slot < 3; ++slot)
        check(runtime.preferredTarget(slot, { tt::TargetSide::Ally }) == slot,
              "Default ally target was selected using a presentation identity");
    const std::array<unsigned, 2> own{ 84, 82 }, other{ 82, 84 };
    std::array<bool, 2> queued{};
    bool waitingForSpecials = false;
    unsigned specialsStart = 0;
    for(unsigned frame = 0; frame < 10000; ++frame) {
        for(auto slot : runtime.readyAllies())
            if(slot < queued.size() && !queued[slot]) {
                check(!battle.command({ slot, tt::BattleSkill{ tt::BattleSkillKind::Special, other[slot], 4 } }),
                      "Accepted another character's special skill");
                queued[slot] = battle.command({ slot, tt::BattleSkill{ tt::BattleSkillKind::Special, own[slot], 4 } });
                check(queued[slot], "Rejected the character's own special skill");
            }
        if(queued[0] && queued[1] && !waitingForSpecials) {
            waitingForSpecials = true;
            specialsStart = runtime.actionsCompleted;
        }
        if(waitingForSpecials && runtime.actionsCompleted >= specialsStart + 2) break;
        battle.step();
    }
    check(queued[0] && queued[1] && waitingForSpecials && runtime.actionsCompleted >= specialsStart + 2,
          "Character specials did not run");
    runtime.render();
}
void battleGrowth(const tt::Content& content, const tt::CombatRules& rules, unsigned startingLevel) {
    tt::PartyRoster party(rules);
    party.recruit(1);
    auto hero = rules.createCharacter(1, startingLevel);
    const unsigned healCost = rules.skill(1).mpCost;
    hero.hp = hero.maxHp / 2;
    if(startingLevel <= 99)
        static_cast<tt::CharacterCombatData&>(hero) = rules.gainExperience(hero, hero.remainingXp - 1).character;
    hero.tactics[0] = 1;
    party.replaceRecord(1, hero);
    tt::BattleSession battle(content);
    battle.begin({ 512, tt::FormationBattle{ 0 }, {} }, party, {});
    const auto& runtime = battle.runtime();
    check(runtime.state.units[0].hp == hero.hp && runtime.state.units[0].mp == hero.mp,
          "Entry lost character HP or MP");
    bool cast = false, healed = false, attacked = false;
    std::optional<tt::Character> beforeGrowth;
    for(unsigned frame = 0; frame < 30000 && runtime.phase != tt::BattlePhase::Finished; ++frame) {
        for(auto actor : runtime.readyAllies()) {
            if(!cast) {
                cast = battle.command({ actor, tt::BattleSkill{ tt::BattleSkillKind::Tactic, 1, actor } });
            } else {
                const auto target = runtime.preferredTarget(actor, {});
                if(target && battle.command({ actor, tt::BattleAttack{ *target } })) attacked = true;
            }
        }
        const auto previousHp = runtime.state.units[0].hp;
        battle.step(frame % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        if(!beforeGrowth && runtime.phase == tt::BattlePhase::Victory)
            beforeGrowth = runtime.state.participantRecord(0);
        if(!healed && runtime.phase == tt::BattlePhase::Running && runtime.state.units[0].hp > previousHp) {
            healed = true;
            check(runtime.state.units[0].mp == hero.mp - healCost, "Healing did not spend MP from the active unit");
            auto background = runtime.render();
            check(tt::InterfaceView(content).battle(tt::buildBattleHud(runtime, {}), background, false).size() ==
                      320 * 224,
                  "Battle with updated HP/MP did not render");
        }
    }
    check(cast, "Resource fixture did not submit healing");
    check(healed, "Resource fixture did not heal the active unit");
    check(attacked && runtime.phase == tt::BattlePhase::Finished && runtime.outcome == tt::BattlePhase::Victory,
          "Resource fixture did not finish with a victory");
    const auto& unit = runtime.state.units[0];
    check(beforeGrowth.has_value(), "Missing pre-growth resource observation");
    const auto growth = rules.gainExperience(*beforeGrowth, runtime.xpReward);
    const auto& expected = growth.character;
    const auto created = rules.createCharacter(hero.id, expected.level);
    check(expected.maxHp == created.maxHp && expected.maxMp == created.maxMp && expected.strength == created.strength &&
              expected.defense == created.defense && expected.intelligence == created.intelligence &&
              expected.speed == created.speed && expected.magicDefense == created.magicDefense,
          "Victory and character creation used different attribute growth");
    if(startingLevel == 25) {
        check(!growth.levels.empty() && growth.levels.front().learnedSkill == 86 && growth.restoreResources,
              "Level 26 did not produce a skill notification and recovery");
    } else if(startingLevel <= 99)
        check(expected.level == startingLevel + 1 && growth.restoreResources,
              "Victory could not grow through level 99");
    else
        check(expected.level == startingLevel && !growth.restoreResources,
              "Victory without a level-up restored resources");
    const tt::Character record{ expected, growth.restoreResources ? expected.maxHp : beforeGrowth->hp,
                                growth.restoreResources ? expected.maxMp : beforeGrowth->mp };
    check(tt::Json(runtime.state.participantRecord(0)) == tt::Json(record),
          "Victory did not apply the prepared growth result");
    check(party.character(1).hp == hero.hp && party.character(1).mp == hero.mp,
          "Battle mutated formal HP/MP before settlement");
    battle.settle(party);
    check(party.character(1).hp == unit.hp && party.character(1).mp == unit.mp,
          "Settlement did not publish active HP/MP");
    for(unsigned frame = 0; frame < 8; ++frame) battle.step(tt::InputAction::Confirm);
    rejects([&] { battle.settle(party); });
    check(tt::Json(party.character(1)) == tt::Json(record), "Replaying the result advanced growth again");
}
void encounterAndSkillContracts(const tt::Content& content) {
    const auto catalog = content.combatCatalog();
    const tt::CombatRules rules(catalog);
    const std::vector<tt::BattleParticipant> party{ { rules.createCharacter(1), 0, false } };
    for(const auto& formation : catalog->formations) {
        const auto& encounter = catalog->encounter(formation.kind);
        check(encounter.enabled, "Disabled encounter had an available formation");
        unsigned seed = 0;
        if(encounter.choiceCount)
            while(seed < 4096 && tt::CombatRandom(seed).formationChoice(encounter.choiceCount) != formation.choice)
                ++seed;
        check(seed < 4096, "An advertised encounter choice could not be sampled");
        tt::CombatRandom random(seed);
        const auto setup = rules.prepareBattle(512, tt::FormationBattle{ uint16_t(formation.kind) }, party, random);
        check(setup.choice == formation.choice && setup.clock.enemyCount == formation.members.size(),
              "Prepared encounter did not use its declared choice");
        for(size_t i = 0; i < formation.members.size(); ++i)
            check(setup.units[i + 4].enemyId == formation.members[i].enemy, "Encounter choice changed its enemies");
    }
    check(!catalog->encounter(29).enabled && catalog->encounter(29).choiceCount == 0,
          "Disabled encounter 29 has choices");
    tt::CombatRandom random, unchanged = random;
    rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 29 }, party, random); });
    check(random.snapshot() == unchanged.snapshot(), "Disabled encounter consumed a random sample");
    tt::PartyRoster roster(rules);
    roster.recruit(1);
    tt::BattlePrepared disabled;
    disabled.setup =
        rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { roster.character(1), 0, false } }, disabled.random);
    disabled.setup.kind = 29;
    tt::BattleSession session(content);
    bool rejectedDisabled = false;
    try {
        session.beginPrepared(roster, disabled);
    } catch(const std::runtime_error& error) {
        rejectedDisabled = std::string(error.what()) == "Disabled encounter ID: 29";
    }
    check(rejectedDisabled && session.runtime().phase == tt::BattlePhase::Inactive,
          "Prepared battle bypassed the disabled encounter check");

    const auto rejectResource = [&](const char* resource, const tt::Json& document, const char* name,
                                    const char* expected) {
        const auto root =
            tt::test::sourceFixtureBundle(content.root, tt::fs::path("test-output") / name,
                                          { { "schema", 2 }, { "resources", { { resource, document } } } });
        const tt::Content invalid(root);
        bool rejected = false;
        try {
            static_cast<void>(tt::CombatCatalog(invalid));
        } catch(const std::runtime_error& error) {
            rejected = std::string(error.what()).find(expected) != std::string::npos;
        }
        check(rejected, "Invalid compiled combat resource failed to reach its matching validation");
    };
    const tt::ResourceBundle resources(content);
    auto skills = resources.json("skills.json");
    for(auto& skill : skills.at("skills"))
        if(skill.at("id") == 14) skill["all_targets"] = true;
    rejectResource("skills.json", skills, "rom10-group-drain", "skills.json/skills/14/all_targets");

    auto encounters = resources.json("encounters.json");
    auto normal = std::find_if(encounters.at("encounters").begin(), encounters.at("encounters").end(),
                               [](const auto& row) { return row.at("id") == 0; });
    check(normal != encounters.at("encounters").end(), "Missing normal encounter");
    auto& choices = normal->at("formations");
    choices.back()["choice"] = choices.front().at("choice");
    rejectResource("encounters.json", encounters, "rom12-duplicate-encounter", "Duplicate formation choice");
    choices.erase(choices.begin());
    rejectResource("encounters.json", encounters, "rom12-missing-encounter", "Missing formation choices");

    auto enemies = resources.json("enemies.json");
    enemies.at("enemies").front()["xp_reward"] = uint64_t(UINT32_MAX) + 1;
    rejectResource("enemies.json", enemies, "cap01-experience-overflow", "JSON number outside supported range");
}

void statusesAndModifiers(const tt::Content& content) {
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    catalog->effectChance.minPercent = catalog->effectChance.maxPercent = 100;
    std::fill(catalog->accuracy.enemyLevelHitRates.begin(), catalog->accuracy.enemyLevelHitRates.end(), 100);
    const tt::CombatRules rules(catalog);
    tt::CombatRandom random;
    auto setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { rules.createCharacter(1), 0, false } }, random);
    auto& enemy = setup.units[4];
    catalog->enemy(enemy.enemyId).hitRate = 100;
    const std::array operations{ tt::SkillOperation::Sleep, tt::SkillOperation::Blind, tt::SkillOperation::Poison,
                                 tt::SkillOperation::Confusion, tt::SkillOperation::Silence };
    for(unsigned index = 0; index < operations.size(); ++index) {
        enemy.ailment.clear();
        enemy.guarding = true;
        setup.clock.markReady(4);
        auto rolls = random.statuses();
        check(rules.tryAilment(setup, 0, 4, operations[index], rolls) == tt::AilmentAttempt::Applied,
              "A clear unit could not receive an ailment");
        const auto status = tt::CombatStatus(index);
        const bool preventsChoice = status == tt::CombatStatus::Sleep || status == tt::CombatStatus::Confusion;
        const auto turns = enemy.ailment.turns();
        check(enemy.ailment.has(status) && enemy.ailment.icon() == catalog->statusFrames.at(index) &&
                  enemy.canChoose() == !preventsChoice && enemy.guarding == !preventsChoice &&
                  setup.clock.ready(4) == !preventsChoice,
              "Ailment status icon, choice or guard behavior changed");
        for(const auto operation : operations)
            check(rules.tryAilment(setup, 0, 4, operation, rolls) == tt::AilmentAttempt::Blocked &&
                      enemy.ailment.has(status) && enemy.ailment.turns() == turns,
                  "An existing ailment was replaced or refreshed");
    }
    enemy.ailment.clear();
    const std::array<unsigned, 6> skills{ 16, 17, 18, 19, 23, 24 };
    const std::array counters{ &tt::CombatUnit::defenseBoost, &tt::CombatUnit::defenseWeaken,
                               &tt::CombatUnit::attackBoost,  &tt::CombatUnit::attackWeaken,
                               &tt::CombatUnit::haste,        &tt::CombatUnit::slow };
    for(size_t i = 0; i < skills.size(); ++i) {
        const unsigned caster = i % 2 ? 0 : 4;
        rules.resolveSkill(setup, caster, skills[i], { 4 }, random);
        check(enemy.*counters[i] == 3, "A temporary modifier did not begin with three uses");
    }
    tt::AttackScratch attack;
    rules.enemyPower(enemy, 1, random.attack(), attack);
    check(attack.hit && enemy.attackBoost == 2 && enemy.attackWeaken == 2 && enemy.defenseBoost == 3 &&
              enemy.defenseWeaken == 3,
          "Attack modifiers did not expire independently of defense");
    rules.damage(enemy, nullptr, random.attack(), attack);
    check(enemy.defenseBoost == 2 && enemy.defenseWeaken == 2 && enemy.haste == 3 && enemy.slow == 3,
          "Defense modifiers did not expire independently of readiness");
    setup.clock.complete(4);
    setup.clock.adjustMeter(4, tt::CombatClock::fullMeter);
    tt::BattleActions actions;
    setup.clock.step(setup.units, actions);
    check(enemy.haste == 2 && enemy.slow == 2 && setup.clock.ready(4), "Speed modifiers did not expire on readiness");
    for(size_t i = 0; i < skills.size(); ++i) {
        rules.resolveSkill(setup, i % 2 ? 0 : 4, skills[i], { 4 }, random);
        check(enemy.*counters[i] == 3, "A repeated modifier did not refresh its remaining uses to 3");
    }
    check(rules.skill(18).mpCost == 20, "Jili (skill 18) MP cost was not lowered to 20");
}

void groupSkillPotency(const tt::Content& content) {
    const tt::CombatRules rules(content.combatCatalog());
    std::vector<tt::BattleParticipant> party;
    for(unsigned i = 0; i < 4; ++i) party.push_back({ rules.createCharacter(i + 1, 60), i, false });
    unsigned seed = 0;
    const auto choiceCount = rules.definitions().encounter(4).choiceCount;
    while(seed < 4096 && tt::CombatRandom(seed).formationChoice(choiceCount) != 5) ++seed;
    check(seed < 4096, "Could not select a full enemy formation");
    tt::CombatRandom random(seed);
    auto setup = rules.prepareBattle(512, tt::FormationBattle{ 4 }, party, random);
    check(setup.clock.enemyCount == 4, "Group tactic fixture needs four enemies");
    for(unsigned slot = 0; slot < 4; ++slot) setup.units[slot].hp = 1;
    for(unsigned slot = 4; slot < 8; ++slot) setup.units[slot].type = 0;

    for(const unsigned skill : { 4u, 33u }) {
        const auto& definition = rules.skill(skill);
        const bool healing = skill == 4;
        const unsigned first = healing ? 0 : 4;
        const auto& caster = setup.party[0];
        const auto gear = rules.equipmentStats(caster);
        const auto totalInt = tt::combat_arithmetic::adjusted(caster.intelligence, gear.intelligence);
        const auto base =
            healing ? tt::combat_arithmetic::adjusted(caster.intelligence, gear.intelligence + definition.healingPower)
                    : tt::checkedAdd(tt::combat_arithmetic::percent(totalInt, definition.statScalePercent),
                                     definition.offensivePower);
        static constexpr std::array<unsigned, 4> allySplitRates{ 100, 70, 55, 45 };
        check(rules.skillTargetPolicy(skill).candidates(setup, 0) ==
                  std::vector<unsigned>{ first, first + 1, first + 2, first + 3 },
              "Group skill targeted the wrong side");
        for(const unsigned count : { 1u, 2u, 4u }) {
            auto state = setup;
            for(unsigned i = count; i < 4; ++i) {
                if(healing)
                    state.units[first + i].active = false;
                else
                    state.units[first + i].depart();
            }
            const auto targets = rules.skillTargetPolicy(skill).candidates(state, 0);
            check(targets.size() == count, "Group skill included an absent or departed unit");
            const auto result = rules.resolveSkill(state, 0, skill, targets, random);
            check(result.changes.size() == count && (healing || result.baseElementalDamage == base),
                  "Group skill did not retain the unsplit elemental amount or recipient count");
            for(const auto& change : result.changes) {
                const auto expected = [&]() -> uint64_t {
                    if(healing) return base / count;
                    const auto perTarget = tt::combat_arithmetic::percent(base, allySplitRates.at(count - 1));
                    auto mdef = rules.enemy(state.units[change.target].enemyId).magicDefense;
                    if(definition.mdefPiercePercent)
                        mdef = tt::combat_arithmetic::reduced(mdef, definition.mdefPiercePercent);
                    return tt::combat_arithmetic::hyperbolicDamage(perTarget, base, mdef);
                }();
                check(change.amount == expected &&
                          change.kind == (healing ? tt::CombatChange::HealHp : tt::CombatChange::DamageHp),
                      "Group skill did not apply equal split and magic defense mitigation");
            }
            if(healing && count == 4) {
                for(const auto& change : result.changes) {
                    auto final = change.amount;
                    tt::combat_traits::recoveryBoost(
                        state, rules.definitions(), random,
                        { 0, change.target, tt::RecoverySource::Spell, tt::RecoveryResource::Health }, 0, final);
                    check(final == change.amount + (change.target ? change.amount / 2 : 0),
                          "Group healing traits did not adjust the recipient after the split");
                }
            }
        }
        auto casualty = setup;
        casualty.units[first + 3].knockOut();
        const auto living = rules.skillTargetPolicy(skill).candidates(casualty, 0);
        check(living.size() == 3, "Group skill still included a defeated combatant");
        const auto result = rules.resolveSkill(casualty, 0, skill, living, random);
        for(const auto& change : result.changes) {
            const auto expected = [&]() -> uint64_t {
                if(healing) return base / 3;
                const auto perTarget = tt::combat_arithmetic::percent(base, allySplitRates.at(2));
                auto mdef = rules.enemy(casualty.units[change.target].enemyId).magicDefense;
                if(definition.mdefPiercePercent)
                    mdef = tt::combat_arithmetic::reduced(mdef, definition.mdefPiercePercent);
                return tt::combat_arithmetic::hyperbolicDamage(perTarget, base, mdef);
            }();
            check(change.amount == expected, "Group skill divided through a defeated target");
        }
    }
}

void hyperbolicPhysicalAndArithmeticContracts(const tt::Content& content) {
    // Large-integer overflow safety at 1e12 scale.
    const uint64_t trillion = 1'000'000'000'000ull;
    check(tt::combat_arithmetic::mulDiv(trillion, trillion, trillion) == trillion,
          "mulDiv overflowed or lost precision at 1e12 scale");
    check(tt::combat_arithmetic::mulDiv(trillion * 2, trillion, trillion * 5) == 400'000'000'000ull,
          "mulDiv exact quotient mismatch at 1e12 scale");
    check(tt::combat_arithmetic::hyperbolicDamage(trillion, trillion, trillion) == 400'000'000'000ull,
          "hyperbolicDamage overflowed or mismatched k=1.5 at 1e12 scale");
    check(tt::combat_arithmetic::hyperbolicDamage(500, 500, 200'000) == 1 &&
              tt::combat_arithmetic::hyperbolicDamage(1000, 1000, 200'000) == 3,
          "hyperbolicDamage mismatch against 200000 defense");

    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    const tt::CombatRules rules(catalog);
    tt::CombatUnit target;
    target.enemyId = 1;

    // Equal attack and defense has no 1..5 cliff, and post-crit is strictly 1.5x before trait crit bonus.
    catalog->enemy(1).defense = 1000;
    for(unsigned seed = 0; seed < 32; ++seed) {
        tt::AttackScratch normal;
        normal.hit = true;
        normal.power = 1000;
        tt::CombatRandom r1(seed);
        rules.damage(target, nullptr, r1.attack(), normal);
        check(normal.damage >= 384 && normal.damage <= 412 && normal.baseDamage == normal.damage,
              "Equal power/defense physical damage fell outside smooth hyperbolic 96%..103% band");

        tt::AttackScratch crit;
        crit.hit = true;
        crit.critical = true;
        crit.power = 1000;
        tt::CombatRandom r2(seed);
        rules.damage(target, nullptr, r2.attack(), crit);
        check(crit.damage == tt::combat_arithmetic::boosted(normal.damage, 50) && crit.baseDamage == crit.damage,
              "Post-critical damage is not strictly 1.5x non-critical at same variation sample");

        tt::DamageModifiers critMod;
        critMod.criticalDamagePercent = 20;
        tt::AttackScratch traitCrit;
        traitCrit.hit = true;
        traitCrit.critical = true;
        traitCrit.power = 1000;
        tt::CombatRandom r3(seed);
        rules.damage(target, nullptr, r3.attack(), traitCrit, 0, critMod);
        check(traitCrit.damage == tt::combat_arithmetic::scaled(crit.damage, 20) &&
                  traitCrit.baseDamage == traitCrit.damage,
              "Trait critical damage did not stack after 1.5x post-critical and sync baseDamage");
    }

    // Story-special 200000 defense stays at 1 while preserving downstream RNG stream.
    catalog->enemy(1).defense = 200'000;
    for(unsigned seed = 0; seed < 16; ++seed) {
        tt::CombatRandom expected(seed);
        auto samples = expected.attack();
        (void)samples.variation();
        const auto following = expected.enemyDecision(100);
        tt::AttackScratch attack;
        attack.hit = true;
        attack.power = 500;
        tt::CombatRandom random(seed);
        rules.damage(target, nullptr, random.attack(), attack);
        check(attack.damage == 1 && random.enemyDecision(100) == following,
              "High-defense physical damage did not clamp to 1 or perturbed RNG stream");
    }
}

void spellMagicDefenseAndTierContracts(const tt::Content& content) {
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    const tt::CombatRules rules(catalog);
    auto casterChar = rules.createCharacter(4, 270);
    casterChar.equipment = {};
    tt::CombatUnit allyCaster;
    allyCaster.ally = allyCaster.active = true;

    // Single boss with substantial magic defense (e.g. Lv.270 boss).
    tt::CombatUnit boss;
    boss.active = true;
    boss.enemyId = 1;
    boss.type = 0;
    catalog->enemy(1).magicDefense = 1500;

    const auto lowSingle = rules.spellAmounts(30, allyCaster, &casterChar, { boss }, {}).perTarget.front();
    const auto highSingle = rules.spellAmounts(32, allyCaster, &casterChar, { boss }, {}).perTarget.front();
    const auto highGroupSingle = rules.spellAmounts(35, allyCaster, &casterChar, { boss }, {}).perTarget.front();
    const auto summonSingle = rules.spellAmounts(67, allyCaster, &casterChar, { boss }, {}).perTarget.front();
    check(
        highSingle > highGroupSingle,
        "High single-target spell (90% + 15% pierce) did not beat same-element high group spell against a single boss");
    check(summonSingle > lowSingle * 2, "60 MP summon did not clearly outscale 4 MP low-tier spell in late game");

    // Defense weaken lowers mdef by 20%, guarding raises mdef by 20%.
    auto weakenedBoss = boss;
    weakenedBoss.defenseWeaken = 1;
    auto guardingBoss = boss;
    guardingBoss.guarding = true;
    const auto vsWeakened = rules.spellAmounts(32, allyCaster, &casterChar, { weakenedBoss }, {}).perTarget.front();
    const auto vsGuarding = rules.spellAmounts(32, allyCaster, &casterChar, { guardingBoss }, {}).perTarget.front();
    check(vsWeakened > highSingle && highSingle > vsGuarding,
          "defenseWeaken (-20%) or guarding (+20%) did not adjust effective magic defense");

    // Element weakness (+35%) and resistance (-30%) against fire spell 32.
    auto weakBoss = boss;
    weakBoss.type = 1; // ice (weak to fire)
    auto resistBoss = boss;
    resistBoss.type = 5; // fire (resists fire)
    const auto weakDmg = rules.spellAmounts(32, allyCaster, &casterChar, { weakBoss }, {}).perTarget.front();
    const auto resistDmg = rules.spellAmounts(32, allyCaster, &casterChar, { resistBoss }, {}).perTarget.front();
    check(weakDmg == tt::combat_arithmetic::boosted(highSingle, 35) &&
              resistDmg == tt::combat_arithmetic::reduced(highSingle, 30),
          "Elemental spell matchup did not apply +35% weakness / -30% resistance");

    // Enemy caster ignores stat_scale_percent and mdef_pierce_percent (always 100% int, 0% pierce).
    tt::CombatUnit enemyCaster;
    enemyCaster.active = true;
    enemyCaster.enemyId = 1;
    catalog->enemy(1).intelligence = 600;
    auto allyDefenderChar = rules.createCharacter(1, 50);
    allyDefenderChar.equipment = {};
    tt::CombatUnit allyDefender;
    allyDefender.ally = allyDefender.active = true;
    const auto enemyCast =
        rules.spellAmounts(32, enemyCaster, nullptr, { allyDefender }, { allyDefenderChar }).perTarget.front();
    const auto enemyBase = tt::checkedAdd(600, rules.skill(32).offensivePower);
    const auto expectedEnemyCast =
        tt::combat_arithmetic::hyperbolicDamage(enemyBase, enemyBase, rules.totalMagicDefense(allyDefenderChar));
    check(enemyCast == expectedEnemyCast, "Enemy spell did not ignore stat_scale_percent and mdef_pierce_percent");

    // Story-special 200,000 magic defense clamps early-game spell to 1.
    auto earlyCaster = rules.createCharacter(4, 15);
    earlyCaster.equipment = {};
    catalog->enemy(1).magicDefense = 200'000;
    check(rules.spellAmounts(32, allyCaster, &earlyCaster, { boss }, {}).perTarget.front() == 1,
          "Spell damage against 200000 magic defense did not clamp to 1");
}

void specialMoveScalingAndStorySpecialContracts(const tt::Content& content) {
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    const tt::CombatRules rules(catalog);
    tt::CombatUnit allyCaster;
    allyCaster.ally = allyCaster.active = true;

    // Lv.270 boss target matching Zhang Liao's weak defense (min(def, mdef) = 1448 -> 50% pierce = 724).
    tt::CombatUnit boss;
    boss.active = true;
    boss.enemyId = 1;
    boss.type = 0;
    catalog->enemy(1).defense = 2200;
    catalog->enemy(1).magicDefense = 1448;

    auto zhangFei = rules.createCharacter(3, 270);
    zhangFei.equipment = {};
    auto kongMing = rules.createCharacter(4, 270);
    kongMing.equipment = {};
    auto zhaoYun = rules.createCharacter(5, 270);
    zhaoYun.equipment = {};

    const auto zhangFeiSpecial = rules.spellAmounts(85, allyCaster, &zhangFei, { boss }, {}).perTarget.front();
    const auto zhaoYunSpecial = rules.spellAmounts(86, allyCaster, &zhaoYun, { boss }, {}).perTarget.front();
    const auto kongMingSpecial = rules.spellAmounts(79, allyCaster, &kongMing, { boss }, {}).perTarget.front();
    const auto kongMingSummon = rules.spellAmounts(67, allyCaster, &kongMing, { boss }, {}).perTarget.front();

    // Without equipment, all three scale cleanly from their primary stats (STR+HP, DEF+STR, INT)
    // and Kong Ming's 0 MP special remains strictly below his 60 MP Crimson Flame God.
    check(zhangFeiSpecial > 2500 && zhangFeiSpecial < 6000,
          "Zhang Fei Lv.270 special 85 did not scale cleanly from attack + max_hp");
    check(zhaoYunSpecial > 2000 && zhaoYunSpecial < 5000,
          "Zhao Yun Lv.270 special 86 did not scale cleanly from defense + attack");
    check(kongMingSpecial > 2500 && kongMingSpecial < kongMingSummon,
          "Kong Ming Lv.270 special 79 exceeded 60 MP summon 67 or failed to scale from intelligence");

    // Story-special (200,000 dual defense) stays at 1 for early-game special moves.
    auto earlyGuanYu = rules.createCharacter(2, 15);
    earlyGuanYu.equipment = {};
    catalog->enemy(1).defense = 200'000;
    catalog->enemy(1).magicDefense = 200'000;
    check(rules.spellAmounts(81, allyCaster, &earlyGuanYu, { boss }, {}).perTarget.front() == 1,
          "Special move against 200000 dual defense did not clamp to 1");

    // Extended NG+ recovery divisor bands up to Lv.270.
    check(!rules.definitions().recoveryLevels.empty() && rules.definitions().recoveryLevels.back() == 270 &&
              rules.definitions().recoveryDivisors.back() == 380,
          "Recovery level bands were not extended to level 270 -> divisor 380");
}

void enemyCommands(const tt::Content& content) {
    tt::CombatRules rules(content.combatCatalog());
    const auto hero = rules.createCharacter(1, 60);
    tt::CombatRandom openingRandom;
    const auto prepared = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, openingRandom);
    const unsigned enemy = prepared.units[4].enemyId;
    for(unsigned decision : { 0u, 1u, 2u, 3u }) {
        auto fixture = std::make_shared<tt::CombatCatalog>(rules.definitions());
        auto& definition = fixture->enemy(enemy);
        definition.level = 1;
        definition.skills = { 1 };
        definition.ai = { decision == 0 ? 100u : 0u, decision == 1 ? 100u : 0u, decision == 2 ? 100u : 0u,
                          decision == 3 ? 100u : 0u };
        const tt::CombatRules decisionRules(std::move(fixture));
        auto state = prepared;
        state.units[4].mp = 100;
        state.clock.markReady(4);
        tt::BattleActions actions;
        tt::CombatRandom decisionRandom;
        check(decisionRules.chooseEnemyAction(state, actions, decisionRandom) == 4 && state.clock.queued(4),
              "AI decision did not enqueue an action");
        if(decision == 0) check(std::holds_alternative<tt::BattleAttack>(actions[4]), "AI did not queue an attack");
        if(decision == 1)
            check(std::holds_alternative<tt::BattleWait>(actions[4]), "AI wait was reinterpreted as an attack");
        if(decision == 2) check(std::holds_alternative<tt::BattleEscape>(actions[4]), "AI did not queue escape");
        if(decision == 3) {
            const auto* cast = std::get_if<tt::BattleSkill>(&actions[4]);
            check(cast && cast->kind == tt::BattleSkillKind::Tactic && cast->id == 1 && !cast->target,
                  "AI skill payload did not carry the requested skill");
        }
    }
}
void enemyCastSelectionDoesNotRetry(const tt::Content& content) {
    const auto official = content.combatCatalog();
    const tt::CombatRules base(official);
    const std::vector<tt::BattleParticipant> party{ { base.createCharacter(1, 5000), 0, false } };
    tt::CombatRandom opening;
    const auto prepared = base.prepareBattle(512, tt::FormationBattle{ 0 }, party, opening);
    auto fixture = std::make_shared<tt::CombatCatalog>(*official);
    const tt::CombatRules rules(fixture);
    unsigned tested = 0;
    for(const auto& enemy : official->enemies) {
        if(!enemy.ai.cast || enemy.skills.size() < 2) continue;
        ++tested;
        std::map<unsigned, unsigned> seeds;
        const unsigned castFrom = enemy.ai.attack + enemy.ai.wait + enemy.ai.escape;
        for(unsigned seed = 0; seed <= UINT16_MAX && seeds.size() < enemy.skills.size(); ++seed) {
            tt::CombatRandom expected(seed);
            if(expected.enemyDecision(100) >= castFrom)
                seeds.emplace(expected.enemyDecision(unsigned(enemy.skills.size())), seed);
        }
        check(seeds.size() == enemy.skills.size(), "A production enemy skill could not be selected by its weights");
        for(unsigned scenario = 0; scenario < 3; ++scenario) {
            for(unsigned index = 0; index < enemy.skills.size(); ++index)
                fixture->skills.at(enemy.skills[index]).mpCost =
                    scenario == 0 || (scenario == 1 && index == 0) ? 0 : 20;
            for(const auto& [index, seed] : seeds) {
                auto state = prepared;
                state.units[4].enemyId = uint16_t(enemy.id);
                state.units[4].mp = 1;
                state.clock.markReady(4);
                tt::BattleActions actions;
                tt::CombatRandom random(seed), expected(seed);
                expected.enemyDecision(100);
                expected.enemyDecision(unsigned(enemy.skills.size()));
                const auto skill = enemy.skills.at(index);
                check(!rules.skillTargetPolicy(skill).candidates(state, 4).empty(),
                      "Enemy skill affordability fixture lacked an eligible target");
                check(rules.chooseEnemyAction(state, actions, random) == 4 &&
                          random.snapshot() == expected.snapshot() &&
                          random.enemyDecision(100) == expected.enemyDecision(100),
                      "Enemy cast or fallback changed the next random sample");
                if(scenario == 0 || (scenario == 1 && enemy.skills.front() == skill)) {
                    const auto* cast = std::get_if<tt::BattleSkill>(&actions[4]);
                    check(cast && cast->id == skill, "Enemy did not cast the originally selected skill");
                } else
                    check(std::holds_alternative<tt::BattleAttack>(actions[4]),
                          "An unaffordable cast was retried instead of falling back to attack");
            }
        }
    }
    check(tested == 57, "Production multi-skill enemy count changed");
}

void escapeUsesLivingMeanWithoutTruncation(const tt::Content& content) {
    constexpr auto maxLevel = std::numeric_limits<uint64_t>::max();
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    const tt::CombatRules rules(catalog);
    std::vector<tt::BattleParticipant> party;
    for(unsigned id = 1; id <= 4; ++id) {
        auto hero = rules.createCharacter(id, 60);
        hero.level = maxLevel - (id - 1);
        party.push_back({ hero, id - 1, false });
    }

    unsigned formations = 0, previouslyWrapped = 0;
    std::set<unsigned> wrappedKinds;
    for(const auto& formation : catalog->formations) {
        if(!rules.canEscape(formation.kind)) continue;
        ++formations;
        uint64_t total = 0;
        for(const auto& member : formation.members) total += rules.enemy(member.enemy).level;
        if(total >= 256) {
            ++previouslyWrapped;
            wrappedKinds.insert(formation.kind);
        }
        unsigned seed = 1;
        const auto choices = catalog->encounter(formation.kind).choiceCount;
        if(choices) {
            for(;; ++seed) {
                tt::CombatRandom opening(seed);
                if(opening.formationChoice(choices) == formation.choice) break;
                check(seed < 4096, "Could not select an escapable formation deterministically");
            }
        }
        tt::CombatRandom opening(seed);
        const auto setup = rules.prepareBattle(512, tt::FormationBattle{ uint16_t(formation.kind) }, party, opening);
        check(setup.choice == formation.choice &&
                  rules.meanLivingLevel(setup, false) == total / formation.members.size(),
              "Escapable formation mean changed before or after dividing");
        if(formation.kind == 65 && formation.choice == 6)
            check(total == 266 && rules.meanLivingLevel(setup, false) == 66, "Four-enemy regression mean must be 66");
    }
    check(formations == 296 && previouslyWrapped == 32 &&
              wrappedKinds == std::set<unsigned>{ 46, 60, 62, 63, 64, 65, 75 },
          "Escapable formation regression no longer covers the original wrap cases");

    for(auto& formation : catalog->formations)
        if(formation.kind == 0) formation.members = { { 1, 0, 0 }, { 2, 0, 0 }, { 3, 0, 0 }, { 4, 0, 0 } };
    for(unsigned total : { 255u, 256u, 257u, 511u, 512u }) {
        for(unsigned slot = 0; slot < 4; ++slot) catalog->enemy(slot + 1).level = total / 4 + (slot < total % 4);
        tt::CombatRandom opening;
        auto setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, party, opening);
        check(rules.meanLivingLevel(setup, false) == total / 4, "Enemy mean lost a high bit");
        check(rules.meanLivingLevel(setup, true) == maxLevel - 2, "Party mean overflowed before division");
        for(unsigned slot = 0; slot < 3; ++slot) {
            setup.units[slot].knockOut();
            setup.units[slot + 4].startLeaving();
        }
        check(rules.meanLivingLevel(setup, false) == rules.enemy(4).level &&
                  rules.meanLivingLevel(setup, true) == maxLevel - 3,
              "Departing and defeated combatants must not count toward either part of the mean");
        setup.units[7].depart();
        check(!rules.meanLivingLevel(setup, false), "Empty opposition should have no level mean");
    }

    catalog->enemy(1).ai = { 0, 0, 100, 0 };
    for(unsigned level : { 255u, 256u, 257u, 511u, 512u }) {
        party.front().character.level = level;
        tt::CombatRandom opening;
        auto setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, party, opening);
        for(unsigned slot = 1; slot < 4; ++slot) setup.units[slot].knockOut();
        for(unsigned slot = 4; slot < 8; ++slot) setup.clock.pause(slot);
        setup.clock.markReady(4);
        tt::BattleActions actions;
        tt::CombatRandom decision(77), sampled(77);
        sampled.enemyDecision(100);
        check(rules.chooseEnemyAction(setup, actions, decision) == 4 &&
                  std::holds_alternative<tt::BattleEscape>(actions[4]) && decision.snapshot() == sampled.snapshot(),
              "Enemy escape decision wrapped a surviving ally's level or consumed another sample");
    }
}

void emptyEnemySkillListUsesAttack(const tt::Content& content) {
    constexpr unsigned enemySlot = 5;
    const tt::CombatRules rules(content.combatCatalog());
    const auto hero = rules.createCharacter(1, 60);
    tt::CombatRandom opening;
    tt::BattlePrepared prepared;
    prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 21 }, { { hero, 0, false } }, opening);
    const auto enemy = prepared.setup.units[enemySlot].enemyId;
    const auto& definition = rules.enemy(enemy);
    check(enemy == 60 && definition.ai.attack == 75 && definition.ai.cast == 25 && definition.skills.empty() &&
              prepared.setup.units[enemySlot].mp == 0,
          "Enemy 60 no longer has the expected attack and cast weights with no skills");
    for(unsigned slot = 4; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(enemySlot);
    unsigned castRolls = 0;
    for(unsigned seed = 1; seed <= 1000; ++seed) {
        auto expected = tt::CombatRandom(seed);
        castRolls += expected.enemyDecision(100) >= definition.ai.attack;
        for(const unsigned mp : { 0u, 1u }) {
            auto state = prepared.setup;
            state.units[enemySlot].mp = mp;
            tt::BattleActions actions;
            auto random = tt::CombatRandom(seed);
            check(rules.chooseEnemyAction(state, actions, random) == enemySlot && state.clock.queued(enemySlot) &&
                      std::holds_alternative<tt::BattleAttack>(actions[enemySlot]),
                  "An enemy with an empty skill list did not fall back to an attack");
            check(random.snapshot() == expected.snapshot(), "Empty enemy skill list changed RNG consumption");
        }
    }
    check(castRolls > 0 && castRolls < 1000, "Enemy AI seed sweep missed an attack or cast roll");

    const tt::ResourceBundle resources(content);
    auto enemies = resources.json("enemies.json");
    enemies.at("enemies").at(enemy - 1)["mp"] = 1;
    const auto root =
        tt::test::sourceFixtureBundle(content.root, "test-output/rom11-empty-skill-catalog",
                                      { { "schema", 2 }, { "resources", { { "enemies.json", std::move(enemies) } } } });
    try {
        tt::Content invalid(root);
        const tt::CombatCatalog rejectedCatalog(invalid);
    } catch(const std::runtime_error& error) {
        check(std::string(error.what()).find("Enemy 60/skills: a positive cast weight with positive MP") !=
                  std::string::npos,
              "Compiled enemy catalog was rejected for an unrelated reason");
        return;
    }
    throw std::runtime_error("Compiled enemy catalog accepted cast weight with MP and an empty skill list");
}
void recoveryCarrySurvivesRepeatedHitsAndSave(const tt::Content& content) {
    const tt::ResourceBundle resources(content);
    const auto source = resources.json("combat_rules.json");
    const auto originalDivisor = source.at("recovery").at("level_bands").back().at("divisor").get<unsigned>();
    const auto fixture =
        tt::test::sourceFixtureBundle(content.root, "test-output/rom08-recovery-rules",
                                      { { "schema", 2 }, { "resources", { { "combat_rules.json", source } } } });
    const auto replaceDivisor = [&](unsigned divisor) {
        auto rules = source;
        rules.at("recovery").at("level_bands").back()["divisor"] = divisor;
        tt::test::updateSourceFixtureResources(
            fixture, { { "schema", 2 }, { "resources", { { "combat_rules.json", std::move(rules) } } } });
    };
    for(const auto divisor : { originalDivisor, 255u, 256u, 65535u }) {
        replaceDivisor(divisor);
        const tt::Content modified(fixture);
        const tt::CombatRules rules(modified.combatCatalog());
        auto hero = rules.createCharacter(1, 5000);
        tt::CombatRandom random{};
        tt::BattlePrepared prepared;
        prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, random);
        auto& unit = prepared.setup.units[0];
        const unsigned first = std::max(2u, divisor / 10) - 1;
        check(unit.hp > first + 2, "Recovery fixture hero cannot survive its damage sequence");
        unsigned damage = 0;
        auto hit = [&](unsigned amount) {
            damage += amount;
            check(!rules.settle(unit, &prepared.setup.party[0], amount, tt::CombatChange::DamageHp),
                  "Recovery test damage defeated hero");
            hero = prepared.setup.participantRecord(0);
            check(hero.recoveryQueue == damage * 10 / divisor && hero.recoveryCarry == damage * 10 % divisor,
                  "Recovery quotient or remainder diverged from accumulated damage");
        };
        hit(first);
        hit(1);
        if(divisor == 65535) check(hero.recoveryCarry > 255, "Recovery fixture missed the former byte limit");

        tt::PartyRoster party(rules);
        party.recruit(1);
        party.replaceRecord(1, hero);
        const auto saved = fixture.parent_path() / ("rom08-recovery-" + std::to_string(divisor) + ".json");
        party.saveFile(saved);
        tt::PartyRoster loaded(rules);
        loaded.loadFile(saved);
        const auto& restored = loaded.character(1);
        check(restored.recoveryCarry == hero.recoveryCarry && restored.recoveryQueue == hero.recoveryQueue,
              "Party save truncated the recovery accumulator");
        hero = restored;
        prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, random);
        check(unit.hp == restored.hp, "Battle after loading ignored the recovered party record");
        hit(1);
    }
    for(const auto invalid : { 0u, 65536u }) {
        replaceDivisor(invalid);
        bool rejected = false;
        try {
            const tt::Content modified(fixture);
            const tt::CombatCatalog rejectedCatalog(modified);
        } catch(const std::runtime_error& error) {
            const std::string message(error.what());
            rejected = message.find("combat_rules.json/recovery/level_bands/") != std::string::npos &&
                       message.find("/divisor:") != std::string::npos;
        }
        check(rejected, "Invalid recovery divisor was not rejected with its field path");
    }
}
void fieldAndBattleTacticHealing(const tt::Content& content, const tt::CombatRules& rules) {
    constexpr unsigned jinXian = 3, zhuFu = 4;
    const auto target = rules.createCharacter(1, 500);
    for(unsigned weapon : { 145u, 169u }) {
        auto caster = rules.createCharacter(8, 65);
        caster.tactics[0] = jinXian;
        caster.tactics[1] = zhuFu;
        tt::Inventory field(content);
        check(field.add(weapon) && field.changeEquipment(caster, tt::EquipmentSlot::Weapon, field.referenceAt(0)),
              "Could not equip Jiang Wei with the healing fixture weapon");
        check(caster.intelligence == 314 && rules.equipmentStats(caster).intelligence == (weapon == 169 ? 11 : 0),
              "Healing fixture intelligence or weapon contribution changed");
        for(unsigned skill : { jinXian, zhuFu }) {
            const bool group = skill == zhuFu;
            auto fieldCaster = caster;
            fieldCaster.hp = 1;
            auto liuBei = target;
            liuBei.hp = 1;
            auto zhangFei = rules.createCharacter(3, 500);
            zhangFei.hp = zhangFei.maxHp - 1;
            tt::CombatRandom seed;
            auto battle =
                rules.prepareBattle(512, tt::FormationBattle{ 0 },
                                    { { fieldCaster, 0, false }, { liuBei, 1, false }, { zhangFei, 2, false } }, seed);
            const auto action = rules.resolveSkill(
                battle, 0, skill, group ? std::vector<unsigned>{ 0, 1, 2 } : std::vector<unsigned>{ 1 }, seed);
            const unsigned expectedBattle = group ? (weapon == 169 ? 158 : 154) : (weapon == 169 ? 625 : 614);
            check(action.changes.size() == (group ? 3u : 1u), "Battle recovery did not select the correct targets");
            for(const auto& change : action.changes) {
                check(change.kind == tt::CombatChange::HealHp && change.amount == expectedBattle,
                      "Battle recovery used the wrong equipment contribution or group division");
                rules.settle(battle.units[change.target], &battle.party[change.target], change.amount, change.kind);
            }
            check(battle.units[1].hp == 1 + expectedBattle && (!group || battle.units[2].hp == zhangFei.maxHp),
                  "Battle recovery did not reach the correct HP or stop at the target ceiling");

            const auto recipients = group ? std::vector<tt::Character*>{ &fieldCaster, &liuBei, &zhangFei }
                                          : std::vector<tt::Character*>{ &liuBei };
            const auto startingMp = fieldCaster.mp;
            check(field.useTactic(fieldCaster, skill, recipients), "Field tactic recovery was rejected");
            check(liuBei.hp == (group ? 155u : 615u) && (!group || zhangFei.hp == zhangFei.maxHp) &&
                      fieldCaster.mp == startingMp - rules.skill(skill).mpCost,
                  "Field recovery used equipment or applied the wrong amount, ceiling or MP charge");
        }
    }
}

void independentItemRecovery(const tt::Content& content) {
    struct Recovery {
        unsigned item, hp, mp;
        bool fullHp, fullMp;
    };
    const std::array<Recovery, 5> cases{ { { 1, 100, 40, false, false },
                                           { 2, 40, 100, false, false },
                                           { 3, 0, 40, true, false },
                                           { 4, 100, 0, false, true },
                                           { 11, 0, 0, true, true } } };
    const tt::ResourceBundle resources(content);
    auto items = resources.json("items.json");
    for(const auto& probe : cases) {
        auto& rows = items.at("items");
        const auto found =
            std::find_if(rows.begin(), rows.end(), [&](const auto& row) { return row.at("id") == probe.item; });
        check(found != rows.end(), "Missing recovery fixture item");
        (*found)["use"] = { { "kind", "restore" },       { "hp", probe.hp },          { "mp", probe.mp },
                            { "full_hp", probe.fullHp }, { "full_mp", probe.fullMp }, { "all_targets", false },
                            { "battle", true } };
    }
    tt::Content isolated(
        tt::test::sourceFixtureBundle(content.root, "test-output/rom09-item-recovery",
                                      { { "schema", 2 }, { "resources", { { "items.json", std::move(items) } } } }));
    const tt::CombatRules rules(isolated.combatCatalog());
    for(const auto& probe : cases) {
        const auto* definition = rules.battleItem(probe.item);
        check(definition && definition->operation == tt::BattleItemOperation::HealBoth && definition->hp == probe.hp &&
                  definition->mp == probe.mp && definition->fullHp == probe.fullHp &&
                  definition->fullMp == probe.fullMp,
              "Battle item lost an independent resource or full-restore flag");
        for(unsigned id : { 1u, 4u }) {
            // Kongming's level-30 trait boosts both fixed battle restorations by 30%.
            const unsigned rate = id == 4 ? 130 : 100;
            auto hero = rules.createCharacter(id, 60);
            check(hero.maxHp > 200 && hero.maxMp > 200, "Recovery fixture needs room for both amounts");
            const bool nearCeiling = probe.item == 2 && id == 4;
            hero.hp = nearCeiling ? hero.maxHp - 20 : 1;
            hero.mp = nearCeiling ? hero.maxMp - 20 : 1;
            const auto expected = [](uint64_t current, uint64_t limit, unsigned amount, bool full, unsigned percent) {
                return full ? limit : std::min(limit, current + amount * percent / 100);
            };

            tt::Inventory field(isolated);
            auto fieldHero = hero;
            check(field.add(probe.item) && field.use(0, fieldHero) && field.quantity(probe.item) == 0,
                  "Field item did not consume exactly one unit");
            check(fieldHero.hp == expected(hero.hp, hero.maxHp, probe.hp, probe.fullHp, 100) &&
                      fieldHero.mp == expected(hero.mp, hero.maxMp, probe.mp, probe.fullMp, 100),
                  "Field item restored the wrong resources");

            tt::PartyRoster party(rules);
            party.recruit(id);
            party.replaceRecord(id, hero);
            tt::Inventory bag(isolated);
            check(bag.add(probe.item), "Could not supply battle recovery item");
            tt::BattlePrepared prepared;
            prepared.setup =
                rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
            for(unsigned slot = 4; slot < 8; ++slot) prepared.setup.clock.pause(slot);
            tt::BattleSession battle(isolated);
            battle.beginPrepared(party, prepared, &bag);
            const auto& runtime = battle.runtime();
            bool queued = false;
            for(unsigned frame = 0; frame < 4000 && !runtime.actionsCompleted; ++frame) {
                if(!queued && !runtime.readyAllies().empty()) queued = battle.commandItem(0, 0, bag.referenceAt(0));
                battle.step();
            }
            const auto& unit = runtime.state.units[0];
            check(queued && runtime.actionsCompleted == 1 && bag.quantity(probe.item) == 0,
                  "Dual recovery battle action did not complete or spend the item");
            check(unit.hp == expected(hero.hp, hero.maxHp, probe.hp, probe.fullHp, rate) &&
                      unit.mp == expected(hero.mp, hero.maxMp, probe.mp, probe.fullMp, rate),
                  "Battle item restored the wrong resources, trait amount or ceiling");
        }
    }
}

void independentEnemyEffectLimitsAndBands(const tt::Content& content) {
    constexpr unsigned drainHealth = 14, drainMana = 15, assassination = 20;
    constexpr unsigned caster = 0, target = 4;
    const auto original = content.combatCatalog();
    auto definitions = std::make_shared<tt::CombatCatalog>(*original);
    const tt::CombatRules rules(definitions);
    const auto* flag = rules.battleItem(23);
    check(flag && flag->operation == tt::BattleItemOperation::Skill && flag->skill == assassination,
          "Assassination item no longer invokes the expected ability");
    const auto prepare = [&](unsigned enemy, unsigned level, bool immune = false) {
        for(auto& formation : definitions->formations)
            if(formation.kind == 0) formation.members.front().enemy = enemy;
        auto hero = rules.createCharacter(1, level);
        if(immune) {
            tt::Inventory equipment(content);
            check(equipment.add(347) &&
                      equipment.changeEquipment(hero, tt::EquipmentSlot::Accessory1, equipment.referenceAt(0)),
                  "Could not equip the assassination immunity fixture");
        }
        tt::CombatRandom opening;
        return rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, opening);
    };
    const auto checkEffect = [&](tt::CombatSetup& setup, unsigned ability, bool item, unsigned actor, unsigned victim,
                                 unsigned chance, unsigned seed, bool equipmentImmune = false) {
        tt::CombatRandom random(seed), expected(seed);
        const bool landed = chance && expected.effectChancePercent() < chance;
        const auto event = rules.resolveSkill(setup, actor, ability, { victim }, random, item);
        check(random.snapshot() == expected.snapshot(), "Enemy effect changed random sample consumption");
        check(event.changes.empty() == !landed, "Enemy effect changed its expected chance or resource limit");
        if(landed && (ability == drainHealth || ability == drainMana)) {
            auto applied = setup;
            const bool health = ability == drainHealth;
            const auto before = health ? applied.units[victim].hp : applied.units[victim].mp;
            const auto expectedDrain = health ? before * 30 / 100 : std::min<uint64_t>(before * 30 / 100, 60);
            check(event.changes.size() == 2 && event.changes.front().target == actor &&
                      event.changes.back().target == victim && event.changes.back().amount == expectedDrain,
                  "The single-target drain did not route thirty percent (capped at 60 MP) to the intended victim");
            const auto& damage = event.changes.back();
            rules.settle(applied.units[victim], nullptr, damage.amount, damage.kind);
            check((health ? applied.units[victim].hp : applied.units[victim].mp) == before - damage.amount,
                  "The single-target drain did not settle its damage");
        }
        const auto misses = landed || equipmentImmune ? std::vector<unsigned>{} : std::vector<unsigned>{ victim };
        check(event.misses == misses, "Enemy effect did not preserve miss semantics");
    };
    unsigned hitSeed = 1;
    for(;; ++hitSeed) {
        tt::CombatRandom random(hitSeed);
        if(random.effectChancePercent() == 0) break;
        check(hitSeed < 4096, "No deterministic hit seed found");
    }
    for(const auto identity : { 10u, 28u, 140u }) {
        auto& enemy = definitions->enemy(identity);
        enemy.hp = enemy.maxMp = 1000;
        auto battle = prepare(identity, 99);
        for(unsigned amount : { 1000u, 999u, 998u }) {
            const bool allowed = amount < 1000;
            const auto drainChance = 50 + (9 - enemy.level / 10) * 5;
            const auto koChance =
                unsigned(std::clamp(15 + (int(enemy.effectBand) - int(enemy.level / 10)) * 5, 5, 100));
            check(battle.units[target].hp == amount && battle.units[target].mp == amount,
                  "Expected the wounded target to keep its authored resource ceilings");
            checkEffect(battle, drainHealth, false, caster, target, allowed ? drainChance : 0, hitSeed);
            // DrainMana no longer blocks on the 999 MP threshold; it caps each drain at 60 MP.
            checkEffect(battle, drainMana, false, caster, target, drainChance, hitSeed);
            {
                auto capState = battle;
                tt::CombatRandom capRandom(hitSeed);
                const auto capResult = rules.resolveSkill(capState, caster, drainMana, { target }, capRandom);
                check(capResult.misses.empty() && capResult.changes.size() == 2 && capResult.changes[0].amount == 60 &&
                          capResult.changes[1].amount == 60,
                      "DrainMana did not cap single-cast MP drain at 60");
            }
            checkEffect(battle, assassination, false, caster, target, allowed ? koChance : 0, hitSeed);
            checkEffect(battle, assassination, true, caster, target, allowed ? koChance : 0, hitSeed);
            rules.settle(battle.units[target], nullptr, 1, tt::CombatChange::DamageHp);
            rules.settle(battle.units[target], nullptr, 1, tt::CombatChange::DamageMp);
        }
    }
    auto& enemy = definitions->enemy(10);
    definitions->enemyEffectLimits = { 998, 999, 1000, std::nullopt };
    enemy.effectImmunities = { false, true, false, true };
    auto battle = prepare(10, 99);
    checkEffect(battle, drainHealth, false, caster, target, 0, hitSeed);
    checkEffect(battle, drainMana, false, caster, target, 0, hitSeed);
    checkEffect(battle, assassination, false, caster, target, 20, hitSeed);
    checkEffect(battle, assassination, true, caster, target, 0, hitSeed);
    enemy.effectImmunities.itemAssassination = false;
    checkEffect(battle, assassination, true, caster, target, 20, hitSeed);
    rules.settle(battle.units[target], nullptr, 1, tt::CombatChange::DamageHp);
    rules.settle(battle.units[target], nullptr, 1, tt::CombatChange::DamageMp);
    checkEffect(battle, drainHealth, false, caster, target, 0, hitSeed);
    checkEffect(battle, drainMana, false, caster, target, 0, hitSeed);
    enemy.effectImmunities = { true, false, true, false };
    rules.settle(battle.units[target], nullptr, 1, tt::CombatChange::DamageHp);
    checkEffect(battle, drainHealth, false, caster, target, 0, hitSeed);
    checkEffect(battle, drainMana, false, caster, target, 95, hitSeed);
    checkEffect(battle, assassination, false, caster, target, 0, hitSeed);
    checkEffect(battle, assassination, true, caster, target, 20, hitSeed);

    for(const unsigned band : { 1u, 14u }) {
        for(const unsigned level : { 89u, 90u, 99u, 100u, 270u }) {
            const auto targetBand = level == 89 ? 8 : 9;
            const auto chance = unsigned(std::clamp(15 + (int(band) - targetBand) * 5, 5, 100));
            for(const unsigned identity : { 10u, 140u }) {
                auto& opponent = definitions->enemy(identity);
                opponent.hp = 998;
                opponent.level = level;
                opponent.effectBand = band;
                opponent.effectImmunities = {};
                auto encounter = prepare(identity, 89);
                for(unsigned seed = 1; seed <= 100; ++seed) {
                    checkEffect(encounter, assassination, false, caster, target, chance, seed);
                    const unsigned casterChance = level == 89 ? 15 : 20;
                    checkEffect(encounter, assassination, false, target, caster, casterChance, seed);
                }
            }
        }
    }
    auto immuneAlly = prepare(10, 89, true);
    checkEffect(immuneAlly, assassination, false, target, caster, 0, hitSeed, true);
    checkEffect(immuneAlly, assassination, true, target, caster, 0, hitSeed, true);
}

void wideSkillCostsAndPoison(const tt::Content& original) {
    const tt::ResourceBundle resources(original);
    auto skills = resources.json("skills.json");
    auto& rows = skills.at("skills");
    const auto edited = [&](unsigned id) -> tt::Json& {
        const auto found = std::find_if(rows.begin(), rows.end(), [id](const auto& row) { return row.at("id") == id; });
        check(found != rows.end(), "Missing wide skill fixture");
        return *found;
    };
    edited(1)["mp_cost"] = 65536;
    edited(1)["power"] = 65536;
    edited(2)["mp_cost"] = 0;
    edited(2)["power"] = UINT32_MAX;
    auto rulesDocument = resources.json("combat_rules.json");
    rulesDocument["poison_damage"] = { { "minimum", UINT32_MAX }, { "maximum", UINT32_MAX } };
    const auto root = tt::test::sourceFixtureBundle(
        original.root, "test-output/cap05-wide-combat",
        { { "schema", 2 }, { "resources", { { "skills.json", skills }, { "combat_rules.json", rulesDocument } } } });
    const tt::Content content(root);
    tt::BattleSession battle(content);
    const auto& runtime = battle.runtime();
    const auto& rules = runtime.rules;
    tt::PartyRoster party(rules);
    party.recruit(1);
    auto hero = party.character(1);
    hero.hp = 1;
    hero.bonusHp = uint64_t(1) << 34;
    hero.maxHp += hero.bonusHp;
    hero.mp = hero.maxMp = 65537;
    hero.tactics.fill(0);
    hero.tactics[0] = 1;
    hero.tactics[1] = 2;
    party.replaceRecord(1, hero);
    tt::BattlePrepared prepared;
    prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
    for(unsigned slot = 4; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    prepared.setup.clock.markReady(0);
    battle.beginPrepared(party, prepared);
    for(unsigned id : { 1u, 2u }) {
        const auto before = runtime.state.units[0].hp;
        const auto power = rules
                               .spellAmounts(id, runtime.state.units[0], &runtime.state.party[0],
                                             { runtime.state.units[0] }, { runtime.state.party[0] })
                               .perTarget.front();
        bool queued = false;
        for(unsigned frame = 0; frame < 4000 && runtime.actionsCompleted < id; ++frame) {
            if(!queued && !runtime.readyAllies().empty())
                queued = battle.command({ 0, tt::BattleSkill{ tt::BattleSkillKind::Tactic, id, 0 } });
            battle.step();
        }
        check(queued && runtime.actionsCompleted == id && runtime.state.units[0].mp == 1 &&
                  runtime.state.units[0].hp == before + power,
              "Wide or zero-cost tactic lost its exact MP charge or healing amount");
    }
    tt::CombatRandom poison(17), sampled(17);
    sampled.enemyRecoveryIndex(1);
    const auto amount = poison.poisonDamage(rules.definitions().poisonDamage);
    check(amount == UINT32_MAX && poison.snapshot() == sampled.snapshot(),
          "Maximum poison amount or sample count was truncated");
    auto unit = runtime.state.units[0];
    auto character = runtime.state.party[0];
    const auto before = unit.hp;
    rules.settle(unit, &character, amount, tt::CombatChange::DamageHp);
    check(unit.hp == before - UINT32_MAX, "Maximum poison damage wrapped during HP settlement");
    tt::CombatAilment ailment;
    ailment.apply(tt::CombatStatus::Poison, 2, 65536);
    check(ailment.icon() == 65536, "A valid wide status image identity was truncated");
}

void poisonUsesDistinctReadinessAndActionTicks(const tt::Content& content) {
    const tt::CombatRules rules(content.combatCatalog());
    tt::PartyRoster party(rules);
    party.recruit(1);
    const auto hero = rules.createCharacter(1, 70);
    party.replaceRecord(1, hero);
    tt::BattlePrepared prepared;
    prepared.random = tt::CombatRandom(1);
    prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, prepared.random);
    constexpr auto poison = tt::CombatStatus::Poison;
    constexpr std::array<unsigned, 2> slots{ 0, 4 };
    const auto icon = rules.definitions().statusFrames.at(unsigned(poison));
    for(const auto slot : slots) prepared.setup.units[slot].ailment.apply(poison, 5, icon);
    prepared.setup.units[4].hp = prepared.setup.units[4].maxHp = 500;
    for(unsigned slot = 5; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    // Shorten the fixture without changing the readiness or action timing rules.
    for(const auto slot : slots) prepared.setup.clock.rates[slot] = tt::CombatClock::pointScale;

    tt::BattleSession battle(content);
    battle.beginPrepared(party, prepared);
    const auto& runtime = battle.runtime();
    std::array<unsigned, 2> damageTicks{}, readyTicks{}, finalTicks{};
    for(unsigned frame = 0; frame < 2000; ++frame) {
        if(!runtime.readyAllies().empty())
            check(battle.command({ 0, tt::BattleGuard{} }), "Poison fixture guard failed");
        const auto actions = runtime.actionsCompleted;
        std::array<unsigned, 2> before{};
        std::array<uint64_t, 2> hp{};
        std::array<bool, 2> ready{};
        for(unsigned i = 0; i < slots.size(); ++i) {
            before[i] = runtime.state.units[slots[i]].ailment.turns();
            hp[i] = runtime.state.units[slots[i]].hp;
            ready[i] = runtime.state.clock.ready(slots[i]);
        }
        battle.step();
        for(unsigned i = 0; i < slots.size(); ++i) {
            const auto& unit = runtime.state.units[slots[i]];
            const unsigned after = unit.ailment.turns();
            if(before[i] == after) continue;
            check(after + 1 == before[i], "Poison count advanced more than once at a timing point");
            const bool atReadiness = !ready[i] && runtime.state.clock.ready(slots[i]);
            if(atReadiness) {
                check(i == 1 && unit.hp == hp[i], "Poison readiness should consume only an enemy count");
                ++readyTicks[i];
            } else {
                check(runtime.actionsCompleted == actions + 1, "Poison action tick occurred outside action completion");
                if(after) {
                    check(unit.hp < hp[i], "A nonfinal poison action tick should damage its target");
                    ++damageTicks[i];
                } else
                    check(unit.hp == hp[i], "The final poison count should clear without damage");
            }
            if(!after) {
                check(!unit.ailment.present() && unit.ailment.icon() == 0, "Expired poison retained its icon");
                ++finalTicks[i];
            }
        }
        if(finalTicks == std::array<unsigned, 2>{ 1, 1 }) break;
    }
    check(damageTicks == std::array<unsigned, 2>{ 4, 2 } && readyTicks == std::array<unsigned, 2>{ 0, 3 } &&
              finalTicks == std::array<unsigned, 2>{ 1, 1 },
          "Five poison counts changed the authored player or enemy duration");

    auto boundary = prepared.setup;
    auto& ally = boundary.units[0];
    rules.resolveSkill(boundary, 0, 7, { 0 }, prepared.random);
    check(!ally.ailment.advance(tt::AilmentTiming::ActionFinished, true) && ally.ailment.turns() == 0,
          "Cured poison was advanced again");
    auto& enemy = boundary.units[4];
    tt::BattleActions queued;
    boundary.clock.meters[4] = tt::CombatClock::fullMeter;
    boundary.clock.step(boundary.units, queued);
    check(enemy.ailment.turns() == 4 && boundary.clock.select(4, tt::BattleAttack{}, queued),
          "Poisoned enemy did not reach its initial readiness tick");
    boundary.clock.interrupt(4);
    check(!boundary.clock.queued(4) && enemy.ailment.turns() == 4,
          "Interrupted action incorrectly advanced the poison timer");
    check(rules.settle(enemy, nullptr, enemy.hp, tt::CombatChange::DamageHp) && enemy.down() &&
              !enemy.ailment.advance(tt::AilmentTiming::ActionFinished, false),
          "Defeated combatant retained poison or consumed another tick");
}
void hardModeUsesEnemyData(const tt::CombatRules& rules) {
    const auto hero = rules.createCharacter(1, 1);
    const std::vector<tt::BattleParticipant> participants{ { hero, 0, false } };
    tt::CombatRandom easyRandom, hardRandom;
    const auto easy =
        rules.prepareBattle(512, tt::FormationBattle{ 74 }, participants, easyRandom, tt::BattleDifficulty::Easy);
    const auto hard =
        rules.prepareBattle(512, tt::FormationBattle{ 74 }, participants, hardRandom, tt::BattleDifficulty::Hard);
    check(easy.units[4].enemyId == 138 && hard.units[4].enemyId == 138, "Final boss identity changed");
    check(easy.units[4].hp == rules.enemy(138).hp && hard.units[4].hp == rules.enemy(138).hp * 2,
          "Hard mode did not use the authored boss HP percentage");
    for(unsigned kind = 76; kind < 80; ++kind) {
        tt::CombatRandom normalRandom, difficultRandom;
        const auto normal = rules.prepareBattle(512, tt::FormationBattle{ uint16_t(kind) }, participants, normalRandom,
                                                tt::BattleDifficulty::Easy);
        const auto difficult = rules.prepareBattle(512, tt::FormationBattle{ uint16_t(kind) }, participants,
                                                   difficultRandom, tt::BattleDifficulty::Hard);
        const unsigned enemy = kind + 63;
        check(normal.units[4].enemyId == enemy && difficult.units[4].enemyId == enemy,
              "Taodong encounter identity changed");
        check(normal.units[4].hp == rules.enemy(enemy).hp && difficult.units[4].hp == rules.enemy(enemy).hp,
              "Taodong boss should keep its authored HP in hard mode");
    }
    check(rules.enemy(77).hardHpPercent == 200 && rules.enemy(139).hardHpPercent == 100,
          "Hard-mode HP percentages were not decoded from enemy data");
}
void combatLevelBandsKeepTheirOwnBoundaries(const tt::Content& content) {
    const auto rules = content.combatCatalog();
    constexpr std::array<unsigned, 7> levels{ 89, 90, 99, 100, 101, 270, 271 };
    constexpr std::array<unsigned, 7> accuracy{ 90, 90, 100, 100, 100, 100, 100 };
    constexpr std::array<unsigned, 7> recovery{ 90, 90, 100, 100, 150, 270, 270 };
    constexpr std::array<unsigned, 7> reset{ 90, 90, 99, 270, 270, 270, 270 };
    for(size_t i = 0; i < levels.size(); ++i) {
        const auto level = levels[i];
        check(rules->accuracy.levels.at(tt::levelBandIndex(rules->accuracy.levels, level)) == accuracy[i] &&
                  rules->recoveryLevels.at(tt::levelBandIndex(rules->recoveryLevels, level)) == recovery[i] &&
                  rules->enemyRecoveryLevels.at(tt::levelBandIndex(rules->enemyRecoveryLevels, level)) == reset[i],
              "Combat level lookup crossed a domain boundary or failed beyond its final row");
    }
    check(tt::levelBandIndex({ 90, 270, 1000 }, 271) == 2 && tt::levelBandIndex({ 90, 270, 1000 }, UINT64_MAX) == 2,
          "An authored level band above 270 did not replace the old terminal range");
}

void playthroughCatalogs(const tt::Content& content) {
    const auto base = content.combatCatalog(1);
    const auto second = content.combatCatalog(2);
    const auto fifth = content.combatCatalog(5);
    check(content.combatCatalog() == base, "Default combat catalog is not playthrough 1");
    check(second != base && fifth != second && second == content.combatCatalog(2),
          "Playthrough catalogs were not cached separately");
    const auto& early = second->enemy(1);
    const auto expectedEarly = base->resolveEnemyStats(1, early.targetLevels[0], 2);
    check(early.hp == expectedEarly.maxHp && early.attack == expectedEarly.attack &&
              early.defense == expectedEarly.defense && early.magicDefense == expectedEarly.magicDefense &&
              early.intelligence == expectedEarly.intelligence && early.speed == expectedEarly.speed,
          "Playthrough 2 enemy stats do not match the growth curve");
    const auto& late = fifth->enemy(1);
    const auto expectedLate = base->resolveEnemyStats(1, late.targetLevels[3], 5);
    check(late.hp == expectedLate.maxHp && late.attack == expectedLate.attack && late.defense == expectedLate.defense &&
              late.magicDefense == expectedLate.magicDefense && late.intelligence == expectedLate.intelligence &&
              late.speed == expectedLate.speed && late.hp > early.hp && late.attack > early.attack,
          "Playthrough 5 enemy stats do not match the growth curve");
    const auto expectedBase = base->resolveEnemyStats(1, base->enemy(1).level, 1);
    check(base->enemy(1).hp == expectedBase.maxHp && base->enemy(1).attack == expectedBase.attack &&
              base->enemy(1).speed == expectedBase.speed,
          "Playthrough 1 changed the base enemy table");
    check(base->enemy(1).actionResetLevel() == 2 && second->enemy(1).actionResetLevel() == 70 &&
              fifth->enemy(1).actionResetLevel() == 220,
          "Enemy ATB reset did not follow the playthrough target level");
    check(second->enemyRecoveryLevels.back() == 270 && second->recoveryRows.back().front() == 32 &&
              second->recoveryRows.back().back() == 32,
          "Enemy ATB reset table does not cover NG+ target levels");
    const auto& taodongTwo = second->enemy(139);
    const auto expectedTaodongTwo = base->resolveEnemyStats(139, taodongTwo.targetLevels[0], 2);
    check(taodongTwo.hp == expectedTaodongTwo.maxHp && taodongTwo.attack == expectedTaodongTwo.attack &&
              taodongTwo.defense == expectedTaodongTwo.defense &&
              taodongTwo.intelligence == expectedTaodongTwo.intelligence &&
              taodongTwo.speed == expectedTaodongTwo.speed,
          "Taodong boss did not use the playthrough 2 growth curve");
    const auto expectedTaodongFive = base->resolveEnemyStats(139, fifth->enemy(139).targetLevels[3], 5);
    check(fifth->enemy(139).hp == expectedTaodongFive.maxHp && fifth->enemy(139).speed == expectedTaodongFive.speed,
          "Taodong boss did not use the playthrough 5 growth curve");
    check(second->enemy(28).hp == 2000000000 && second->enemy(28).attack == 200000 &&
              second->enemy(28).defense == 200000 && second->enemy(28).speed == 631 &&
              second->enemy(129).hp == 2000000000 && second->enemy(129).speed == 437 &&
              fifth->enemy(28).hp == 2000000000 && second->enemy(28).role == tt::rules::EnemyRole::StorySpecial &&
              second->enemy(28).traits.empty(),
          "Story special enemy did not use its playthrough stats without changing its role or traits");
    tt::CombatUnit enemy;
    enemy.enemyId = 1;
    check(tt::CombatRules(second).atbRate(nullptr, enemy) == 6095,
          "Playthrough 2 speed did not produce the expected ATB rate");
    check(tt::CombatRules(fifth).atbRate(nullptr, enemy) == 9796,
          "Playthrough 5 speed did not produce the expected ATB rate");

    const auto baseRules = tt::CombatRules(base);
    tt::PartyRoster party(baseRules);
    party.recruit(1);
    party.replaceRecord(1, baseRules.createCharacter(1, 1));
    tt::BattleRequest request{ 512, tt::FormationBattle{ 0 }, {} };
    request.playthrough = 2;
    tt::BattleSession battle(content);
    battle.begin(request, party, {});
    const auto& runtime = battle.runtime();
    check(runtime.state.clock.enemyCount > 0, "Playthrough battle has no enemies");
    for(unsigned slot = 4; slot < 4u + runtime.state.clock.enemyCount; ++slot) {
        const auto id = runtime.state.units[slot].enemyId;
        check(runtime.state.units[slot].hp == second->enemy(id).hp,
              "BattleSession did not prepare from the selected playthrough catalog");
    }
    check(runtime.state.clock.rates[4] == tt::CombatRules(second).atbRate(nullptr, runtime.state.units[4]),
          "BattleSession ATB rate did not use the selected playthrough speed");

    const std::vector<tt::BattleParticipant> participants{ { baseRules.createCharacter(1, 1), 0, false } };
    tt::CombatRandom trioRandom, pairRandom, hardRandom;
    const auto trio = tt::CombatRules(second).prepareBattle(0, tt::FormationBattle{ 3 }, participants, trioRandom);
    check(trio.clock.enemyCount == 3 && trio.units[4].hp == second->enemy(28).hp && trio.units[5].enemyId == 29 &&
              trio.units[6].enemyId == 30,
          "Story special trio did not use its playthrough stats");
    const auto pair = tt::CombatRules(second).prepareBattle(0, tt::FormationBattle{ 67 }, participants, pairRandom);
    check(pair.clock.enemyCount == 2 && pair.units[4].enemyId == 129 && pair.units[5].enemyId == 130 &&
              pair.units[4].hp == second->enemy(129).hp,
          "Story special pair did not use its playthrough stats");
    tt::BattlePrepared specialPrepared;
    specialPrepared.playthrough = 2;
    specialPrepared.setup = trio;
    tt::BattleSession specialBattle(content);
    specialBattle.beginPrepared(party, specialPrepared);
    check(specialBattle.runtime().phase == tt::BattlePhase::Opening &&
              specialBattle.runtime().state.clock.enemyCount == 3,
          "Story special trio could not start a playthrough battle");
    specialBattle.reset();
    specialPrepared.setup = pair;
    specialBattle.beginPrepared(party, specialPrepared);
    check(specialBattle.runtime().phase == tt::BattlePhase::Opening &&
              specialBattle.runtime().state.clock.enemyCount == 2,
          "Story special pair could not start a playthrough battle");
    const auto hard = tt::CombatRules(second).prepareBattle(512, tt::FormationBattle{ 74 }, participants, hardRandom,
                                                            tt::BattleDifficulty::Hard);
    check(hard.units[4].enemyId == 138 && hard.units[4].hp == second->enemy(138).hp * 2,
          "Hard-mode boss HP did not stack on the playthrough HP");

    tt::BattlePrepared prepared;
    prepared.playthrough = 2;
    prepared.setup =
        tt::CombatRules(second).prepareBattle(512, tt::FormationBattle{ 0 }, participants, prepared.random);
    tt::BattleSession preparedBattle(content);
    preparedBattle.beginPrepared(party, prepared);
    check(preparedBattle.runtime().rules.definitions().enemy(1).hp == second->enemy(1).hp,
          "Prepared battle validation did not use the selected playthrough catalog");
}
void playthroughRewards(const tt::Content& content) {
    const auto base = content.combatCatalog(1);
    const auto second = content.combatCatalog(2);
    check(base->enemy(1).xpReward == 35 && base->enemy(1).goldReward == 100, "Playthrough 1 rewards changed");
    check(second->enemy(1).xpReward == 5800 && second->enemy(2).xpReward == 5000 && second->enemy(3).xpReward == 3500 &&
              second->enemy(1).goldReward == 100,
          "Opening enemies must have independent rewards");
    check(second->enemy(28).targetLevel == 120 && second->enemy(28).xpReward == 0 &&
              second->enemy(28).goldReward == 0 && second->enemy(28).role == tt::rules::EnemyRole::StorySpecial,
          "Story special rewards or category changed with the playthrough table");

    const auto verify = [&](uint16_t kind, unsigned choice, uint64_t xp, uint64_t gold, bool casualty = false,
                            bool escape = false, const tt::Content* experienceFixture = nullptr) {
        const auto& battleContent = experienceFixture ? *experienceFixture : content;
        const unsigned cycle = experienceFixture ? 1 : 2;
        const tt::CombatRules battleRules(battleContent.combatCatalog(cycle));
        tt::PartyRoster party(battleRules);
        std::vector<tt::BattleParticipant> participants;
        for(unsigned id = 1; id <= 9; ++id) {
            party.recruit(id);
            auto hero = battleRules.createCharacter(id, 5000);
            if(casualty && id == 4) hero.hp = 0;
            party.replaceRecord(id, hero);
            if(id <= 4) participants.push_back({ hero, id - 1, false });
        }
        // recruit(1..9) puts 1..8 into formation[0..7] and 9 into barracks.
        const auto before = party.snapshot();
        tt::BattlePrepared prepared;
        prepared.playthrough = cycle;
        auto& setup = prepared.setup;
        for(unsigned seed = 0; seed < 256; ++seed) {
            prepared.random = tt::CombatRandom{ uint16_t(seed) };
            setup = battleRules.prepareBattle(0, tt::FormationBattle{ kind }, participants, prepared.random);
            if(setup.choice == choice) break;
        }
        check(setup.choice == choice, "Could not prepare reward fixture");
        if(kind == 76) check(setup.x[4] == -4 && setup.y[4] == 8, "Taodong boss negative anchor was not preserved");
        if(casualty) {
            setup.units[3].knockOut();
            setup.clock.remove(3);
        }
        if(escape) {
            setup.units[4].depart();
            setup.clock.remove(4);
        }
        tt::BattleSession battle(battleContent);
        battle.beginPrepared(party, prepared);
        const auto& runtime = battle.runtime();
        for(unsigned frame = 0; frame < 30000 && runtime.phase != tt::BattlePhase::Finished; ++frame) {
            for(auto actor : runtime.readyAllies()) {
                if(const auto target = runtime.preferredTarget(actor, {}))
                    battle.command({ actor, tt::BattleAttack{ *target } });
            }
            battle.step(frame % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        }
        check(runtime.phase == tt::BattlePhase::Finished && runtime.outcome == tt::BattlePhase::Victory,
              "Fixed reward fixture did not win");
        check(runtime.xpReward == xp && runtime.goldReward == gold, "Rewards must sum only defeated enemies");
        check(battle.settle(party) == gold, "Battle settlement lost gold");
        const unsigned survivors = casualty ? 3 : 4;
        const auto activeShare = xp / survivors;
        const auto reserveShare = (xp / 4) * 80 / 100;
        for(unsigned id = 1; id <= 9; ++id) {
            const auto share = id <= survivors ? activeShare : (id >= 5 && id <= 8 ? reserveShare : 0);
            check(party.character(id).xp == before.records.at(id).xp + share,
                  "Active survivors get 100%, party reserves get 80% of deployed-count base, barracks get 0%");
        }
    };
    verify(0, 0, 2 * 5800, 200);
    verify(0, 0, 2 * 5800, 200, true);
    verify(0, 0, 5800, 100, false, true);
    verify(0, 1, 5800 + 2 * 5000, 240);
    verify(4, 5, 2 * 7000 + 2 * 7200, 1000);
    verify(76, 0, 40000, 300);
    {
        // Temporary story-formation style battle: deploy only {5, 6} out of party {1..8} + barracks {9}.
        const tt::CombatRules storyRules(content.combatCatalog());
        tt::PartyRoster party(storyRules);
        for(unsigned id = 1; id <= 9; ++id) {
            party.recruit(id);
            party.replaceRecord(id, storyRules.createCharacter(id, 5000));
        }
        // recruit(1..9) puts 1..8 into formation[0..7] and 9 into barracks.
        const auto before = party.snapshot();
        tt::BattleRequest request{ 0, tt::FormationBattle{ 0 }, std::array<tt::CharacterId, 4>{ 5, 6, 0, 0 } };
        tt::BattleSession battle(content);
        battle.begin(request, party, tt::CombatRandom{ 0 });
        const auto& runtime = battle.runtime();
        for(unsigned frame = 0; frame < 30000 && runtime.phase != tt::BattlePhase::Finished; ++frame) {
            for(auto actor : runtime.readyAllies()) {
                if(const auto target = runtime.preferredTarget(actor, {}))
                    battle.command({ actor, tt::BattleAttack{ *target } });
            }
            battle.step(frame % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        }
        check(runtime.phase == tt::BattlePhase::Finished && runtime.outcome == tt::BattlePhase::Victory,
              "Story-formation reserve fixture did not win");
        const uint64_t xp = runtime.xpReward;
        battle.settle(party);
        const uint64_t activeShare = xp / 2;
        const uint64_t reserveShare = (xp / 2) * 80 / 100;
        for(unsigned id = 1; id <= 9; ++id) {
            const uint64_t expected = (id == 5 || id == 6) ? activeShare : (id <= 8 ? reserveShare : 0);
            check(party.character(id).xp == before.records.at(id).xp + expected,
                  "Temporary formation battle must grant reserve exp to all non-deployed party members without "
                  "duplicates");
        }
    }
    auto enemies = tt::ResourceBundle(content).json("enemies.json");
    for(auto& enemy : enemies.at("enemies")) {
        const auto id = enemy.at("id").get<unsigned>();
        enemy["xp_reward"] = id == 1 ? 65535u : id == 2 ? 65536u : UINT32_MAX;
        enemy["gold_reward"] = 0;
    }
    const auto root =
        tt::test::sourceFixtureBundle(content.root, "test-output/cap01-four-enemy-experience",
                                      { { "schema", 2 }, { "resources", { { "enemies.json", enemies } } } });
    const tt::Content experienceFixture(root);
    const auto wide = experienceFixture.combatCatalog();
    check(wide->enemy(1).xpReward == 65535 && wide->enemy(2).xpReward == 65536 && wide->enemy(3).xpReward == UINT32_MAX,
          "An individual enemy experience award was narrowed");
    uint64_t sum = 0;
    for(const auto& member : wide->formation(4, 5).members) sum += wide->enemy(member.enemy).xpReward;
    check(sum > UINT32_MAX && wide->formation(4, 5).members.size() == 4, "Experience fixture did not cross 32 bits");
    verify(4, 5, sum, 0, true, false, &experienceFixture);
}
class ControlledPlayback : public tt::BattlePresentationDriver {
public:
    bool contact = false, complete = true;
    tt::BattleMotionProgress advanceMotion(tt::BattleMotion, const tt::CombatSetup&, unsigned) override {
        return tt::BattleMotionProgress::Complete;
    }
    tt::BattleFeedback feedback(tt::BattleCue cue, const tt::CombatSetup&, unsigned) const override {
        const bool reached = cue == tt::BattleCue::AttackContact     ? contact
                             : cue == tt::BattleCue::EffectsComplete ? complete
                                                                     : true;
        return reached ? tt::BattleFeedback::Reached : tt::BattleFeedback::Pending;
    }
};
void presentationFeedback(const tt::Content& content, const tt::CombatRules& rules, bool targetFalls = false) {
    tt::PartyRoster party(rules);
    party.recruit(1);
    party.replaceRecord(1, rules.createCharacter(1, 60));
    ControlledPlayback playback;
    tt::BattleSession battle(content, &playback);
    tt::BattlePrepared prepared;
    prepared.setup =
        rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { party.character(1), 0, false } }, prepared.random);
    for(unsigned enemy = 4; enemy < 8; ++enemy) prepared.setup.clock.pause(enemy);
    if(targetFalls) {
        prepared.setup.units[4].knockOut();
        prepared.setup.clock.remove(4);
    }
    battle.beginPrepared(party, prepared);
    const auto& runtime = battle.runtime();
    while(runtime.phase == tt::BattlePhase::Opening) battle.step();
    for(unsigned frame = 0; frame < 2000 && runtime.readyAllies().empty(); ++frame) battle.step();
    const auto target = runtime.preferredTarget(0, {});
    check(target && battle.command({ 0, tt::BattleAttack{ target } }), "Could not queue feedback fixture attack");
    for(unsigned frame = 0; frame < 80 && runtime.actionStage() != tt::BattleActionStage::SwingHit; ++frame)
        battle.step();
    check(runtime.actionStage() == tt::BattleActionStage::SwingHit, "Controlled playback did not reach contact");
    const unsigned hp = runtime.state.units[*target].hp;
    const auto formal = party.encode();
    for(unsigned frame = 0; frame < 3; ++frame) battle.step();
    check(runtime.state.units[*target].hp == hp && runtime.actionsCompleted == 0,
          "Attack resolved before contact feedback");
    const auto elapsed = runtime.elapsed;
    const auto random = runtime.random;
    const auto pixels = runtime.render();
    check(runtime.render() == pixels && runtime.elapsed == elapsed && runtime.random.snapshot() == random.snapshot() &&
              runtime.state.units[*target].hp == hp && party.encode() == formal,
          "Rendering advanced the controlled battle");
    auto impact = target;
    if(targetFalls) check(impact && impact != 4, "Knockout fixture had no eligible replacement");
    const auto impactHp = runtime.state.units[*impact].hp;
    playback.contact = true;
    playback.complete = false;
    battle.step();
    check(runtime.menuMemory[0].targetSlot == impact && runtime.state.units[*impact].hp < impactHp,
          "Contact feedback did not apply attack damage to the valid target");
    for(unsigned frame = 0; frame < 12; ++frame) battle.step();
    check(runtime.actionStage() == tt::BattleActionStage::Effects && runtime.actionsCompleted == 0,
          "Attack completed before effects feedback");
    playback.complete = true;
    battle.step();
    check(runtime.actionsCompleted == 1 && party.encode() == formal,
          "Completion feedback did not finish exactly one attack");
}
void jiangWeiAttackTiming(const tt::Content& content, const tt::CombatRules& rules, bool confused) {
    constexpr tt::CharacterId jiangWei = 8;
    constexpr auto confusion = tt::CombatStatus::Confusion;
    tt::PartyRoster party(rules);
    party.recruit(jiangWei);
    party.replaceRecord(jiangWei, rules.createCharacter(jiangWei, 50));
    const auto& fighter = party.character(jiangWei);

    // Pause enemies to isolate the attack. When confused, Jiang Wei is the
    // sole eligible ally and the normal timer selects his self-attack.
    tt::BattlePrepared prepared;
    prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { fighter, 0, false } }, prepared.random);
    if(confused)
        prepared.setup.units[0].ailment.apply(confusion, 3, rules.definitions().statusFrames.at(unsigned(confusion)));
    for(unsigned slot = 4; slot < 8; ++slot) prepared.setup.clock.pause(slot);
    tt::BattleSession battle(content);
    battle.beginPrepared(party, prepared);
    const auto& runtime = battle.runtime();
    const unsigned target = confused ? 0 : 4;
    const auto hpBeforeHit = runtime.state.units[target].hp;
    for(unsigned frame = 0; frame < 2000 && runtime.actionStage() != tt::BattleActionStage::SwingSound; ++frame) {
        if(!confused && !runtime.readyAllies().empty())
            check(battle.command({ 0, tt::BattleAttack{ target } }), "Could not queue Jiang Wei's normal attack");
        battle.step();
    }
    check(runtime.actionStage() == tt::BattleActionStage::SwingSound, "Jiang Wei did not start his attack animation");
    constexpr unsigned attackHitTicks = 37;
    for(unsigned tick = 1; tick < attackHitTicks; ++tick) {
        battle.step();
        check(runtime.state.units[target].hp == hpBeforeHit, "Jiang Wei hit before rising_cut contact");
    }
    battle.step();
    const auto hpAfterHit = runtime.state.units[target].hp;
    check(hpAfterHit < hpBeforeHit && runtime.actionStage() == tt::BattleActionStage::SwingEnd,
          "Jiang Wei did not hit on rising_cut and enter SwingEnd");
    if(confused) check(hpAfterHit > 0, "Jiang Wei's self-hit fixture was lethal");
    for(unsigned frame = 0; frame < 300 && runtime.actionsCompleted == 0; ++frame) battle.step();
    check(runtime.actionsCompleted == 1 && runtime.actionStage() == tt::BattleActionStage::Idle,
          "Jiang Wei's attack did not complete");
    check(runtime.state.units[target].hp == hpAfterHit, "Jiang Wei's attack dealt damage twice");
}
void criticalAttackNotice(const tt::Content& content, bool enemy, const tt::fs::path& screenshots) {
    auto catalog = std::make_shared<tt::CombatCatalog>(*content.combatCatalog());
    tt::BattleRuntime battle(content);
    battle.rules = tt::CombatRules(catalog);
    tt::PartyRoster party(battle.rules);
    // A level-99 party and deterministic accuracy isolate the presentation path.
    party.recruit(1);
    auto fighter = battle.rules.createCharacter(1, 99);
    fighter.hp = std::min<uint64_t>(fighter.hp, 999);
    fighter.mp = std::min<uint64_t>(fighter.mp, 999);
    party.replaceRecord(1, fighter);
    const auto& hero = party.character(1);
    auto& weapon = catalog->equipment.at(hero.equipment[0]);
    weapon.hitRate = weapon.criticalRate = 100;
    std::fill(catalog->accuracy.partyLevelHitRates.begin(), catalog->accuracy.partyLevelHitRates.end(), 100u);
    std::fill(catalog->accuracy.enemyLevelHitRates.begin(), catalog->accuracy.enemyLevelHitRates.end(), 100u);
    tt::CombatRandom openingRandom;
    auto setup = battle.rules.prepareBattle(512, tt::FormationBattle{ 0 }, { { hero, 0, false } }, openingRandom);
    auto& opponent = catalog->enemy(setup.units[4].enemyId);
    opponent.hitRate = opponent.criticalRate = 100;
    opponent.ai = { 100, 0, 0, 0 };
    const unsigned actor = enemy ? 4 : 0, target = enemy ? 0 : 4;
    for(unsigned slot = 0; slot < setup.units.size(); ++slot)
        if(slot != actor) setup.clock.pause(slot);
    battle.beginPrepared(std::move(setup), {});
    while(battle.phase == tt::BattlePhase::Opening) battle.step();
    std::ofstream recording;
    std::optional<tt::InterfaceView> view;
    const std::string name = enemy ? "enemy-critical" : "party-critical";
    if(!screenshots.empty()) {
        tt::fs::create_directories(screenshots);
        recording.open(screenshots / (name + ".rgb"), std::ios::binary);
        check(bool(recording), "Could not open critical attack recording");
        view.emplace(content);
    }
    const auto capture = [&](std::ostream& file) {
        auto background = battle.render();
        for(auto pixel : view->battle(tt::buildBattleHud(battle, {}), background))
            for(unsigned shift : { 16u, 8u, 0u }) file.put(char(pixel >> shift));
        check(bool(file), "Could not write the critical attack capture");
    };
    const auto advance = [&] {
        if(view) capture(recording);
        battle.step();
    };
    battle.state.clock.markReady(actor);
    if(!enemy) check(battle.command({ actor, tt::BattleAttack{ target } }), "Could not queue critical attack fixture");
    const auto hp = battle.state.units[target].hp;
    for(unsigned tick = 0; tick < 60 && battle.actionStage() != tt::BattleActionStage::AttackNotice; ++tick) advance();
    check(battle.actionStage() == tt::BattleActionStage::AttackNotice, "Critical attack did not open its notice");
    if(view) {
        std::ofstream file(screenshots / (name + ".ppm"), std::ios::binary);
        file << "P6\n320 224\n255\n";
        capture(file);
    }
    for(unsigned tick = 0; tick < 200 && battle.actionStage() == tt::BattleActionStage::AttackNotice; ++tick) {
        check(battle.state.units[target].hp == hp, "Critical damage applied before the attack motion");
        advance();
    }
    check(battle.actionStage() == (enemy ? tt::BattleActionStage::EnemyStrike : tt::BattleActionStage::Leap),
          "Attack motion did not start after the critical notice");
    for(unsigned tick = 0; tick < 200 && battle.state.units[target].hp == hp; ++tick) advance();
    check(battle.state.units[target].hp < hp, "Critical attack did not apply its damage at impact");
    if(view)
        for(unsigned tick = 0; tick < 45; ++tick) advance();
}
void guardQueuedDuringCounterattack(const tt::Content& content, const tt::CombatRules& rules) {
    tt::PartyRoster party(rules);
    party.recruit(5); // Zhao Yun counterattacks direct damage with Dragon Courage.
    party.replaceRecord(5, rules.createCharacter(5, 65));
    party.setFormation({ 5, 0, 0, 0, 0, 0, 0, 0 });
    tt::BattleSession battle(content);
    battle.begin({ 1792, tt::FormationBattle{ 36 }, {} }, party, {});
    tt::BattleInteraction ui(battle);
    tt::InputTracker input;
    const auto& runtime = battle.runtime();
    const auto& clock = runtime.state.clock;
    const auto counterattacks = [&] {
        return std::count_if(runtime.settlementEvents().begin(), runtime.settlementEvents().end(),
                             [](const auto& event) {
                                 const auto* attack = std::get_if<tt::AttackSettlementEvent>(&event);
                                 return attack && attack->actor == 0;
                             });
    };
    bool submitted = false;
    bool counterResolvedWhileGuardQueued = false;
    for(unsigned frame = 0; frame < 700; ++frame) {
        tt::InputActions held;
        const auto& menu = ui.state();
        if(!submitted && clock.ready(0) && !clock.queued(0) && !runtime.menuPresentation.busy()) {
            if(menu.stage == tt::BattleMenuStage::Ready)
                held = tt::InputAction::Confirm;
            else if(menu.stage == tt::BattleMenuStage::Command && menu.command != tt::BattleCommandKind::Guard)
                held = tt::InputAction::West;
            else if(menu.stage == tt::BattleMenuStage::Command) {
                const auto enemyActing = [&](unsigned slot) {
                    return clock.queued(slot) && clock.queueRanks[slot] == 0;
                };
                if(runtime.actionStage() == tt::BattleActionStage::AttackWindup && runtime.actionStageFrames() < 9 &&
                   !enemyActing(4) && !enemyActing(5)) {
                    check(counterattacks() == 0, "Counterattack landed before the regression input");
                    held = tt::InputAction::Confirm;
                    submitted = true;
                }
            }
        }
        ui.step(input.sample(held), false);
        if(submitted && held.has(tt::InputAction::Confirm)) {
            check(clock.queueRanks[0] > 0, "Guard was not queued during the counterattack");
            check(runtime.actionStage() == tt::BattleActionStage::AttackWindup,
                  "Queuing Guard changed the counterattack stage");
        }
        if(submitted && clock.queueRanks[0] > 0 && counterattacks() > 0) counterResolvedWhileGuardQueued = true;
        if(submitted && runtime.state.units[0].guarding) {
            check(counterResolvedWhileGuardQueued, "Guard executed before the counterattack resolved");
            if(!clock.queued(0)) return;
        }
    }
    throw std::runtime_error("Guard did not complete after the counterattack");
}

void midBattleSwitchFlowAndSettlement(const tt::Content& content, const tt::CombatRules& rules) {
    tt::PartyRoster party(rules);
    for(const unsigned id : { 1u, 2u, 3u, 4u, 5u, 6u }) party.recruit(id);
    for(const unsigned id : { 1u, 2u, 3u, 4u, 5u }) party.replaceRecord(id, party.characterAtLevel(id, 15));
    auto fallenReserve = party.characterAtLevel(6, 15);
    fallenReserve.hp = 0;
    party.replaceRecord(6, fallenReserve);
    const auto initialFormation = party.snapshot().formation;
    const auto xpBefore1 = party.character(1).xp;
    const auto xpBefore5 = party.character(5).xp;
    const auto xpBefore6 = party.character(6).xp;

    tt::BattleSession battle(content);
    const auto& runtime = battle.runtime();
    tt::BattlePrepared prepared;
    std::vector<tt::BattleParticipant> active;
    for(unsigned slot = 0; slot < 4; ++slot) active.push_back({ party.character(slot + 1), slot, false });
    prepared.setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, active, prepared.random);
    prepared.setup.clock.enemyCount = 1;
    prepared.setup.units[4].hp = 10;
    prepared.setup.units[4].maxHp = 10;
    for(unsigned s = 5; s < 8; ++s) {
        prepared.setup.units[s].depart();
        prepared.setup.clock.remove(s);
    }
    for(unsigned slot = 0; slot < 8; ++slot) {
        prepared.setup.clock.pause(slot);
        prepared.setup.clock.meters[slot] = 0;
    }
    prepared.setup.clock.meters[0] = tt::CombatClock::fullMeter;
    prepared.setup.clock.markReady(0);
    battle.beginPrepared(party, prepared);
    for(unsigned frame = 0; frame < 400 && runtime.phase == tt::BattlePhase::Opening; ++frame) battle.step();
    check(runtime.phase == tt::BattlePhase::Running, "Switch test battle did not finish opening");

    const auto options = runtime.availableCommands(0);
    check(options.allows(tt::BattleCommandKind::Switch), "Switch command should be enabled with living reserve");
    check(options.reserves.size() == 1 && options.reserves.front().id == 5,
          "Only living reserve character 5 should be selectable for switch");
    check(!battle.command({ 0, tt::BattleSwitch{ 6, 4 } }), "Dead reserve character 6 must not be switchable");
    check(battle.command({ 0, tt::BattleSwitch{ 5, 4 } }), "Valid switch command for reserve 5 was rejected");

    bool sawSwitchOut = false, sawSwitchIn = false, sawSwitchOutArc = false, sawSwitchInArc = false;
    bool sawSwitchOutFlipped = false, sawSwing = false, sawLeapOrRetreat = false, sawAttackOffset = false;
    for(unsigned frame = 0; frame < 600 && runtime.actionsCompleted == 0 && runtime.phase == tt::BattlePhase::Running;
        ++frame) {
        battle.step();
        if(runtime.actionStage() == tt::BattleActionStage::SwitchOut) {
            sawSwitchOut = true;
            if(runtime.view.actorFlippedX()[0]) sawSwitchOutFlipped = true;
            if(runtime.view.actorOffsetX()[0] > 0 && runtime.view.actorOffsetY()[0] < 0) sawSwitchOutArc = true;
        }
        if(runtime.actionStage() == tt::BattleActionStage::SwitchIn) {
            sawSwitchIn = true;
            check(!runtime.view.actorFlippedX()[0], "Incoming character must face left during SwitchIn");
            check(runtime.state.party[0].id == 5, "Incoming character 5 was not active during SwitchIn");
            if(runtime.view.actorOffsetX()[0] > 0 && runtime.view.actorOffsetY()[0] < 0) sawSwitchInArc = true;
        }
        if(runtime.actionStage() == tt::BattleActionStage::Leap ||
           runtime.actionStage() == tt::BattleActionStage::Retreat)
            sawLeapOrRetreat = true;
        if(runtime.actionStage() == tt::BattleActionStage::StartSwing ||
           runtime.actionStage() == tt::BattleActionStage::SwingSound ||
           runtime.actionStage() == tt::BattleActionStage::SwingHit) {
            sawSwing = true;
            if(runtime.view.actorOffsetX()[0] != 0) sawAttackOffset = true;
        }
    }
    check(sawSwitchOut && sawSwitchOutArc && sawSwitchOutFlipped,
          "SwitchOut did not turn right and jump off-screen along the leap arc");
    check(sawSwitchIn && sawSwitchInArc, "SwitchIn did not jump in from background along the leap arc");
    check(sawSwing && !sawLeapOrRetreat && !sawAttackOffset,
          "Switched-in character did not immediately attack at normal standing position");
    check(runtime.actionsCompleted == 1, "Switch-and-attack action did not complete");
    check(runtime.state.party[0].id == 5, "Slot 0 did not hold incoming character 5 after switch");
    check(runtime.view.actorOffsetX()[0] == 0 && runtime.view.actorOffsetY()[0] == 0,
          "Incoming character did not finish at normal standing position");
    check(runtime.state.clock.meters[0] == 0 && !runtime.state.clock.ready(0),
          "Incoming character ATB was not cleared after immediate attack");

    for(unsigned frame = 0; frame < 2000 && runtime.phase != tt::BattlePhase::Finished; ++frame)
        battle.step(frame % 5 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
    check(runtime.phase == tt::BattlePhase::Finished && runtime.outcome == tt::BattlePhase::Victory,
          "Switch test battle did not finish in victory");
    const uint64_t expectedActiveXp = runtime.xpReward / 4;
    const uint64_t expectedReserveXp = (runtime.xpReward / 4) * 80 / 100;
    battle.settle(party);
    check(party.snapshot().formation == initialFormation,
          "Battle settlement must restore pre-battle party formation order");
    check(party.character(5).xp == xpBefore5 + expectedActiveXp,
          "Switched-in active character 5 did not receive 100% post-switch XP");
    check(party.character(1).xp == xpBefore1 + expectedReserveXp,
          "Switched-out reserve character 1 did not receive 80% post-switch XP");
    check(party.character(6).xp == xpBefore6, "Dead reserve character 6 must not receive XP");
}
}
int main(int argc, char** argv) {
    try {
        check(argc == 2 || argc == 3, "Expected candidate content and optional screenshot directory");
        tt::Content content(tt::fs::u8path(argv[1]));
        tt::CombatRules rules(content.combatCatalog());
        tt::PartyRoster party(rules);
        party.recruit(1);
        party.recruit(8);
        party.recruit(2);
        party.setRear(8, true);
        party.setFormation({ 8, 0, 0, 1, 0, 0, 0, 0 });
        const auto original = party.encode();
        tt::CombatRandom random;
        const std::vector<tt::BattleParticipant> participants{ { party.character(8), 0, true },
                                                               { party.character(1), 3, false } };
        const auto setup = rules.prepareBattle(512, tt::FormationBattle{ 0 }, participants, random);
        check(setup.clock.allyCount == 2 && setup.party[0].id == 8 && setup.party[1].id == 1,
              "Preparation lost persistent identities across formation gaps");
        check(setup.x[0] == 184 && setup.y[0] == 32 && setup.x[1] == 212 && setup.y[1] == 104,
              "Formation placement or rear displacement changed");
        check(setup.units[0].rear && !setup.units[1].rear && setup.units[0].enemyId == 0,
              "Ally identity and rear rank were conflated");
        std::set<std::array<uint8_t, 8>> openings;
        for(unsigned seed = 0; seed < 64; ++seed) {
            auto input = tt::CombatRandom(uint16_t(seed * 256 + uint8_t(seed * 7)));
            auto comparisonInput = input;
            const auto opening = rules.prepareBattle(512, tt::FormationBattle{ 0 }, participants, input);
            unsigned fast = 0;
            for(unsigned slot = 0; slot < 8; ++slot) {
                const auto& unit = opening.units[slot];
                const auto meter = opening.clock.meters[slot];
                if(unit.active && unit.hp) {
                    check(meter > 0 && meter < 33, "Opening gauge is empty or already ready");
                    if(unit.ally && meter >= 17) ++fast;
                } else
                    check(meter == 0, "Inactive combatant received a gauge");
            }
            check(fast >= 2, "Opening lacks two living allies above half");
            check(opening.clock.meters ==
                      rules.prepareBattle(512, tt::FormationBattle{ 0 }, participants, comparisonInput).clock.meters,
                  "Opening seed is not reproducible");
            openings.insert(opening.clock.meters);
        }
        check(openings.size() > 32, "Opening gauges do not vary between encounters");
        auto wounded = participants;
        wounded[0].character.hp = 0;
        const auto single = rules.prepareBattle(512, tt::FormationBattle{ 0 }, wounded, random);
        check(single.clock.meters[0] == 0 && single.clock.meters[1] >= 17,
              "Dead ally counted toward opening guarantee");
        auto invalid = participants;
        invalid[1].character = invalid[0].character;
        rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 0 }, invalid, random); });
        invalid = participants;
        invalid[1].formationPosition = 0;
        rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 0 }, invalid, random); });
        invalid = participants;
        invalid[1].formationPosition = 4;
        rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 0 }, invalid, random); });
        invalid = participants;
        std::swap(invalid[0], invalid[1]);
        rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 0 }, invalid, random); });
        rejects([&] { rules.prepareBattle(512, tt::FormationBattle{ 0 }, {}, random); });
        tt::BattleSession battle(content);
        rejects([&] { battle.settle(party); });
        rejects([&] {
            battle.begin({ 512, tt::FormationBattle{ 0 }, std::array<tt::CharacterId, 4>{ 8, 8, 0, 0 } }, party,
                         random);
        });
        rejects([&] {
            battle.begin({ 512, tt::FormationBattle{ 0 }, std::array<tt::CharacterId, 4>{ 255, 0, 0, 0 } }, party,
                         random);
        });
        check(party.encode() == original && battle.runtime().phase == tt::BattlePhase::Inactive,
              "Rejected battle changed formal state");
        battle.begin({ 512, tt::FormationBattle{ 0 }, {} }, party, random);
        check(battle.runtime().state.characterOrder() == setup.characterOrder(),
              "Session preparation changed identity order");
        rejects([&] { battle.begin({ 512, tt::FormationBattle{ 0 }, {} }, party, random); });
        rejects([&] { battle.settle(party); });
        unsigned frames = 0;
        // A constructed encounter exercises the real runtime; no route or progress injection.
        for(; frames < 30000 && battle.runtime().phase != tt::BattlePhase::Finished; ++frames) {
            const auto& runtime = battle.runtime();
            unsigned target = 4;
            while(target < 8 && (!runtime.state.units[target].active || !runtime.state.units[target].hp ||
                                 (runtime.state.units[target].outOfFight())))
                ++target;
            if(target < 8)
                for(auto actor : runtime.readyAllies()) battle.command({ actor, tt::BattleAttack{ target } });
            battle.step(frames % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        }
        check(battle.runtime().phase == tt::BattlePhase::Finished, "Constructed encounter did not finish");
        check(party.encode() == original, "Combat wrote through to the formal roster before commit");
        const auto baseline = party.snapshot();
        auto edited = party.character(2);
        edited.hp = edited.hp ? edited.hp - 1 : 1;
        party.replaceRecord(2, edited);
        const auto changed = party.encode();
        rejects([&] { battle.settle(party); });
        check(party.encode() == changed, "Rejected commit published records");
        party.restore(baseline);
        const auto& result = battle.runtime();
        const auto expectedReward = result.outcome == tt::BattlePhase::Victory ? result.goldReward : 0;
        check(battle.settle(party) == expectedReward && party.snapshot().formation == baseline.formation &&
                  party.snapshot().rear == baseline.rear,
              "Settlement changed formation, rank policy or rewards");
        for(unsigned index = 0; index < result.state.clock.allyCount; ++index) {
            const auto record = result.state.participantRecord(index);
            const auto id = record.id;
            check(tt::Json(party.character(id)) == tt::Json(record),
                  "Commit did not address participant by persistent identity");
        }
        check(tt::Json(party.character(2)) == tt::Json(baseline.records.at(2)), "Commit changed a nonparticipant");
        const auto committed = party.encode();
        rejects([&] { battle.settle(party); });
        check(party.encode() == committed, "Repeated settlement changed party records");
        characterBindings(content, rules);
        for(unsigned level : { 25u, 98u, 99u, 5000u }) battleGrowth(content, rules, level);
        encounterAndSkillContracts(content);
        statusesAndModifiers(content);
        groupSkillPotency(content);
        hyperbolicPhysicalAndArithmeticContracts(content);
        spellMagicDefenseAndTierContracts(content);
        specialMoveScalingAndStorySpecialContracts(content);
        enemyCommands(content);
        enemyCastSelectionDoesNotRetry(content);
        escapeUsesLivingMeanWithoutTruncation(content);
        emptyEnemySkillListUsesAttack(content);
        independentItemRecovery(content);
        independentEnemyEffectLimitsAndBands(content);
        wideSkillCostsAndPoison(content);
        fieldAndBattleTacticHealing(content, rules);
        recoveryCarrySurvivesRepeatedHitsAndSave(content);
        poisonUsesDistinctReadinessAndActionTicks(content);
        hardModeUsesEnemyData(rules);
        combatLevelBandsKeepTheirOwnBoundaries(content);
        playthroughCatalogs(content);
        playthroughRewards(content);
        presentationFeedback(content, rules);
        presentationFeedback(content, rules, true);
        jiangWeiAttackTiming(content, rules, false);
        jiangWeiAttackTiming(content, rules, true);
        const auto screenshots = argc == 3 ? tt::fs::u8path(argv[2]) : tt::fs::path{};
        criticalAttackNotice(content, false, screenshots);
        criticalAttackNotice(content, true, screenshots);
        guardQueuedDuringCounterattack(content, rules);
        midBattleSwitchFlowAndSettlement(content, rules);
        std::cout << "Battle domain checks passed; " << frames
                  << " constructed encounter frames, no natural-route claim\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
