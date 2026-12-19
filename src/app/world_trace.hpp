#pragma once
#include "tt/world/session.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace tt {
// Opt-in diagnostic trail of the running world, switched from the game settings.
// A line is written whenever the traced state changes and as a periodic heartbeat;
// the file rolls over to "<name>.1" so the trail stays bounded.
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

private:
    void open() {
        stream.close();
        stream.open(file, std::ios::app);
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
        auto earlier = file;
        earlier += ".1";
        std::error_code error;
        std::filesystem::remove(earlier, error);
        std::filesystem::rename(file, earlier, error);
        if(error) std::filesystem::remove(file, error);
        open();
        written = 0;
    }
    std::filesystem::path file;
    std::ofstream stream;
    uintmax_t rollBytes;
    std::string previous;
    uintmax_t written = 0;
    bool enabled = false;
    static constexpr uintmax_t defaultRollBytes = 2 * 1024 * 1024;
};
}
