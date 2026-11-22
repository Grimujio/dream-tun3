#include "tt/original_pcm.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <stdexcept>
namespace tt {
OriginalPcm::OriginalPcm(const ResourceBundle& resources){
    constexpr auto name="original_pcm.json";
    using json_checks::bounded;
    try{
        const auto& metadata=resources.json(name);
        const auto& samples=metadata.at("samples");
        if(metadata.at("schema")!=2||metadata.contains("source_rom_sha256")||metadata.at("z80_clock")!=3579545
           ||!samples.is_array()||samples.empty()||samples.size()>127)
            throw std::runtime_error("Invalid PCM declaration");
        clips.reserve(samples.size());
        for(const auto& entry:samples){
            const auto id=clips.size()+1;
            const auto path=fs::u8path(entry.at("file").get<std::string>());
            if(path.is_absolute()||path.parent_path()!=fs::path("assets/pcm"))
                throw std::runtime_error("Sample "+std::to_string(id)+": invalid asset path");
            const auto length=bounded(entry.at("length"),65535);
            const auto delay=bounded(entry.at("delay"),255);
            if(entry.at("id")!=id||!length||!delay||bounded(entry.at("next_code"),255))
                throw std::runtime_error("Sample "+std::to_string(id)+": invalid descriptor");
            const auto& data=resources.bytes(path.generic_u8string());
            if(data.size()!=length)
                throw std::runtime_error("Sample "+std::to_string(id)+": asset length mismatch");
            clips.push_back({std::vector<uint8_t>(data.begin(),data.end()),unsigned(delay),0});
        }
    }catch(const ResourceError&){throw;}
    catch(const Json::exception& error){throw ResourceError(std::string(name)+": "+error.what());}
    catch(const std::runtime_error& error){throw ResourceError(std::string(name)+": "+error.what());}
    reset();
}
bool OriginalPcm::supportsCode(unsigned code) const {
    return !code||(code<=255&&(code&127)!=0&&(code&127)<=clips.size());
}
void OriginalPcm::reset(){phase=Phase::Poll;now=emitted=0;nextTick=46;pending=parameter=latchedCode=clip=index=volume=0;active=priority=false;dac=nextDac=128;}
void OriginalPcm::request(unsigned code,unsigned attenuation){
    if(!supportsCode(code)||attenuation>4)throw std::runtime_error("Invalid PCM request");
    pending=code;parameter=attenuation;
}
void OriginalPcm::request(unsigned code){
    if(!supportsCode(code))throw std::runtime_error("Invalid PCM request");
    pending=code;
}
void OriginalPcm::setAttenuation(unsigned attenuation){
    if(attenuation>4)throw std::runtime_error("Invalid PCM attenuation");
    parameter=attenuation;
}
void OriginalPcm::advanceTo(uint64_t cycle,std::vector<DacWrite>* writes){
    if(cycle<now)throw std::runtime_error("PCM time moved backward");
    while(nextTick<=cycle){now=nextTick;
        switch(phase){
        case Phase::Poll:
            // 0034 tests the internal priority flag. External request reads
            // occur later:003B bit7 at+48, or004B first code at+42.
            phase=priority?Phase::PriorityCheck:Phase::Check;nextTick+=priority?48:42;
            break;
        case Phase::PriorityCheck:
            if(pending&128){phase=Phase::Check;nextTick+=24;}
            else{phase=Phase::Sample;nextTick+=71;}
            break;
        case Phase::Check:
            if(!active&&!pending){nextTick+=42;break;}
            phase=Phase::ReadCode;nextTick+=42;
            break;
        case Phase::ReadCode:
            // 0054 reads code again after the initial code/status test. A
            // request arriving between these two reads is visible here.
            latchedCode=pending;
            if(!latchedCode){phase=Phase::Sample;nextTick+=15;}
            else{phase=Phase::Start;nextTick+=31;}
            break;
        case Phase::Start:
            // 005B clears the mailbox after latching the code, even if a
            // newer request replaced it during the intervening instructions.
            clip=(latchedCode&127)-1;pending=0;index=0;
            phase=Phase::StartStatus;nextTick+=45+((latchedCode&128)?7:0);
            break;
        case Phase::StartStatus:
            priority=bool(latchedCode&128);active=true;phase=Phase::Parameter;nextTick+=371;
            break;
        case Phase::Parameter:
            // 0090 reads attenuation after the sample bank/setup delay.
            volume=parameter;phase=Phase::Sample;nextTick+=216+(volume>0&&volume<4?10:0);
            break;
        case Phase::Sample:{
            if(!active){phase=Phase::Poll;break;}
            int v=int(clips[clip].bytes.at(index++))-128;
            // Arithmetic shifts round negative values toward minus infinity.
            int divisor=1<<volume;v=v>=0?v/divisor:-((-v+divisor-1)/divisor);
            nextDac=uint8_t(v+128);phase=Phase::Output;nextTick+=98+14*(clips[clip].delay-1);break;}
        case Phase::Output:
            dac=nextDac;++emitted;if(writes)writes->push_back({now,dac});
            phase=index<clips[clip].bytes.size()?Phase::Poll:Phase::Finish;nextTick+=index<clips[clip].bytes.size()?31:47;break;
        case Phase::Finish:
            if(!pending){phase=Phase::FinishClear;nextTick+=52;}
            else{phase=Phase::FinishStatus;nextTick+=(pending&128)?43:86;}
            break;
        case Phase::FinishClear:
            pending=clips[clip].next;phase=Phase::FinishStatus;nextTick+=19;break;
        case Phase::FinishStatus:
            active=priority=false;phase=Phase::Poll;nextTick+=13;break;
        }
    }
    now=cycle;
}
}
