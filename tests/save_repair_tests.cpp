#include "tt/app/save_repair.hpp"
#include "tt/characters/party_roster.hpp"
#include "tt/content/story_catalog.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include "tt/rules/combat.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool contains(const tt::Json& array, const std::string& value) {
    return std::find(array.begin(), array.end(), tt::Json(value)) != array.end();
}

void setBit(tt::Json& collected, size_t index) {
    collected[index / 32] = collected[index / 32].get<uint32_t>() | (uint32_t(1) << (index % 32));
}

bool testBit(const tt::Json& collected, size_t index) {
    return (collected.at(index / 32).get<uint32_t>() & (uint32_t(1) << (index % 32))) != 0;
}
} // namespace

int main(int argc, char** argv) {
    try {
        check(argc == 3, "Usage: save_repair_tests <content> <output>");
        const auto output = tt::fs::absolute(tt::fs::u8path(argv[2]));
        tt::fs::create_directories(output);
        tt::Content content(tt::fs::u8path(argv[1]));
        tt::ResourceBundle resources(content);
        const auto identity = resources.identity();
        const auto treasureCount = resources.json("inventory.json").at("treasures").at("objects").size();
        const auto groups = (treasureCount + 31) / 32;

        tt::Json oldState = {
            {"format", "tunshi.world"},
            {"version", 12},
            {"content", {{"bundle", "legacy-content"}}},
            {"party", {{"format", "tunshi.party"}, {"version", 4}, {"content", {{"bundle", "legacy-content"}}}}},
            {"inventory", {{"bag", tt::Json::array()}, {"keys", tt::Json::array()}, {"collected", tt::Json::array()}}},
            {"field", {{"progress_flags", tt::Json::array()}}},
        };
        auto& collected = oldState["inventory"]["collected"];
        for (size_t index = 0; index < 43; ++index) collected.push_back(0);
        setBit(collected, 32);
        setBit(collected, 33);
        setBit(collected, 672);
        setBit(collected, 675);
        setBit(collected, 678);
        setBit(collected, 679);
        setBit(collected, 43 * 32 - 1);
        oldState["field"]["progress_flags"] = {
            "进度·区域00事件020·步骤040",
            "进度·讨董·黄巾已平",
            "进度·区域03事件081·步骤016",
            "进度·旧版·不存在",
        };

        tt::SaveRepairReport report;
        const auto repaired = tt::repairLegacySaveState(content, oldState, report);
        const auto& newCollected = repaired.at("inventory").at("collected");
        check(newCollected.size() == groups, "Collected was not rebuilt into the current treasure groups");
        check(testBit(newCollected, 0) && testBit(newCollected, 1),
              "Legacy flags 32/33 did not map to the first current treasures");
        check(testBit(newCollected, 98) && testBit(newCollected, 101) && testBit(newCollected, 104) &&
                  testBit(newCollected, 105),
              "Jiangxia legacy flags did not map to their current treasure indices");
        check(!testBit(newCollected, 32),
              "Legacy flag 32 was copied linearly instead of through the historical mapping");
        check(report.droppedTreasureBits == 1, "Dropped treasure bit count mismatch");

        auto wrongShape = oldState;
        auto currentShape = tt::Json::array();
        for(size_t index = 0; index < groups + 1; ++index) currentShape.push_back(0);
        wrongShape["inventory"]["collected"] = std::move(currentShape);
        bool rejectedShape = false;
        try {
            tt::SaveRepairReport ignored;
            tt::repairLegacySaveState(content, wrongShape, ignored);
        } catch(const std::exception&) { rejectedShape = true; }
        check(rejectedShape, "Legacy repair accepted an unsupported collected bitmap size");

        const auto& flags = repaired.at("field").at("progress_flags");
        check(contains(flags, "进度·大地图·蔡瑁剧情"), "Legacy progress flag was not mapped");
        check(contains(flags, "进度·讨董·黄巾已平"), "Current progress flag was not preserved");
        check(contains(flags, "进度·徐州-主街·曹操剧情·其二"), "Second legacy progress flag was not mapped");
        check(!contains(flags, "进度·区域00事件020·步骤040"), "Legacy progress flag leaked into the repaired save");
        check(!contains(flags, "进度·旧版·不存在"), "Unknown legacy progress flag was not dropped");
        check(report.mappedFlags.size() == 2, "Mapped legacy flag count mismatch");
        check(report.droppedFlags.size() == 1 && report.droppedFlags[0] == "进度·旧版·不存在",
              "Dropped legacy flag report mismatch");
        check(repaired.at("content").at("bundle") == identity, "State content identity was not updated");
        check(repaired.at("party").at("content").at("bundle") == identity, "Party content identity was not updated");

        auto rejected = oldState;
        rejected["version"] = 11;
        bool threw = false;
        try {
            tt::SaveRepairReport ignored;
            tt::repairLegacySaveState(content, rejected, ignored);
        } catch (const std::exception&) {
            threw = true;
        }
        check(threw, "Unsupported legacy save version was accepted");

        const auto repairedFile = output / "repaired.json";
        tt::writeCheckedJson(repairedFile, tt::worldSaveEnvelope, identity, repaired);
        const auto roundTrip = tt::readSaveState(repairedFile, tt::worldSaveEnvelope);
        check(roundTrip.at("field").at("progress_flags") == repaired.at("field").at("progress_flags"),
              "Repaired save checksum round-trip changed progress flags");

        {
            tt::CombatRules rules(content.combatCatalog());
            const auto capacity = content.storyCatalog()->partyRoles().size();
            tt::PartyRoster carried(rules, capacity);
            for(const auto& entry : rules.characterCatalog().entries()) {
                if(carried.activeMembers().size() >= tt::PartyRoster::activeCapacity) break;
                carried.recruit(entry.first);
            }
            auto wounded = carried.snapshot();
            for(auto& entry : wounded.records) {
                entry.second.hp = 1;
                entry.second.mp = 0;
                entry.second.recoveryQueue = 3;
                entry.second.recoveryCarry = 4;
                entry.second.recoveryMeter = 5;
            }
            carried.restore(std::move(wounded));
            auto currentCollected = tt::Json::array();
            for(size_t index = 0; index < groups; ++index) currentCollected.push_back(0);
            tt::Json ngState = {
                { "format", "tunshi.world" },
                { "version", 12 },
                { "playthrough", 2 },
                { "content", { { "bundle", "legacy-content" } } },
                { "party", carried.encode() },
                { "inventory",
                  { { "bag", tt::Json::array() }, { "keys", tt::Json::array() }, { "collected", currentCollected } } },
                { "field", { { "progress_flags", tt::Json::array() } } },
            };
            tt::SaveRepairReport ngReport;
            const auto ngRepaired = tt::repairLegacySaveState(content, ngState, ngReport);
            check(ngRepaired.at("playthrough") == 2, "NG+ repair changed the playthrough");
            tt::PartyRoster repairedParty(rules, capacity);
            repairedParty.decode(ngRepaired.at("party"));
            const auto& snapshot = repairedParty.snapshot();
            check(snapshot.records.size() == rules.characterCatalog().entries().size(),
                  "NG+ repair did not restore every general");
            for(const auto& entry : rules.characterCatalog().entries())
                check(snapshot.records.count(entry.first), "NG+ repair missed a general record");
            for(const auto& entry : snapshot.records) {
                check(entry.second.hp == entry.second.maxHp && entry.second.mp == entry.second.maxMp,
                      "NG+ repair did not restore full HP/MP");
                check(entry.second.recoveryQueue == 0 && entry.second.recoveryCarry == 0 &&
                          entry.second.recoveryMeter == 0,
                      "NG+ repair did not reset the recovery queue");
            }
            for(const auto id : snapshot.formation) check(id != 0, "NG+ repair left an empty formation seat");
            std::set<tt::CharacterId> formed(snapshot.formation.begin(), snapshot.formation.end());
            check(formed.size() == rules.characterCatalog().entries().size(), "NG+ repair did not seat every general");
            check(ngReport.droppedTreasureBits == 0, "NG+ repair dropped current treasure bits");
            check(ngReport.partyMembersAdded ==
                      formed.size() - carried.activeMembers().size() - carried.reserveMembers().size(),
                  "NG+ repair party member count mismatch");
            check(ngReport.partyMembersHealed == carried.snapshot().records.size(),
                  "NG+ repair healed member count mismatch");

            auto firstState = ngState;
            firstState["playthrough"] = 1;
            tt::SaveRepairReport firstReport;
            const auto firstRepaired = tt::repairLegacySaveState(content, firstState, firstReport);
            check(firstRepaired.at("party").at("formation") == ngState.at("party").at("formation"),
                  "First-playthrough party was unexpectedly normalized");
            check(firstRepaired.at("party").at("records").size() == ngState.at("party").at("records").size(),
                  "First-playthrough records were unexpectedly changed");
            check(firstReport.partyMembersAdded == 0 && firstReport.partyMembersHealed == 0,
                  "First-playthrough report counted party repairs");

            auto base = tt::test::stableNewGameCheckpoint(content);
            bool currentRejected = false;
            try {
                tt::SaveRepairReport ignored;
                tt::repairLegacySaveState(content, base, ignored);
            } catch(const std::runtime_error& error) {
                currentRejected = std::string(error.what()).find("Unsupported legacy save version") == 0;
            }
            check(currentRejected, "Offline legacy tool accepted a current world checkpoint");
            base["version"] = ngState.at("version");
            base["inventory"] = ngState.at("inventory");
            base["playthrough"] = 5;
            // Leave one active and one reserve seat vacant, keeping both permanent records.
            auto incomplete = snapshot.formation;
            incomplete.at(1) = 0;
            incomplete.back() = 0;
            repairedParty.setFormation(incomplete);
            base["party"] = repairedParty.encode();
            for(auto& record : base["party"]["records"]) {
                record["hp"] = 1;
                record["mp"] = 0;
                record["recovery_queue"] = 3;
                record["recovery_carry"] = 4;
                record["recovery_meter"] = 5;
            }
            tt::SaveRepairReport healedReport;
            const auto healedState = tt::repairLegacySaveState(content, base, healedReport);
            check(healedReport.partyMembersAdded == 2, "NG+ repair missed returning active or reserve members");
            check(healedReport.partyMembersHealed == base.at("party").at("records").size(),
                  "NG+ checkpoint heal report mismatch");
            tt::SaveRepairReport repeatedReport;
            const auto repeated = tt::repairLegacySaveState(content, healedState, repeatedReport);
            check(repeatedReport.partyMembersAdded == 0 && repeated.at("party") == healedState.at("party"),
                  "Repeated NG+ repair recounted members or changed the full party");
            const auto ngFile = output / "ng-repaired.json";
            tt::writeCheckedJson(ngFile, tt::worldSaveEnvelope, identity, healedState);
            check(tt::readSaveState(ngFile, tt::worldSaveEnvelope) == healedState,
                  "Offline NG+ repair changed during checked file round-trip");
            bool legacyRejected = false;
            try {
                tt::WorldSession::fromSave(content, ngFile);
            } catch(const tt::SaveError& error) {
                legacyRejected = error.detail() == "Unsupported world checkpoint version";
            }
            check(legacyRejected, "Current runtime accepted an obsolete repaired checkpoint");
        }
        std::cout << "save repair tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
