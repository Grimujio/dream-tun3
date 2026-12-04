#include "tt/core/content.hpp"
#include "tt/core/save_file.hpp"
#include "build_info.hpp"
#include <ctime>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#endif
namespace tt {
uint32_t checksum32(const std::string& data) {
    uint32_t crc=~0u;
    for(unsigned char c:data){crc^=c;for(int i=0;i<8;++i)crc=(crc>>1)^(0xedb88320u&uint32_t(-int(crc&1)));}
    return ~crc;
}
void writeCheckedJson(const fs::path& file,const std::string& format,const std::string& identity,const Json& state) {
    Json envelope = {
        { "format", format },
        { "version", 2 },
        { "campaign", identity },
        { "crc32", checksum32(state.dump()) },
        { "state", state },
        { "saved_at", uint64_t(std::time(nullptr)) },
        { "build", { { "revision", build::revision }, { "branch", build::branch }, { "version", build::version } } },
    };
    if(!file.parent_path().empty()){
        std::error_code ec;
        fs::create_directories(file.parent_path(),ec);
        if(ec)throw SaveError(SaveFailure::Write,file,"Cannot create save directory: "+ec.message());
    }
    fs::path temp=file;temp+=".tmp";
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        if(!out)throw SaveError(SaveFailure::Write,file,"Cannot create save");
        out<<envelope.dump(2);out.close();
        if(!out)throw SaveError(SaveFailure::Write,file,"Save write failed");
    }
#ifdef _WIN32
    if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw SaveError(SaveFailure::Write,file,"Atomic save replacement failed");
#else
    if(std::rename(temp.c_str(),file.c_str())!=0)throw SaveError(SaveFailure::Write,file,"Atomic save replacement failed");
#endif
}
Json readCheckedJson(const fs::path& file,const std::string& format,const std::string& identity) {
    const auto envelope=readSaveEnvelope(file);
    const auto state=checkedSaveState(envelope,format);
    if(envelope.at("campaign")!=identity)throw std::runtime_error("Checked JSON identity mismatch");
    return state;
}
}
