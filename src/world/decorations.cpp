#include "tt/original_decorations.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void OriginalFalling::begin(const Json& delays){
    if(delays.size()!=25)throw std::runtime_error("Invalid falling delays");
    for(unsigned i=0;i<25;++i){unsigned value=delays.at(i);if(value>60)throw std::runtime_error("Invalid falling delay");counts[i]=uint8_t(value);}
    active=true;displayMask=0;
}
bool OriginalFalling::step(){
    displayMask=0;if(!active)return false;bool sound=false;
    for(unsigned i=0;i<25;++i){auto& count=counts[i];if(!count)continue;
        if(count<=20)displayMask|=uint32_t(1)<<i;
        --count;if(count==19)sound=true;
    }
    if(!displayMask)active=false;
    return sound;
}
std::vector<std::array<int,3>> OriginalFalling::commands() const {
    std::vector<std::array<int,3>> result;
    for(unsigned i=0;i<25;++i)if(displayMask&(uint32_t(1)<<i))
        result.push_back({192+int(i%5)*32,224+int(i/5)*16,0x5d+int(counts[i])/4});
    return result;
}
Json OriginalFalling::snapshot() const {return {{"active",active},{"counts",counts},{"display_mask",displayMask}};}
void OriginalFalling::restore(const Json& state){
    auto read=[](const Json& v,unsigned max){if(!v.is_number_integer()||v.get<int64_t>()<0||v.get<uint64_t>()>max)throw std::runtime_error("Invalid falling save number");return v.get<unsigned>();};
    json_checks::fields(state,{"active","counts","display_mask"});
    OriginalFalling candidate;candidate.active=state.at("active").get<bool>();
    if(!state.at("counts").is_array()||state.at("counts").size()!=25)throw std::runtime_error("Invalid falling save shape");
    for(unsigned i=0;i<25;++i)candidate.counts[i]=uint8_t(read(state.at("counts").at(i),60));
    candidate.displayMask=read(state.at("display_mask"),(uint32_t(1)<<25)-1);
    if(!candidate.active&&candidate.displayMask)throw std::runtime_error("Inactive falling effect has visible particles");
    for(unsigned i=0;i<25;++i)if((candidate.displayMask&(uint32_t(1)<<i))&&candidate.counts[i]>19)
        throw std::runtime_error("Falling particle display disagrees with its clock");
    *this=std::move(candidate);
}
std::vector<std::array<int,3>> OriginalSceneSequence::commands() const {
    if(!enabled)return {};
    unsigned p=phase;
    if(!p)return {{224,248,0x4c},{320,248,0x54}};
    if(p<=16)return {{224,248,0x4d},{320,248,0x54}};
    if(p<=23)return {{224,248,0x4e},{256+int(p-17)*8,248,0x50},{320,248,0x54}};
    if(p<=28)return {{224,248,0x51},{320+int(p-24)*4,248,0x52}};
    if(p==29)return {{224,248,0x51},{336,248,0x53}};
    if(p==30)return {{224,248,0x4f},{336,248,0x53}};
    return {};
}
void OriginalSceneSequence::configure(bool active,unsigned start){
    if(start>30)throw std::runtime_error("Invalid scene sequence phase");
    enabled=active;phase=uint8_t(start);pendingFirstUpdate=active&&start>0&&start<29;
}
void OriginalSceneSequence::step(){
    if(!enabled)return;
    if(pendingFirstUpdate){pendingFirstUpdate=false;return;}
    if(phase>0&&phase<29)++phase;
}
Json OriginalSceneSequence::snapshot() const {return {{"enabled",enabled},{"phase",phase},{"pending_first_update",pendingFirstUpdate}};}
void OriginalSceneSequence::restore(const Json& state){
    json_checks::fields(state,{"enabled","phase","pending_first_update"});
    if(!state.at("enabled").is_boolean()||!state.at("pending_first_update").is_boolean())throw std::runtime_error("Invalid scene sequence switch");
    OriginalSceneSequence candidate;candidate.enabled=state.at("enabled").get<bool>();
    candidate.phase=uint8_t(json_checks::bounded(state.at("phase"),30));
    candidate.pendingFirstUpdate=state.at("pending_first_update").get<bool>();
    if(candidate.pendingFirstUpdate&&(!candidate.enabled||!candidate.phase||candidate.phase>=29))throw std::runtime_error("Invalid pending sequence update");
    *this=candidate;
}
OriginalDecorations::OriginalDecorations(const Content& content):definitions(ResourceBundle(content.root).json("original_decorations.json")){
    const ResourceBundle resources(content.root);
    if(definitions.at("schema")!=2)throw std::runtime_error("Unsupported scenery schema");
    const auto& objects=definitions.at("objects");
    if(!objects.is_array())throw std::runtime_error("Invalid scene objects");
    std::set<std::string> names;
    for(const auto& row:objects){
        json_checks::fields(row,{"name","map","x","y","frame"});
        const auto name=row.at("name").get<std::string>();
        if(name.empty()||name.size()>100||!names.insert(name).second)throw std::runtime_error("Invalid or duplicate scene object name");
        for(const auto* field:{"map","x","y","frame"})json_checks::bounded(row.at(field),65535);
        if(!definitions.at("frames").contains(std::to_string(row.at("frame").get<unsigned>())))throw std::runtime_error("Missing scene object frame");
    }
    for(const auto& rule:definitions.at("banks")){
        const auto source=rule.at("file").get<std::string>();if(banks.count(source))continue;
        unsigned size=rule.at("bytes");if(!size||size>16384||size%32)throw std::runtime_error("Invalid scenery bank length");
        const auto data=resources.bytes(source);
        if(data.size()!=size)throw std::runtime_error("Invalid scenery tile asset");
        banks.emplace(source,std::vector<uint8_t>(data.begin(),data.end()));
    }
}
std::vector<std::array<int,3>> OriginalDecorations::commands(unsigned map,uint16_t cameraX,uint16_t cameraY,const std::set<std::string>& visible) const {
    std::vector<std::array<int,3>> result;
    auto signedWord=[](uint16_t value){return value<32768?int(value):int(value)-65536;};
    for(const auto& row:definitions.at("objects")){
        if(!visible.count(row.at("name").get<std::string>())||row.at("map")!=map)continue;
        int x=signedWord(uint16_t(row.at("x").get<unsigned>()-cameraX+128)),y=signedWord(uint16_t(row.at("y").get<unsigned>()-cameraY+128));
        if(x<64||y<64||x>448||y>368)continue;
        unsigned frame=row.at("frame");if(!definitions.at("frames").contains(std::to_string(frame)))throw std::runtime_error("Unproven world scenery frame");
        result.push_back({x,y,int(frame)});
    }
    return result;
}
const Json& OriginalDecorations::object(const std::string& name) const {
    const auto& objects=definitions.at("objects");
    const auto found=std::find_if(objects.begin(),objects.end(),[&](const Json& row){return row.at("name")==name;});
    if(found==objects.end())throw std::runtime_error("Unknown scene object: "+name);
    return *found;
}
void OriginalDecorations::requireFrames(unsigned map,unsigned first,unsigned last) const {
    for(unsigned frame=first;frame<=last;++frame){
        for(const auto& part:definitions.at("frames").at(std::to_string(frame))){
            const unsigned tile=part.at("attribute").get<unsigned>()&2047;
            const unsigned tiles=(part.at("width").get<unsigned>()/8)*(part.at("height").get<unsigned>()/8);
            if(!tiles)throw std::runtime_error("Invalid scenery frame dimensions");
            pixel(map,tile,0,0);
            pixel(map,tile+tiles-1,0,0);
        }
    }
}
unsigned OriginalDecorations::pixel(unsigned map,unsigned tile,unsigned x,unsigned y) const {
    for(const auto& rule:definitions.at("banks")){
        if(rule.contains("map")?rule.at("map")!=map:rule.at("group")!=map/256)continue;
        unsigned first=rule.at("first_tile");const auto& bank=banks.at(rule.at("file").get<std::string>());
        if(tile<first||(tile-first)*32+32>bank.size())throw std::runtime_error("Scenery sprite exceeds its map tile bank");
        unsigned value=bank.at((tile-first)*32+(y&7)*4+(x&7)/2);return (x&1)?value&15:value>>4;
    }
    throw std::runtime_error("Scenery sprite has no map tile bank");
}
std::vector<std::array<int,3>> OriginalDecorations::screenCommands(uint16_t frame,bool enabled) const {
    std::vector<std::array<int,3>> result;if(!enabled)return result;
    unsigned phase=(frame&31)>>3;
    for(const auto& row:definitions.at("screen_commands")){
        unsigned identity=row.at(2).get<unsigned>()+phase;if(identity>0x42)identity-=4;
        result.push_back({row.at(0).get<int>(),row.at(1).get<int>(),int(identity)});
    }
    return result;
}
}
