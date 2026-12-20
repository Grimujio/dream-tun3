#pragma once
#include "tt/world/session.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace tt {
// Opt-in diagnostic trail of the running world, switched from the game settings.
// A line is written whenever the traced state changes and as a periodic heartbeat;
// inside a battle every action and HP/MP change is written as well.
// the file keeps only its newest half once it passes the size limit, so the trail stays bounded
// and old lines are discarded.
class WorldTrace {
public:
    explicit WorldTrace(std::filesystem::path file, uintmax_t rollBytes = defaultRollBytes)
        : file(std::move(file)), rollBytes(rollBytes) {}
    void setEnabled(bool value) {
        if(enabled == value) return;
        enabled = value;
        if(!enabled) {
            stream.close();
            return;
        }
        write("logging started");
    }
    void step(const WorldSession* world, uint32_t tick) {
        if(!enabled || !world || (tick & 1)) return;
        const auto state = world->observe();
        traceBattle(world->battle());
        std::string cell = "none";
        const auto leader = world->party().leaderId();
        for(const auto& actor : state.at("actors"))
            if(actor.at("source") == "party" && actor.at("reference").at("id") == leader) {
                const auto& position = actor.at("position");
                cell = std::to_string(position.at("x").get<int>() / 32) + "," +
                       std::to_string(position.at("y").get<int>() / 32);
            }
        const std::string key = "map=" + state.at("map").dump() + "/" + state.at("visual").dump() + " cell=" + cell +
                                " node=" + state.at("node").dump() + " op=" + state.at("last_operation").dump() +
                                " wave=" + state.at("wave").dump() + " fade=" + state.at("fade").dump();
        if(key == previous && tick % 360 != 0) return;
        previous = key;
        write("frame=" + state.at("frame").dump() + ' ' + key);
    }
    // Faults are recorded even when the player switched the trail off.
    void note(const std::string& line) { write("fault " + line); }
    // The newest lines of the file, for attaching to a fault report.
    std::string tail(size_t lines = 200) const {
        std::ifstream input(file, std::ios::binary);
        std::string text{ std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
        if(text.empty()) return text;
        size_t start = 0;
        for(size_t found = text.size(), seen = 0; seen <= lines; ++seen) {
            found = text.rfind('\n', found - 1);
            if(found == std::string::npos) break;
            // The file ends with a newline, so the (lines + 1)-th one bounds the window.
            if(seen == lines) start = found + 1;
            if(found == 0) break;
        }
        return text.substr(start);
    }

private:
    // Battle lines are appended to a bounded log; write only the ones not yet seen.
    void traceBattle(const BattleRuntime& battle) {
        if(battle.phase == BattlePhase::Inactive) {
            seenBattleLines = 0;
            return;
        }
        const size_t size = battle.diagnostic.size();
        const size_t fresh = size >= seenBattleLines ? size - seenBattleLines : size;
        for(size_t index = size - fresh; index < size; ++index) write(battle.diagnostic[index]);
        seenBattleLines = size;
    }
    void open() {
        stream.close();
        stream.open(file, std::ios::binary | std::ios::app);
        written = 0;
        if(!stream) return;
        stream.seekp(0, std::ios::end);
        const auto end = stream.tellp();
        if(end >= 0) written = uintmax_t(end);
    }
    void write(const std::string& line) {
        // A stream that was never opened is still "good"; only opening it makes it usable.
        if(!stream.is_open()) open();
        if(!stream.is_open()) return;
        if(written > rollBytes) roll();
        stream << line << '\n';
        stream.flush();
        written += line.size() + 1;
    }
    void roll() {
        stream.close();
        // Keep the newest half of the same file, starting at a line boundary.
        std::error_code error;
        const auto size = std::filesystem::file_size(file, error);
        std::string tail;
        if(!error && size > 0) {
            std::ifstream input(file, std::ios::binary);
            tail.resize(size_t(size / 2), '\0');
            input.seekg(std::streamoff(size - std::streamoff(tail.size())));
            input.read(tail.data(), std::streamsize(tail.size()));
            tail.resize(size_t(input.gcount()));
            const auto newline = tail.find('\n');
            tail.erase(0, newline == std::string::npos ? tail.size() : newline + 1);
        }
        // Binary keeps the copied tail byte-identical instead of re-expanding line endings.
        stream.open(file, std::ios::binary | std::ios::trunc);
        stream << tail;
        stream.flush();
        written = stream ? tail.size() : 0;
    }
    std::filesystem::path file;
    std::ofstream stream;
    uintmax_t rollBytes;
    std::string previous;
    uintmax_t written = 0;
    size_t seenBattleLines = 0;
    bool enabled = false;
    static constexpr uintmax_t defaultRollBytes = 2 * 1024 * 1024;
};
}
