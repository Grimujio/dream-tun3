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
Decorations::Decorations(const Content& content)
    : definitions(ResourceBundle(content).json("decorations.json")), content(content) {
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
        } else {
            if(!row.at("maps").is_array() || row.at("maps").empty()) throw std::runtime_error("Invalid scenery bank");
            for(const auto& map : row.at("maps")) {
                bank.maps.push_back(unsigned(json_checks::bounded(map, 65535)));
                if(!maps.insert(bank.maps.back()).second) throw std::runtime_error("Scenery map belongs to two banks");
            }
        }
        banks.push_back(std::move(bank));
    }
    const auto& objects = definitions.at("objects");
    if(!objects.is_array()) throw std::runtime_error("Invalid scene objects");
    std::set<std::string> names;
    for(const auto& row : objects) {
        json_checks::fields(row, { "name", "map", "x", "y", "frame" });
        const auto name = row.at("name").get<std::string>();
        if(name.empty() || name.size() > 100 || !names.insert(name).second)
            throw std::runtime_error("Invalid or duplicate scene object name");
        for(const auto* field : { "map", "x", "y", "frame" }) json_checks::bounded(row.at(field), 65535);
        parts(row.at("map"), row.at("frame"));
    }
}
std::vector<std::array<int, 3>> Decorations::commands(unsigned map, uint16_t cameraX, uint16_t cameraY,
                                                              const std::set<std::string>& visible) const {
    std::vector<std::array<int, 3>> result;
    for(const auto& row : definitions.at("objects")) {
        if(!visible.count(row.at("name").get<std::string>()) || row.at("map") != map) continue;
        const int x = int(row.at("x").get<unsigned>()) - int(cameraX),
                  y = int(row.at("y").get<unsigned>()) - int(cameraY);
        if(x < -64 || y < -64 || x > 320 || y > 240) continue;
        result.push_back({ x, y, int(row.at("frame").get<unsigned>()) });
    }
    return result;
}
const Json& Decorations::object(const std::string& name) const {
    const auto& objects = definitions.at("objects");
    const auto found =
        std::find_if(objects.begin(), objects.end(), [&](const Json& row) { return row.at("name") == name; });
    if(found == objects.end()) throw std::runtime_error("Unknown scene object: " + name);
    return *found;
}
void Decorations::requireFrames(unsigned map, unsigned first, unsigned last) const {
    for(unsigned frame = first; frame <= last; ++frame) parts(map, frame);
}
void Decorations::requireFrames(unsigned map, const EffectFrames& frames) const {
    requireFrames(map, frames.first, frames.first + frames.count - 1);
}
const std::vector<SpritePart>& Decorations::parts(unsigned map, unsigned frame) const {
    for(const auto& bank : banks) {
        const bool here = bank.group ? *bank.group == content.mapRegion(uint16_t(map))
                                     : std::find(bank.maps.begin(), bank.maps.end(), map) != bank.maps.end();
        if(!here) continue;
        if(std::find(bank.frames.begin(), bank.frames.end(), frame) == bank.frames.end()) break;
        return sprites->frame(bank.name + "/" + std::to_string(frame)).parts;
    }
    throw std::runtime_error("Scenery sprite has no image on this map");
}
std::vector<std::array<int, 3>> Decorations::screenCommands(uint16_t frame, bool enabled) const {
    std::vector<std::array<int, 3>> result;
    if(!enabled) return result;
    unsigned phase = (frame & 31) >> 3;
    for(const auto& row : definitions.at("screen_commands")) {
        const unsigned base = row.at(2).get<unsigned>();
        if(base < screenOverlay.first || base >= screenOverlay.first + screenOverlay.count)
            throw std::runtime_error("Scenery screen command frame is outside the overlay range");
        const unsigned identity =
            screenOverlay.first + (base - screenOverlay.first + phase) % screenOverlay.count;
        result.push_back({ row.at(0).get<int>(), row.at(1).get<int>(), int(identity) });
    }
    return result;
}
}
