#include "tt/world/decorations.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void FallingEffect::begin(const std::vector<uint8_t>& delays) {
    if(delays.size() != counts.size()) throw std::runtime_error("Invalid falling delays");
    std::copy(delays.begin(), delays.end(), counts.begin());
    active = true;
    displayMask = 0;
}
bool FallingEffect::step() {
    displayMask = 0;
    if(!active) return false;
    bool sound = false;
    for(unsigned i = 0; i < 25; ++i) {
        auto& count = counts[i];
        if(!count) continue;
        if(count <= 20) displayMask |= uint32_t(1) << i;
        --count;
        if(count == 19) sound = true;
    }
    if(!displayMask) active = false;
    return sound;
}
std::vector<std::array<int, 3>> FallingEffect::commands(unsigned first) const {
    std::vector<std::array<int, 3>> result;
    for(unsigned i = 0; i < 25; ++i)
        if(displayMask & (uint32_t(1) << i))
            result.push_back({ 192 + int(i % 5) * 32, 224 + int(i / 5) * 16, int(first) + int(counts[i]) / 4 });
    return result;
}
Json FallingEffect::snapshot() const {
    return { { "active", active }, { "counts", counts }, { "display_mask", displayMask } };
}
void FallingEffect::restore(const Json& state) {
    auto read = [](const Json& v, unsigned max) {
        if(!v.is_number_integer() || v.get<int64_t>() < 0 || v.get<uint64_t>() > max)
            throw std::runtime_error("Invalid falling save number");
        return v.get<unsigned>();
    };
    json_checks::fields(state, { "active", "counts", "display_mask" });
    FallingEffect candidate;
    candidate.active = state.at("active").get<bool>();
    if(!state.at("counts").is_array() || state.at("counts").size() != 25)
        throw std::runtime_error("Invalid falling save shape");
    for(unsigned i = 0; i < 25; ++i) candidate.counts[i] = uint8_t(read(state.at("counts").at(i), 60));
    candidate.displayMask = read(state.at("display_mask"), (uint32_t(1) << 25) - 1);
    if(!candidate.active && candidate.displayMask)
        throw std::runtime_error("Inactive falling effect has visible particles");
    for(unsigned i = 0; i < 25; ++i)
        if((candidate.displayMask & (uint32_t(1) << i)) && candidate.counts[i] > 19)
            throw std::runtime_error("Falling particle display disagrees with its clock");
    *this = std::move(candidate);
}
std::vector<std::array<int, 3>> SceneSequence::commands(unsigned first) const {
    if(!enabled) return {};
    unsigned p = phase;
    const int base = int(first);
    if(!p) return { { 224, 248, base }, { 320, 248, base + 8 } };
    if(p <= 16) return { { 224, 248, base + 1 }, { 320, 248, base + 8 } };
    if(p <= 23) return { { 224, 248, base + 2 }, { 256 + int(p - 17) * 8, 248, base + 4 }, { 320, 248, base + 8 } };
    if(p <= 28) return { { 224, 248, base + 5 }, { 320 + int(p - 24) * 4, 248, base + 6 } };
    if(p == 29) return { { 224, 248, base + 5 }, { 336, 248, base + 7 } };
    if(p == 30) return { { 224, 248, base + 3 }, { 336, 248, base + 7 } };
    return {};
}
void SceneSequence::configure(bool active, unsigned start) {
    if(start > 30) throw std::runtime_error("Invalid scene sequence phase");
    enabled = active;
    phase = uint8_t(start);
    pendingFirstUpdate = active && start > 0 && start < 29;
}
void SceneSequence::step() {
    if(!enabled) return;
    if(pendingFirstUpdate) {
        pendingFirstUpdate = false;
        return;
    }
    if(phase > 0 && phase < 29) ++phase;
}
Json SceneSequence::snapshot() const {
    return { { "enabled", enabled }, { "phase", phase }, { "pending_first_update", pendingFirstUpdate } };
}
void SceneSequence::restore(const Json& state) {
    json_checks::fields(state, { "enabled", "phase", "pending_first_update" });
    if(!state.at("enabled").is_boolean() || !state.at("pending_first_update").is_boolean())
        throw std::runtime_error("Invalid scene sequence switch");
    SceneSequence candidate;
    candidate.enabled = state.at("enabled").get<bool>();
    candidate.phase = uint8_t(json_checks::bounded(state.at("phase"), 30));
    candidate.pendingFirstUpdate = state.at("pending_first_update").get<bool>();
    if(candidate.pendingFirstUpdate && (!candidate.enabled || !candidate.phase || candidate.phase >= 29))
        throw std::runtime_error("Invalid pending sequence update");
    *this = candidate;
}
Decorations::Decorations(const Content& content) : content(content) {
    const ResourceBundle resources(content);
    const auto& definitions = resources.json("decorations.json");
    if(definitions.at("schema") != 4) throw std::runtime_error("Unsupported scenery schema");
    sprites.emplace(*content.characterResources(), definitions.at("sprites").get<std::string>());
    const auto& effectFrames = definitions.at("effect_frames");
    json_checks::fields(effectFrames, { "screen_overlay", "scene_sequence", "falling" });
    const auto range = [&](const char* name, EffectFrames& target) {
        const auto& row = effectFrames.at(name);
        json_checks::fields(row, { "first", "count" });
        target.first = unsigned(json_checks::bounded(row.at("first"), 65535));
        target.count = unsigned(json_checks::bounded(row.at("count"), 65535));
        if(!target.count) throw std::runtime_error("Invalid scenery effect frame count");
    };
    range("screen_overlay", screenOverlay);
    range("scene_sequence", sequence);
    range("falling", falling);
    std::set<unsigned> maps, groups;
    for(const auto& row : definitions.at("banks")) {
        const bool grouped = row.contains("map_group");
        json_checks::fields(row, grouped ? std::set<std::string>{ "name", "frames", "map_group" }
                                         : std::set<std::string>{ "name", "frames", "maps" });
        Bank bank;
        bank.name = row.at("name").get<std::string>();
        if(bank.name.empty() || !row.at("frames").is_array() || row.at("frames").empty())
            throw std::runtime_error("Invalid scenery bank");
        for(const auto& frame : row.at("frames")) bank.frames.push_back(unsigned(json_checks::bounded(frame, 65535)));
        if(grouped) {
            bank.group = unsigned(json_checks::bounded(row.at("map_group"), 255));
            if(!groups.insert(*bank.group).second) throw std::runtime_error("Scenery map group belongs to two banks");
            groupBanks.emplace(*bank.group, banks.size());
        } else {
            if(!row.at("maps").is_array() || row.at("maps").empty()) throw std::runtime_error("Invalid scenery bank");
            for(const auto& map : row.at("maps")) {
                bank.maps.push_back(unsigned(json_checks::bounded(map, 65535)));
                if(!maps.insert(bank.maps.back()).second) throw std::runtime_error("Scenery map belongs to two banks");
                mapBanks.emplace(bank.maps.back(), banks.size());
            }
        }
        banks.push_back(std::move(bank));
    }
    if(const auto table = definitions.find("palette_cycles"); table != definitions.end()) {
        if(!table->is_object()) throw std::runtime_error("Invalid scenery palette cycle table");
        for(const auto& row : table->items()) {
            size_t consumed = 0;
            const auto map = std::stoul(row.key(), &consumed);
            const auto& value = row.value();
            if(consumed != row.key().size() || map > 65535)
                throw std::runtime_error("Invalid scenery palette cycle map");
            json_checks::fields(value, { "bank", "slots", "interval" });
            PaletteCycle cycle;
            cycle.bank = unsigned(json_checks::bounded(value.at("bank"), 255));
            cycle.interval = unsigned(json_checks::positive(value.at("interval"), 255));
            const auto& slots = value.at("slots");
            if(!slots.is_array() || slots.size() < 2 || slots.size() > cycle.slots.size())
                throw std::runtime_error("Invalid scenery palette cycle slots");
            std::set<unsigned> seen;
            for(const auto& slot : slots) {
                const auto index = unsigned(json_checks::bounded(slot, 15));
                if(!index || !seen.insert(index).second)
                    throw std::runtime_error("Scenery palette cycle slots are distinct colours");
                cycle.slots[cycle.count++] = uint8_t(index);
            }
            if(!cycles.emplace(unsigned(map), cycle).second)
                throw std::runtime_error("Duplicate scenery palette cycle map");
        }
    }
    const auto& objects = definitions.at("objects");
    if(!objects.is_array()) throw std::runtime_error("Invalid scene objects");
    for(const auto& row : objects) {
        json_checks::fields(row, { "name", "map", "x", "y", "frame" });
        DecorationObject object;
        object.name = row.at("name").get<std::string>();
        if(object.name.empty() || object.name.size() > 100 || !objectNames.insert(object.name).second)
            throw std::runtime_error("Invalid or duplicate scene object name");
        object.map = unsigned(json_checks::bounded(row.at("map"), 65535));
        object.x = unsigned(json_checks::bounded(row.at("x"), 65535));
        object.y = unsigned(json_checks::bounded(row.at("y"), 65535));
        object.frame = unsigned(json_checks::bounded(row.at("frame"), 65535));
        parts(object.map, object.frame);
        this->objects.push_back(std::move(object));
    }
    const auto& commands = definitions.at("screen_commands");
    if(!commands.is_array()) throw std::runtime_error("Invalid scenery screen commands");
    for(const auto& row : commands) {
        if(!row.is_array() || row.size() != 3) throw std::runtime_error("Invalid scenery screen command");
        screenCommandRows.push_back({ row.at(0).get<int>(), row.at(1).get<int>(), row.at(2).get<int>() });
    }
}
std::vector<std::array<int, 3>> Decorations::commands(unsigned map, uint16_t cameraX, uint16_t cameraY,
                                                      const std::set<std::string>& visible) const {
    std::vector<std::array<int, 3>> result;
    for(const auto& row : objects) {
        if(!visible.count(row.name) || row.map != map) continue;
        const int x = int(row.x) - int(cameraX), y = int(row.y) - int(cameraY);
        if(x < -64 || y < -64 || x > 320 || y > 240) continue;
        result.push_back({ x, y, int(row.frame) });
    }
    return result;
}
void Decorations::requireObject(const std::string& name) const {
    if(!objectNames.count(name)) throw std::runtime_error("Unknown scene object: " + name);
}
void Decorations::requireFrames(unsigned map, unsigned first, unsigned last) const {
    for(unsigned frame = first; frame <= last; ++frame) parts(map, frame);
}
void Decorations::requireFrames(unsigned map, const EffectFrames& frames) const {
    requireFrames(map, frames.first, frames.first + frames.count - 1);
}
const std::vector<SpritePart>& Decorations::parts(unsigned map, unsigned frame) const {
    size_t bankIndex = banks.size();
    if(const auto direct = mapBanks.find(map); direct != mapBanks.end())
        bankIndex = direct->second;
    else if(const auto grouped = groupBanks.find(content.mapRegion(uint16_t(map))); grouped != groupBanks.end())
        bankIndex = grouped->second;
    if(bankIndex == banks.size()) throw std::runtime_error("Scenery sprite has no image on this map");
    const auto& bank = banks[bankIndex];
    if(std::find(bank.frames.begin(), bank.frames.end(), frame) == bank.frames.end())
        throw std::runtime_error("Scenery sprite image is absent from its map bank");
    return sprites->frame(bank.name + "/" + std::to_string(frame)).parts;
    throw std::runtime_error("Scenery sprite has no image on this map");
}
void Decorations::stepPaletteCycle(unsigned map, uint32_t frame, Palette& live, PaletteCycleClock& clock) const {
    const auto found = cycles.find(map);
    if(found == cycles.end()) {
        clock = {};
        return;
    }
    const auto& cycle = found->second;
    if(clock.map != map) clock = { map, 0 };
    const size_t base = size_t(cycle.bank) * Palette::rowSize;
    for(unsigned index = 0; index < cycle.count; ++index)
        if(base + cycle.slots[index] >= live.size())
            throw std::runtime_error("Scenery palette cycle lies outside the scene palette");
    const unsigned period = cycle.count;
    const unsigned phase = unsigned(frame / cycle.interval) % period;
    for(unsigned steps = (phase + period - clock.phase % period) % period; steps; --steps) {
        const auto first = live[base + cycle.slots[0]];
        for(unsigned index = 0; index + 1 < cycle.count; ++index)
            live[base + cycle.slots[index]] = live[base + cycle.slots[index + 1]];
        live[base + cycle.slots[cycle.count - 1]] = first;
    }
    clock.phase = phase;
}
std::vector<std::array<int, 3>> Decorations::screenCommands(uint16_t frame, bool enabled) const {
    std::vector<std::array<int, 3>> result;
    if(!enabled) return result;
    unsigned phase = (frame & 31) >> 3;
    for(const auto& row : screenCommandRows) {
        const unsigned base = unsigned(row[2]);
        if(base < screenOverlay.first || base >= screenOverlay.first + screenOverlay.count)
            throw std::runtime_error("Scenery screen command frame is outside the overlay range");
        const unsigned identity = screenOverlay.first + (base - screenOverlay.first + phase) % screenOverlay.count;
        result.push_back({ row[0], row[1], int(identity) });
    }
    return result;
}
}
