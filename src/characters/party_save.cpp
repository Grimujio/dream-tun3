#include "tt/characters/party_roster.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/core/save_file.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <fstream>
#include <stdexcept>

namespace tt {
namespace {
using json_checks::bounded;
using json_checks::requiredFields;
std::set<CharacterId> identities(const Json& array, size_t capacity) {
    if(!array.is_array() || array.size() > capacity) throw std::runtime_error("Invalid party identity list");
    std::set<CharacterId> result;
    for(const auto& value:array){
        const unsigned id = unsigned(bounded(value, UINT32_MAX));
        if(!id || !result.insert(id).second)throw std::runtime_error("Zero or duplicate party identity");
    }
    return result;
}
}

Json PartyRoster::encode() const {
    Json records=Json::array();
    for(const auto& entry:state.records)records.push_back(entry.second);
    return { { "format", "tunshi.party" },
             { "version", 4 },
             { "content", { { "bundle", rules->bundleIdentity() } } },
             { "records", records },
             { "formation", state.formation },
             { "barracks", state.barracks },
             { "rear", state.rear } };
}
void PartyRoster::decode(const Json& document){
    requiredFields(document, { "format", "version", "records", "formation", "rear" });
    if(document.at("format")!="tunshi.party" || bounded(document.at("version"),0xffffffff)!=4)
        throw std::runtime_error("Unsupported party save format/version");
    if(document.contains("content")) {
        const auto& content = document.at("content");
        requiredFields(content, { "bundle" });
        if(!content.at("bundle").is_string()) throw std::runtime_error("Invalid party content label");
    }
    const auto& records=document.at("records");
    if(!records.is_array() || records.size() > rules->characterCatalog().entries().size())
        throw std::runtime_error("Invalid party record table");
    PartySnapshot candidate;
    for(const auto& value:records){
        auto record=decodeCharacterRecord(value);
        if(record.hp > record.maxHp) throw std::runtime_error("Character HP exceeds saved maximum");
        record.equipmentHp = rules->equipmentStats(record).maxHp;
        const auto attributes = rules->characterDefinition(record.id).growth.at(record.level);
        record.maxHp = checkedAdd(checkedAdd(attributes.maxHp, record.bonusHp), record.equipmentHp);
        if(record.hp > record.maxHp) record.hp = record.maxHp;
        // The one tolerant read path: records saved before magic defense existed take it from the curve.
        if(!value.contains("magic_defense")) record.magicDefense = attributes.magicDefense;
        const unsigned id=record.id;
        if(!candidate.records.emplace(id,std::move(record)).second)throw std::runtime_error("Duplicate party character record");
    }
    candidate.rear = identities(document.at("rear"), capacity);
    const auto& formation=document.at("formation");
    if(!formation.is_array() || formation.size() > capacity)
        throw std::runtime_error("Party save formation capacity mismatch");
    // The ordered formation is a prefix: omitted trailing seats are empty.
    // This keeps one tolerant decode path for older, shorter formations.
    candidate.formation.assign(capacity, 0);
    for(size_t slot = 0; slot < formation.size(); ++slot)
        candidate.formation[slot] = unsigned(bounded(formation[slot], UINT32_MAX));
    candidate.barracks.assign(barracksSlots, 0);
    if(document.contains("barracks")) {
        const auto& barracks = document.at("barracks");
        if(!barracks.is_array() || barracks.size() > barracksSlots)
            throw std::runtime_error("Party save barracks capacity mismatch");
        for(size_t slot = 0; slot < barracks.size(); ++slot)
            candidate.barracks[slot] = unsigned(bounded(barracks[slot], UINT32_MAX));
    } else {
        // Tolerant decode for older saves: move any overflow formation seats (>= partyCapacity) into barracks.
        for(size_t slot = partyCapacity; slot < candidate.formation.size(); ++slot) {
            const auto id = candidate.formation[slot];
            if(!id) continue;
            candidate.formation[slot] = 0;
            candidate.rear.erase(id);
            const auto empty = std::find(candidate.barracks.begin(), candidate.barracks.end(), CharacterId(0));
            if(empty != candidate.barracks.end()) *empty = id;
        }
    }
    restore(std::move(candidate));
}
void PartyRoster::saveFile(const fs::path& file) const {
    writeCheckedJson(file,"tunshi-party",rules->bundleIdentity(),encode());
}
void PartyRoster::loadFile(const fs::path& file){
    const auto envelope=readSaveEnvelope(file);
    decode(checkedSaveState(envelope,"tunshi-party"));
}
}
