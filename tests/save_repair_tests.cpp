#include "tt/app/save_repair.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/save_file.hpp"
#include <algorithm>
#include <iostream>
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
        for(size_t index = 0; index < groups; ++index) currentShape.push_back(0);
        wrongShape["inventory"]["collected"] = std::move(currentShape);
        bool rejectedShape = false;
        try {
            tt::SaveRepairReport ignored;
            tt::repairLegacySaveState(content, wrongShape, ignored);
        } catch(const std::exception&) { rejectedShape = true; }
        check(rejectedShape, "Legacy repair accepted a non-43-word collected bitmap");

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
        std::cout << "save repair tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
