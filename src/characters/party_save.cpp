#include "tt/characters/party_roster.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/core/save_file.hpp"
#include <fstream>
#include <stdexcept>

namespace tt {
namespace {
using json_checks::bounded;
using json_checks::fields;
std::set<CharacterId> identities(const Json& array){
    if(!array.is_array() || array.size()>255)throw std::runtime_error("Invalid party identity list");
    std::set<CharacterId> result;
    for(const auto& value:array){
        const unsigned id=unsigned(bounded(value,255));
        if(!id || !result.insert(id).second)throw std::runtime_error("Zero or duplicate party identity");
    }
    return result;
}
}

Json PartyRoster::encode() const {
    Json records=Json::array();
    for(const auto& entry:state.records)records.push_back(entry.second);
    return {{"format","tunshi.party"},{"version",2},
        {"content",{{"bundle",rules->bundleIdentity()}}},
        {"records",records},{"owned",state.owned},{"formation",state.formation},{"rear",state.rear}};
}
void PartyRoster::decode(const Json& document){
    fields(document,{"format","version","content","records","owned","formation","rear"});
    if(document.at("format")!="tunshi.party" || bounded(document.at("version"),0xffffffff)!=2)
        throw std::runtime_error("Unsupported party save format/version");
    const auto& content=document.at("content");
    fields(content,{"bundle"});
    if(content.at("bundle")!=rules->bundleIdentity())throw std::runtime_error("Party save content mismatch");
    const auto& records=document.at("records");
    if(!records.is_array() || records.size()>255)throw std::runtime_error("Invalid party record table");
    PartySnapshot candidate;
    for(const auto& value:records){
        auto record=decodeCharacterRecord(value);
        const unsigned id=record.id;
        if(!candidate.records.emplace(id,std::move(record)).second)throw std::runtime_error("Duplicate party character record");
    }
    candidate.owned=identities(document.at("owned"));
    candidate.rear=identities(document.at("rear"));
    const auto& formation=document.at("formation");
    if(!formation.is_array() || formation.size()!=formationCapacity)throw std::runtime_error("Party save formation capacity mismatch");
    for(size_t slot=0;slot<formationCapacity;++slot)candidate.formation[slot]=unsigned(bounded(formation[slot],255));
    restore(std::move(candidate));
}
void PartyRoster::saveFile(const fs::path& file) const {
    writeCheckedJson(file,"tunshi-party",rules->bundleIdentity(),encode());
}
void PartyRoster::loadFile(const fs::path& file){
    const auto envelope=readSaveEnvelope(file);
    fields(envelope,{"format","version","campaign","crc32","state"});
    if(envelope.at("format")!="tunshi-party" || bounded(envelope.at("version"),0xffffffff)!=1
       || envelope.at("campaign")!=rules->bundleIdentity())
        throw std::runtime_error("Unsupported party save envelope");
    const auto& document=envelope.at("state");
    if(bounded(envelope.at("crc32"),0xffffffff)!=checksum32(document.dump()))
        throw std::runtime_error("Party save checksum mismatch");
    decode(document);
}
}
