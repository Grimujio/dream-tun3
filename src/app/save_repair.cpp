#include "tt/world/save_repair.hpp"
#include "tt/world/save_slots.hpp"
#include "tt/world/session.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/save_file.hpp"
#include <iostream>

int main(int argc, char** argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("Usage: tunshi_save_repair <old-save> <new-save> <content-root>");
        const auto oldFile = tt::fs::absolute(tt::fs::u8path(argv[1]));
        const auto newFile = tt::fs::absolute(tt::fs::u8path(argv[2]));
        const auto contentRoot = tt::fs::absolute(tt::fs::u8path(argv[3]));
        if (oldFile == newFile) throw std::runtime_error("Output must not overwrite the legacy save");

        const auto envelope = tt::readSaveEnvelope(oldFile);
        const auto oldState = tt::checkedSaveState(envelope, tt::worldSaveEnvelope);
        tt::Content content(contentRoot);
        tt::SaveRepairReport report;
        const auto newState = tt::repairLegacySaveState(content, oldState, report);
        const auto identity = tt::ResourceBundle(content).identity();
        tt::writeCheckedJson(newFile, tt::worldSaveEnvelope, identity, newState);

        // Loading the repaired file is the real contract check: the runtime
        // path must accept it without any legacy branch.
        auto world = tt::WorldSession::fromSave(content, newFile);
        if (!world || !world->freeToMove()) throw std::runtime_error("Repaired save did not restore field control");

        std::cout << "repaired: " << oldFile.u8string() << " -> " << newFile.u8string() << '\n';
        std::cout << "mapped legacy flags: " << report.mappedFlags.size() << '\n';
        for (const auto& flag : report.mappedFlags) std::cout << "  " << flag << '\n';
        std::cout << "dropped legacy flags: " << report.droppedFlags.size() << '\n';
        for (const auto& flag : report.droppedFlags) std::cout << "  " << flag << '\n';
        std::cout << "dropped treasure bits: " << report.droppedTreasureBits << '\n';
        std::cout << "dropped buildings: " << report.droppedBuildings << '\n';
        std::cout << "dropped building parts: " << report.droppedBuildingParts << '\n';
        std::cout << "dropped scene objects: " << report.droppedSceneObjects << '\n';
        std::cout << "validation: repaired save loaded\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "save repair failed: " << error.what() << '\n';
        return 1;
    }
}
