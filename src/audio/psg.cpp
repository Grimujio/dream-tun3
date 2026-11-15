#include "tt/original_psg.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalPsgDriver::OriginalPsgDriver(const fs::path& content):definitions(ResourceBundle(content).json("original_psg.json")){
    if(definitions.at("schema")!=2||definitions.contains("source_rom_sha256")||definitions.at("commands").size()!=177||definitions.at("programs").size()!=121)throw std::runtime_error("PSG content source mismatch");
    reset();
}
void OriginalPsgDriver::reset(){voices={};writes.clear();pcmRequests.clear();}
void OriginalPsgDriver::onMusicRequest(){
    // Original 1E42AA clears FF6D04..FF6F54 inclusively (DBRA #$250).
    // Only voice0's priority overlaps; its pending program and all running
    // continuations, including the other two priorities, remain untouched.
    voices[0].priority=0;
}
void OriginalPsgDriver::request(unsigned command){
    if(command>=definitions.at("commands").size())throw std::runtime_error("Invalid PSG sound command");
    const auto& definition=definitions.at("commands").at(command);
    if(definition.at("operation")=="pcm"){pcmRequests.push_back({definition.at("code"),definition.at("parameter")});return;}
    auto& voice=voices.at(definition.at("voice").get<unsigned>());unsigned priority=definition.at("priority");
    if((voice.priority&8)?priority<=voice.priority:priority<voice.priority)return;
    voice.priority=priority;voice.pending=definition.at("program");
}
void OriginalPsgDriver::step(){
    writes.clear();
    for(unsigned i=0;i<3;++i){auto& voice=voices[i];unsigned pending=voice.pending;voice.pending=0;
        if(pending||voice.active){
            if(pending){voice.program=pending;voice.cursor=voice.volume=0;voice.active=true;}
            const auto& ops=definitions.at("programs").at(voice.program).at("instructions");unsigned cursor=voice.cursor;
            bool yielded=false;
            auto silence=[&]{writes.push_back(uint8_t(i==2?0xff:0x9f+i*32));};
            for(unsigned budget=0;budget<1024&&!yielded;++budget){
                const auto& op=ops.at(cursor++);const auto name=op.at("op").get<std::string>();
                if(name=="volume")voice.volume=op.at("value");
                else if(name=="sound")request(op.at("command"));
                else if(name=="end"){voice.active=false;silence();yielded=true;}
                else if(name=="rest"){silence();voice.cursor=cursor;yielded=true;}
                else if(name=="write"){
                    writes.push_back(uint8_t(op.at("first").get<unsigned>()|(0x80+i*32)));
                    writes.push_back(uint8_t(op.at("second").get<unsigned>()));
                    writes.push_back(uint8_t((i==2?0xf0:0x90+i*32)|voice.volume));voice.cursor=cursor;yielded=true;
                }else throw std::runtime_error("Unsupported PSG instruction");
            }
            if(!yielded)throw std::runtime_error("PSG instruction budget exhausted");
        }
        if(!voice.active)voice.priority=voice.pending=0;
    }
}
void OriginalPsgSynth::reset(){periods={};counters={};high={};volumes={15,15,15,15};latched=noise=0;noiseCount=16;noiseHigh=false;lfsr=0x8000;clock=0;}
void OriginalPsgSynth::write(uint8_t value){
    if(value&0x80)latched=(value>>4)&7;
    unsigned voice=latched>>1;
    if(latched&1)volumes[voice]=value&15;
    else if(voice==3){noise=value&7;lfsr=0x8000;}
    else if(value&0x80)periods[voice]=(periods[voice]&0x3f0)|(value&15);
    else periods[voice]=(periods[voice]&15)|((value&63)<<4);
}
void OriginalPsgSynth::tick(){
    for(unsigned i=0;i<3;++i){if(counters[i]<=1){counters[i]=std::max(1u,periods[i]);high[i]=!high[i];}else --counters[i];}
    if(noiseCount<=1){noiseCount=(noise&3)==3?std::max(1u,periods[2]):16u<<(noise&3);noiseHigh=!noiseHigh;
        if(noiseHigh){unsigned feedback=(noise&4)?((lfsr^(lfsr>>3))&1):(lfsr&1);lfsr=uint16_t((lfsr>>1)|(feedback<<15));}
    }else --noiseCount;
}
int OriginalPsgSynth::sample(){
    clock+=3579545;while(clock>=44100*16){tick();clock-=44100*16;}
    constexpr int levels[16]={2048,1627,1292,1026,815,647,514,408,324,258,205,163,129,103,82,0};
    int sum=0;for(unsigned i=0;i<3;++i)sum+=(periods[i]<=1||high[i]?1:-1)*levels[volumes[i]];
    sum+=((lfsr&1)?1:-1)*levels[volumes[3]];return sum;
}
}
