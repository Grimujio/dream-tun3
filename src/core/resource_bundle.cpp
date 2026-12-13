#include "tt/core/resource_bundle.hpp"
#include <array>
#include <fstream>
#include <limits>
#include <mutex>
#include <stdexcept>

namespace tt {
struct ResourceBundleData {
    fs::path root;
    Json files;
    std::string contentId;
    mutable std::mutex cacheMutex;
    mutable std::map<std::string,std::shared_ptr<const std::string>> byteData;
    mutable std::map<std::string,std::shared_ptr<const Json>> decoded;
    mutable std::mutex sceneBodyMutex;
    mutable std::map<std::string, std::shared_ptr<const SceneBody>> sceneBodies;
    mutable ResourceBundleStats stats;
};
namespace {
uint32_t rotate(uint32_t value,unsigned bits){return (value>>bits)|(value<<(32-bits));}
bool hashString(const Json& value){
    if(!value.is_string())return false;
    const auto& text=value.get_ref<const std::string&>();
    return text.size()==64 && text.find_first_not_of("0123456789abcdef")==std::string::npos;
}
bool resourceName(const std::string& name){
    if(name.empty() || name.front() == '/' || name.back() == '/' || name.find("//") != std::string::npos ||
       name.find_first_of("\\:") != std::string::npos || name.find('\0') != std::string::npos)
        return false;
    const auto path=fs::u8path(name);
    if(path.is_absolute() || path.has_root_path() || path.generic_u8string()!=name)return false;
    for(const auto& part:path)if(part.empty() || part=="." || part=="..")return false;
    return true;
}
ResourceError resourceFailure(const ResourceBundleData& data,const std::string& name,const std::string& reason){
    return ResourceError("Resource "+name+" in "+data.root.u8string()+": "+reason);
}
void requireDeclared(const ResourceBundleData& data,const std::string& name){
    if(!resourceName(name)||!data.files.contains(name))throw resourceFailure(data,name,"Not declared in the bundle");
}
fs::path resolvePath(const ResourceBundleData& data,const std::string& name){
    std::error_code ec;
    const auto path=fs::canonical(data.root/fs::u8path(name),ec);
    if(ec)throw resourceFailure(data,name,"Cannot locate file ("+ec.message()+")");
    const auto relative=path.lexically_relative(data.root);
    if(relative.empty() || *relative.begin()=="..")throw resourceFailure(data,name,"File escapes the bundle");
    return path;
}
std::shared_ptr<const std::string> loadBytesUnlocked(const ResourceBundleData& data,const std::string& name){
    if(const auto found=data.byteData.find(name);found!=data.byteData.end())return found->second;
    const auto& entry=data.files.at(name);
    const auto size=entry.at("bytes").get<uint64_t>();
    const auto path=resolvePath(data,name);
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input || size>std::numeric_limits<size_t>::max() || size>uint64_t(std::numeric_limits<std::streamsize>::max())
       || input.tellg()!=std::streamoff(size))throw resourceFailure(data,name,"File cannot be read or has the wrong size");
    std::string bytes(size,'\0');input.seekg(0);
    if(size)input.read(bytes.data(),std::streamsize(size));
    ++data.stats.fileReads;
    ++data.stats.checksums;
    data.stats.bytesRead += size;
    if(!input || sha256(bytes)!=entry.at("sha256"))throw resourceFailure(data,name,"Checksum mismatch");
    auto result=std::make_shared<const std::string>(std::move(bytes));
    data.byteData.emplace(name,result);
    return result;
}
}

std::string sha256(std::string_view bytes){
    constexpr std::array<uint32_t,64> constants={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    std::array<uint32_t,8> hash={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    std::vector<uint8_t> data(bytes.begin(),bytes.end());
    const auto bits=uint64_t(bytes.size())*8;
    data.push_back(0x80);
    while(data.size()%64!=56)data.push_back(0);
    for(int shift=56;shift>=0;shift-=8)data.push_back(uint8_t(bits>>shift));
    for(size_t start=0;start<data.size();start+=64){
        std::array<uint32_t,64> words{};
        for(unsigned i=0;i<16;++i)for(unsigned j=0;j<4;++j)words[i]=(words[i]<<8)|data[start+i*4+j];
        for(unsigned i=16;i<64;++i){
            const auto a=words[i-15],b=words[i-2];
            words[i]=words[i-16]+(rotate(a,7)^rotate(a,18)^(a>>3))+words[i-7]+(rotate(b,17)^rotate(b,19)^(b>>10));
        }
        auto a=hash[0],b=hash[1],c=hash[2],d=hash[3],e=hash[4],f=hash[5],g=hash[6],h=hash[7];
        for(unsigned i=0;i<64;++i){
            const auto first=h+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^(~e&g))+constants[i]+words[i];
            const auto second=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
            h=g;g=f;f=e;e=d+first;d=c;c=b;b=a;a=first+second;
        }
        hash[0]+=a;hash[1]+=b;hash[2]+=c;hash[3]+=d;hash[4]+=e;hash[5]+=f;hash[6]+=g;hash[7]+=h;
    }
    constexpr char digits[]="0123456789abcdef";
    std::string result;
    for(auto word:hash)for(int shift=28;shift>=0;shift-=4)result.push_back(digits[(word>>shift)&15]);
    return result;
}

ResourceBundle::ResourceBundle(const fs::path& directory){
    auto candidate=std::make_shared<ResourceBundleData>();
    auto& root=candidate->root;auto& files=candidate->files;auto& contentId=candidate->contentId;
    std::error_code ec;
    root=fs::canonical(directory,ec);
    if(ec)throw ResourceError("Resource directory "+directory.u8string()+": "+ec.message());
    constexpr auto manifestName="build-manifest.json";
    try{
        const auto manifest=readJson(root/manifestName);
        if(!manifest.contains("schema") || !manifest["schema"].is_number_integer() || manifest["schema"]!=3
           || !manifest.contains("format") || manifest["format"]!="tunshi-resource-pack")
            throw std::runtime_error("Unsupported resource pack format or version");
        if(!manifest.at("files").is_object() || !manifest.at("inputs").is_object()
           || !hashString(manifest.at("content_id")) || !hashString(manifest.at("source_id")))
            throw std::runtime_error("Invalid resource manifest schema");
        files=manifest.at("files");contentId=manifest.at("content_id");
        // Match Python's sorted, compact, ASCII-escaped manifest fingerprints.
        if(sha256(files.dump(-1,' ',true))!=contentId
           || sha256(manifest.at("inputs").dump(-1,' ',true))!=manifest.at("source_id"))
            throw std::runtime_error("Resource manifest identity mismatch");
        for(const auto& entry:files.items()){
            if(!resourceName(entry.key()) || entry.key()=="build-manifest.json"
               || !entry.value().at("bytes").is_number_unsigned() || !hashString(entry.value().at("sha256")))
                throw std::runtime_error("Invalid resource manifest entry: "+entry.key());
        }
    }catch(const Json::exception& error){
        throw resourceFailure(*candidate,manifestName,error.what());
    }catch(const std::runtime_error& error){
        throw resourceFailure(*candidate,manifestName,error.what());
    }
    data=std::move(candidate);
}
ResourceBundle::ResourceBundle(const Content& content):data(content.resourceData){
    if(!data)throw std::runtime_error("Content resource context is not initialized");
}
bool ResourceBundle::contains(const std::string& name) const {return data->files.contains(name);}
const std::string& ResourceBundle::identity() const {return data->contentId;}

const std::string& ResourceBundle::bytes(const std::string& name) const {
    return *byteData(name);
}
std::shared_ptr<const std::string> ResourceBundle::byteData(const std::string& name) const {
    requireDeclared(*data,name);
    std::lock_guard<std::mutex> lock(data->cacheMutex);
    return loadBytesUnlocked(*data,name);
}
const Json& ResourceBundle::json(const std::string& name) const {
    return *jsonDocument(name);
}
std::shared_ptr<const Json> ResourceBundle::jsonDocument(const std::string& name) const {
    try{
        requireDeclared(*data,name);
        std::lock_guard<std::mutex> lock(data->cacheMutex);
        if(const auto found=data->decoded.find(name);found!=data->decoded.end())return found->second;
        const auto raw=loadBytesUnlocked(*data,name);
        ++data->stats.jsonDecodes;
        auto parsed=std::make_shared<const Json>(Json::parse(*raw));
        data->decoded.emplace(name,parsed);
        return parsed;
    }
    catch(const Json::exception& error){throw resourceFailure(*data,name,error.what());}
}
std::shared_ptr<const SceneBody> ResourceBundle::sceneBody(const std::string& name, SceneBodyDecoder decode) const {
    const std::lock_guard<std::mutex> lock(data->sceneBodyMutex);
    if(const auto found = data->sceneBodies.find(name); found != data->sceneBodies.end()) return found->second;
    auto body = decode(*this, name);
    data->sceneBodies.emplace(name, body);
    {
        const std::lock_guard<std::mutex> statsLock(data->cacheMutex);
        ++data->stats.sceneBodyDecodes;
    }
    return body;
}
ResourceBundleStats ResourceBundle::statistics() const {
    std::lock_guard<std::mutex> lock(data->cacheMutex);
    return data->stats;
}
}
