#include "tt/battle/battle.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/core/content.hpp"
#include "tt/inventory/inventory.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
void check(bool ok, const std::string& message) {
    if(!ok) throw std::runtime_error(message);
}

struct Scenario {
    std::string name;
    unsigned kind;
    std::vector<std::pair<tt::CharacterId, uint64_t>> party;
};

tt::PartyRoster roster(const tt::OriginalCombatRules& rules, const Scenario& scenario) {
    tt::PartyRoster party(rules);
    tt::PartyFormation formation;
    for(const auto& [id, level] : scenario.party) {
        check(party.recruit(id) == tt::RecruitmentResult::Joined, "Trial character could not join");
        party.replaceRecord(id, party.characterAtLevel(id, level));
        formation.push_back(id);
    }
    party.setFormation(formation);
    return party;
}

tt::Json runScenario(const tt::Content& content, const Scenario& scenario) {
    const tt::OriginalCombatRules rules(content.combatCatalog());
    unsigned wins = 0, totalActions = 0, totalMedicine = 0;
    tt::Json seeds = tt::Json::array();
    for(unsigned seed = 0; seed < 100; ++seed) {
        auto party = roster(rules, scenario);
        std::vector<tt::BattleParticipant> participants;
        const auto& formation = party.snapshot().formation;
        for(size_t slot = 0; slot < formation.size() && slot < tt::PartyRoster::activeCapacity; ++slot)
            if(formation[slot])
                participants.push_back(
                    { party.character(formation[slot]), unsigned(slot), party.isRear(formation[slot]) });
        const tt::CombatRandom random(uint16_t(seed * 257 + scenario.kind));
        auto setup = rules.prepareBattle(512, uint16_t(scenario.kind), participants, random);
        tt::OriginalInventory inventory(content);
        for(unsigned i = 0; i < 20; ++i) check(inventory.add(1), "Trial medicine stock was not accepted");
        tt::OriginalBattle battle(content);
        battle.beginPrepared(std::move(setup), random);
        battle.bindInventory(inventory);
        for(unsigned frame = 0; frame < 200000 && battle.phase != tt::BattlePhase::Finished; ++frame) {
            if(battle.phase == tt::BattlePhase::Running) {
                for(const auto actor : battle.readyAllies()) {
                    const auto& unit = battle.state.units[actor];
                    bool healed = false;
                    if(unit.hp * 2 < unit.maxHp) {
                        const auto entries = inventory.entries();
                        const auto found = std::find_if(entries.begin(), entries.end(),
                                                        [](const auto& entry) { return entry.item == 1; });
                        if(found != entries.end())
                            healed = battle.commandItem(actor, actor, inventory.referenceAt(found->slot));
                    }
                    if(healed) break;
                    unsigned target = 4;
                    while(target < 8 && (!battle.state.units[target].active || !battle.state.units[target].hp ||
                                         battle.state.units[target].outOfFight()))
                        ++target;
                    if(target < 8) battle.command({ actor, tt::BattleAttack{ target } });
                    break;
                }
            }
            battle.step(frame % 17 == 0 ? tt::InputAction::Confirm : tt::InputActions{});
        }
        check(battle.phase == tt::BattlePhase::Finished, "Trial battle did not finish");
        battle.refundItems();
        const bool victory = battle.outcome == tt::BattlePhase::Victory;
        const unsigned medicine = 20 - inventory.quantity(1);
        wins += victory;
        totalActions += battle.actionsCompleted;
        totalMedicine += medicine;
        seeds.push_back({ { "seed", seed },
                          { "outcome", victory ? "victory" : "defeat" },
                          { "actions", battle.actionsCompleted },
                          { "medicine", medicine } });
    }
    tt::Json levels = tt::Json::array();
    for(const auto& [id, level] : scenario.party) levels.push_back({ { "character", id }, { "level", level } });
    return { { "name", scenario.name },
             { "kind", scenario.kind },
             { "levels", levels },
             { "seeds", 100 },
             { "wins", wins },
             { "win_rate_percent", wins },
             { "average_actions", double(totalActions) / 100.0 },
             { "average_medicine", double(totalMedicine) / 100.0 },
             { "results", seeds } };
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 3, "Expected compiled content and isolated output");
        const auto output = tt::fs::u8path(argv[2]);
        tt::fs::create_directories(output);
        const tt::Content content(tt::fs::u8path(argv[1]));
        const std::vector<Scenario> scenarios{
            { "公孙瓒切磋", 76, { { 1, 11 }, { 2, 11 }, { 3, 11 } } },
            { "关羽战华雄", 77, { { 2, 13 } } },
            { "三英战吕布", 78, { { 1, 13 }, { 2, 13 }, { 3, 13 } } },
            { "郿坞董卓·自然进度", 79, { { 1, 12 }, { 2, 12 }, { 3, 12 } } },
            { "郿坞董卓·刷级后", 79, { { 1, 14 }, { 2, 14 }, { 3, 14 } } },
            { "袁术对照", 9, { { 1, 14 }, { 2, 14 }, { 3, 14 } } },
        };
        tt::Json report = { { "schema", 1 },
                            { "scope", "Read-only normal-level BattlePrepared trials; formal battle commands only." },
                            { "scenarios", tt::Json::array() } };
        unsigned failures = 0;
        for(const auto& scenario : scenarios) {
            // One broken scenario must not hide the results of the others.
            try {
                report["scenarios"].push_back(runScenario(content, scenario));
            } catch(const std::exception& error) {
                ++failures;
                report["scenarios"].push_back(
                    { { "name", scenario.name }, { "kind", scenario.kind }, { "error", error.what() } });
            }
        }
        std::ofstream file(output / "report.json");
        file << report.dump(2) << '\n';
        check(bool(file), "Could not write the trial report");
        for(const auto& scenario : report.at("scenarios")) {
            const auto& name = scenario.at("name").get<std::string>();
            if(scenario.contains("error")) {
                std::cout << name << ": failed, " << scenario.at("error").get<std::string>() << '\n';
                continue;
            }
            std::cout << name << ": win " << scenario.at("wins") << "/100, actions " << scenario.at("average_actions")
                      << ", medicine " << scenario.at("average_medicine") << '\n';
        }
        if(failures) throw std::runtime_error("Battle trials failed for " + std::to_string(failures) + " scenario(s)");
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
