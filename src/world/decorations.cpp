#include "tt/world/decorations.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void OriginalFalling::begin(const Json& delays) {
    if(delays.size() != 25) throw std::runtime_error("Invalid falling delays");
    for(unsigned i = 0; i < 25; ++i) {
        unsigned value = delays.at(i);
        if(value > 60) throw std::runtime_error("Invalid falling delay");
        counts[i] = uint8_t(value);
    }
    active = true;
    displayMask = 0;
}
bool OriginalFalling::step() {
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
std::vector<std::array<int, 3>> OriginalFalling::commands() const {
    std::vector<std::array<int, 3>> result;
    for(unsigned i = 0; i < 25; ++i)
        if(displayMask & (uint32_t(1) << i))
            result.push_back({ 192 + int(i % 5) * 32, 224 + int(i / 5) * 16, 0x5d + int(counts[i]) / 4 });
    return result;
}
Json OriginalFalling::snapshot() const {
    return { { "active", active }, { "counts", counts }, { "display_mask", displayMask } };
}
void OriginalFalling::restore(const Json& state) {
    auto read = [](const Json& v, unsigned max) {
        if(!v.is_number_integer() || v.get<int64_t>() < 0 || v.get<uint64_t>() > max)
            throw std::runtime_error("Invalid falling save number");
        return v.get<unsigned>();
    };
    json_checks::fields(state, { "active", "counts", "display_mask" });
    OriginalFalling candidate;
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
std::vector<std::array<int, 3>> OriginalSceneSequence::commands() const {
    if(!enabled) return {};
    unsigned p = phase;
    if(!p) return { { 224, 248, 0x4c }, { 320, 248, 0x54 } };
    if(p <= 16) return { { 224, 248, 0x4d }, { 320, 248, 0x54 } };
    if(p <= 23) return { { 224, 248, 0x4e }, { 256 + int(p - 17) * 8, 248, 0x50 }, { 320, 248, 0x54 } };
    if(p <= 28) return { { 224, 248, 0x51 }, { 320 + int(p - 24) * 4, 248, 0x52 } };
    if(p == 29) return { { 224, 248, 0x51 }, { 336, 248, 0x53 } };
    if(p == 30) return { { 224, 248, 0x4f }, { 336, 248, 0x53 } };
    return {};
}
void OriginalSceneSequence::configure(bool active, unsigned start) {
    if(start > 30) throw std::runtime_error("Invalid scene sequence phase");
    enabled = active;
    phase = uint8_t(start);
    pendingFirstUpdate = active && start > 0 && start < 29;
}
void OriginalSceneSequence::step() {
    if(!enabled) return;
    if(pendingFirstUpdate) {
        pendingFirstUpdate = false;
        return;
    }
    if(phase > 0 && phase < 29) ++phase;
}
Json OriginalSceneSequence::snapshot() const {
    return { { "enabled", enabled }, { "phase", phase }, { "pending_first_update", pendingFirstUpdate } };
}
void OriginalSceneSequence::restore(const Json& state) {
    json_checks::fields(state, { "enabled", "phase", "pending_first_update" });
    if(!state.at("enabled").is_boolean() || !state.at("pending_first_update").is_boolean())
        throw std::runtime_error("Invalid scene sequence switch");
    OriginalSceneSequence candidate;
    candidate.enabled = state.at("enabled").get<bool>();
    candidate.phase = uint8_t(json_checks::bounded(state.at("phase"), 30));
    candidate.pendingFirstUpdate = state.at("pending_first_update").get<bool>();
    if(candidate.pendingFirstUpdate && (!candidate.enabled || !candidate.phase || candidate.phase >= 29))
        throw std::runtime_error("Invalid pending sequence update");
    *this = candidate;
}
OriginalDecorations::OriginalDecorations(const Content& content)
    : definitions(ResourceBundle(content).json("original_decorations.json")), content(content) {
    if(definitions.at("schema") != 3) throw std::runtime_error("Unsupported scenery schema");
    sprites.emplace(*content.characterResources(), definitions.at("sprites").get<std::string>());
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
std::vector<std::array<int, 3>> OriginalDecorations::commands(unsigned map, uint16_t cameraX, uint16_t cameraY,
                                                              const std::set<std::string>& visible) const {
    std::vector<std::array<int, 3>> result;
    auto signedWord = [](uint16_t value) { return value < 32768 ? int(value) : int(value) - 65536; };
    for(const auto& row : definitions.at("objects")) {
        if(!visible.count(row.at("name").get<std::string>()) || row.at("map") != map) continue;
        int x = signedWord(uint16_t(row.at("x").get<unsigned>() - cameraX + oamOrigin)),
            y = signedWord(uint16_t(row.at("y").get<unsigned>() - cameraY + oamOrigin));
        if(x < 64 || y < 64 || x > 448 || y > 368) continue;
        result.push_back({ x, y, int(row.at("frame").get<unsigned>()) });
    }
    return result;
}
const Json& OriginalDecorations::object(const std::string& name) const {
    const auto& objects = definitions.at("objects");
    const auto found =
        std::find_if(objects.begin(), objects.end(), [&](const Json& row) { return row.at("name") == name; });
    if(found == objects.end()) throw std::runtime_error("Unknown scene object: " + name);
    return *found;
}
void OriginalDecorations::requireFrames(unsigned map, unsigned first, unsigned last) const {
    for(unsigned frame = first; frame <= last; ++frame) parts(map, frame);
}
const std::vector<SpritePart>& OriginalDecorations::parts(unsigned map, unsigned frame) const {
    for(const auto& bank : banks) {
        const bool here = bank.group ? *bank.group == content.mapRegion(uint16_t(map))
                                     : std::find(bank.maps.begin(), bank.maps.end(), map) != bank.maps.end();
        if(!here) continue;
        if(std::find(bank.frames.begin(), bank.frames.end(), frame) == bank.frames.end()) break;
        return sprites->frame(bank.name + "/" + std::to_string(frame)).parts;
    }
    throw std::runtime_error("Scenery sprite has no image on this map");
}
std::vector<std::array<int, 3>> OriginalDecorations::screenCommands(uint16_t frame, bool enabled) const {
    std::vector<std::array<int, 3>> result;
    if(!enabled) return result;
    unsigned phase = (frame & 31) >> 3;
    for(const auto& row : definitions.at("screen_commands")) {
        unsigned identity = row.at(2).get<unsigned>() + phase;
        if(identity > 0x42) identity -= 4;
        result.push_back({ row.at(0).get<int>(), row.at(1).get<int>(), int(identity) });
    }
    return result;
}
}
