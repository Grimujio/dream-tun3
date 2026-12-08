#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
namespace tt {
fs::path WorldSaveSlots::path(unsigned slot) const {
    if(slot >= 3) throw std::out_of_range("Save slot outside range");
    return directory / ("slot" + std::to_string(slot + 1) + ".json");
}
void WorldSaveSlots::save(unsigned slot, const WorldSession& world) const { world.saveFile(path(slot)); }
std::unique_ptr<WorldSession> WorldSaveSlots::load(unsigned slot, bool emptyStartsNewGame) const {
    const auto file = path(slot);
    if(emptyStartsNewGame) {
        std::error_code ec;
        const bool exists = fs::exists(file, ec);
        if(ec) throw SaveError(SaveFailure::Read, file, ec.message());
        if(!exists) {
            auto world = std::make_unique<WorldSession>(content);
            world->newGame();
            return world;
        }
    }
    return WorldSession::fromSave(content, file);
}
std::array<RecordPreview, 3> WorldSaveSlots::previews() const {
    std::array<RecordPreview, 3> result{};
    const auto catalog = content.combatCatalog();
    for(unsigned slot = 0; slot < 3; ++slot) {
        try {
            const auto file = path(slot);
            const auto state = readSaveState(file, worldSaveEnvelope);
            const auto version = state.contains("version") ? json_checks::bounded(state.at("version"), worldSaveVersion)
                                                           : oldestWorldSaveVersion;
            if(state.at("format") != "tunshi.world" || version < oldestWorldSaveVersion) continue;
            RecordPreview preview;
            preview.playthrough =
                unsigned(state.contains("playthrough") ? json_checks::positive(state.at("playthrough"), 5) : 1);
            preview.frames = uint32_t(state.at("field").contains("frame")
                                          ? json_checks::bounded(state.at("field").at("frame"), 0xffffffff)
                                          : 0);
            const auto& formation = state.at("party").at("formation");
            if(!formation.is_array() || formation.empty()) continue;
            const auto partyRoles = content.storyEvents().at("party_roles");
            if(!partyRoles.is_array() || formation.size() > partyRoles.size()) continue;
            preview.valid = true;
            for(size_t i = 0; i < formation.size() && preview.valid; ++i) {
                const auto id = unsigned(json_checks::bounded(formation.at(i), 255));
                if(id && !catalog->characters.contains(id)) preview.valid = false;
                if(i < preview.party.size()) preview.party[i] = id;
            }
            if(preview.valid) result[slot] = preview;
        } catch(const SaveError&) {
        } // A missing or unreadable slot leaves its preview empty.
        catch(const Json::exception&) {
        } // The preview uses only validated persisted fields.
        catch(const json_checks::InvalidValue&) {}
    }
    return result;
}
}
