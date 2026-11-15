#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include <fstream>
#include <set>

namespace tt {
Json readSaveEnvelope(const fs::path& file){
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    if(!input)throw std::runtime_error("Cannot open save");
    const auto size=input.tellg();if(size<=0||size>4*1024*1024)throw std::runtime_error("Save file outside size limit");
    std::string bytes(size_t(size),'\0');input.seekg(0);input.read(bytes.data(),std::streamsize(bytes.size()));
    if(!input||input.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Save changed while reading");
    std::vector<std::set<std::string>> objects;
    auto callback=[&](int depth,Json::parse_event_t event,Json& value){
        if(depth>64)throw std::runtime_error("Save nesting limit exceeded");
        if(event==Json::parse_event_t::object_start)objects.emplace_back();
        else if(event==Json::parse_event_t::object_end)objects.pop_back();
        else if(event==Json::parse_event_t::key&&!objects.back().insert(value.get<std::string>()).second)throw std::runtime_error("Duplicate JSON key in save");
        return true;
    };
    return Json::parse(bytes,callback);
}
Json checkedSaveState(const Json& envelope,const std::string& format,const std::string& identity){
    using json_checks::bounded;
    json_checks::fields(envelope,{"format","version","campaign","crc32","state"});
    if(envelope.at("format")!=format||bounded(envelope.at("version"),0xffffffff)!=1||envelope.at("campaign")!=identity)
        throw std::runtime_error("Unsupported save format or content identity");
    const auto& state=envelope.at("state");
    if(bounded(envelope.at("crc32"),0xffffffff)!=checksum32(state.dump()))throw std::runtime_error("Save checksum mismatch");
    return state;
}
}
