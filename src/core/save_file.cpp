#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
#include <fstream>
#include <set>

namespace tt {
SaveError::SaveError(SaveFailure reason,const fs::path& file,const std::string& detail)
    :std::runtime_error(file.u8string()+": "+detail),failure(reason),message(detail){}

Json readSaveEnvelope(const fs::path& file){
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    if(!input)throw SaveError(SaveFailure::Read,file,"Cannot open save");
    const auto size=input.tellg();if(size<=0||size>4*1024*1024)throw SaveError(SaveFailure::InvalidData,file,"Save file outside size limit");
    std::string bytes(size_t(size),'\0');input.seekg(0);input.read(bytes.data(),std::streamsize(bytes.size()));
    if(!input||input.peek()!=std::char_traits<char>::eof())throw SaveError(SaveFailure::Read,file,"Save changed while reading");
    std::vector<std::set<std::string>> objects;
    auto callback=[&](int depth,Json::parse_event_t event,Json& value){
        if(depth>64)throw SaveError(SaveFailure::InvalidData,file,"Save nesting limit exceeded");
        if(event==Json::parse_event_t::object_start)objects.emplace_back();
        else if(event==Json::parse_event_t::object_end)objects.pop_back();
        else if(event==Json::parse_event_t::key&&!objects.back().insert(value.get<std::string>()).second)throw SaveError(SaveFailure::InvalidData,file,"Duplicate JSON key in save");
        return true;
    };
    try{return Json::parse(bytes,callback);}
    catch(const Json::exception& error){throw SaveError(SaveFailure::InvalidData,file,error.what());}
}
namespace {
void requireBuildMetadata(const Json& build) {
    json_checks::fields(build, { "revision", "branch", "version" });
    for(const char* key : { "revision", "branch", "version" })
        if(!build.at(key).is_string() || build.at(key).get<std::string>().empty())
            throw std::runtime_error("Invalid save build metadata");
}
}
Json checkedSaveState(const Json& envelope,const std::string& format){
    using json_checks::bounded;
    if(!envelope.is_object()) throw std::runtime_error("Save envelope must be an object");
    const auto version = bounded(envelope.at("version"), 0xffffffff);
    if(version != 1 && version != 2) throw std::runtime_error("Unsupported save format/version");
    if(version == 1)
        json_checks::fields(envelope, { "format", "version", "campaign", "crc32", "state" });
    else
        json_checks::fields(envelope, { "format", "version", "campaign", "crc32", "state", "saved_at", "build" });
    if(envelope.at("format") != format || !envelope.at("campaign").is_string())
        throw std::runtime_error("Unsupported save format/version");
    if(version == 2) {
        bounded(envelope.at("saved_at"), UINT64_MAX);
        requireBuildMetadata(envelope.at("build"));
    }
    const auto& state=envelope.at("state");
    if(bounded(envelope.at("crc32"),0xffffffff)!=checksum32(state.dump()))throw std::runtime_error("Save checksum mismatch");
    return state;
}
Json readSaveState(const fs::path& file,const std::string& format){
    const auto envelope=readSaveEnvelope(file);
    try{return checkedSaveState(envelope,format);}
    catch(const Json::exception& error){throw SaveError(SaveFailure::InvalidData,file,error.what());}
    catch(const std::runtime_error& error){throw SaveError(SaveFailure::InvalidData,file,error.what());}
}
}
