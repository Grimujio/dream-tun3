#include "tt/audio/psg.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/audio/pcm.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
PsgDriver::PsgDriver(const ResourceBundle& resources,const PcmPlayer& pcm){
    using json_checks::bounded;
    constexpr auto name = "psg.json";
    const auto& definitions=resources.json(name);
    std::string location=name;
    try{
        const auto& commandRows=definitions.at("commands");
        const auto& programRows=definitions.at("programs");
        if(definitions.at("schema") != 2 || !commandRows.is_array() || commandRows.empty() ||
           commandRows.size() > 32768 || !programRows.is_array() || programRows.empty())
            throw std::runtime_error("Invalid PSG declaration");
        static constexpr const char* signalNames[] = { "enemy_attack",  "field_recovery", "confirm",        "cursor",
                                                       "progress",      "treasure_open",  "enemy_defeated", "rejected",
                                                       "battle_cursor", "falling" };
        const auto& signalRows = definitions.at("signals");
        if(!signalRows.is_object()) throw std::runtime_error("Invalid PSG signal table");
        for(std::size_t i = 0; i < signals.size(); ++i)
            signals[i] = unsigned(bounded(signalRows.at(signalNames[i]), commandRows.size() - 1));
        commands.reserve(commandRows.size());
        programs.reserve(programRows.size());
        for(const auto& row:commandRows){
            location=std::string(name)+"/commands/"+std::to_string(commands.size());
            const auto& operation=row.at("operation");
            if(operation=="psg"){
                commands.emplace_back(ToneCommand{unsigned(bounded(row.at("voice"),2)),
                    unsigned(bounded(row.at("priority"),15)),unsigned(bounded(row.at("program"),programRows.size()-1))});
            }else if(operation=="pcm"){
                const auto code=unsigned(bounded(row.at("code"),255));
                if(!pcm.supportsCode(code))throw std::runtime_error("Unknown PCM sample reference");
                commands.emplace_back(PcmCommand{code,unsigned(bounded(row.at("parameter"),4))});
            }else throw std::runtime_error("Unknown sound operation");
        }
        for(const auto& row:programRows){
            const auto& instructions=row.at("instructions");
            location=std::string(name)+"/programs/"+std::to_string(programs.size())+"/instructions";
            if(!instructions.is_array()||instructions.empty())throw std::runtime_error("Expected a nonempty program");
            auto& program=programs.emplace_back();
            unsigned budget=0;
            for(const auto& input:instructions){
                location=std::string(name)+"/programs/"+std::to_string(programs.size()-1)+"/instructions/"+std::to_string(program.size());
                if(++budget>1024)throw std::runtime_error("Instruction budget exceeded before yielding");
                const auto& op=input.at("op");
                if(op=="end"){
                    if(program.size()+1!=instructions.size())throw std::runtime_error("Instructions after end");
                    program.push_back({Opcode::End});budget=0;
                }else if(op=="rest"){
                    program.push_back({Opcode::Rest});budget=0;
                }else if(op=="volume"){
                    program.push_back({Opcode::Volume,unsigned(bounded(input.at("value"),15))});
                }else if(op=="sound"){
                    program.push_back({Opcode::Sound,unsigned(bounded(input.at("command"),commands.size()-1))});
                }else if(op=="write"){
                    program.push_back({Opcode::Write,unsigned(bounded(input.at("first"),126)),unsigned(bounded(input.at("second"),255))});
                    budget=0;
                }else throw std::runtime_error("Unknown PSG instruction");
            }
            if(program.back().opcode!=Opcode::End)throw std::runtime_error("Program has no end instruction");
        }
    }catch(const Json::exception& error){throw ResourceError(location+": "+error.what());}
    catch(const std::runtime_error& error){throw ResourceError(location+": "+error.what());}
    reset();
}
void PsgDriver::reset(){voices={};writes.clear();pcmRequests.clear();}
void PsgDriver::onMusicRequest(){
    // Original 1E42AA clears FF6D04..FF6F54 inclusively (DBRA #$250).
    // Only voice0's priority overlaps; its pending program and all running
    // continuations, including the other two priorities, remain untouched.
    voices[0].priority=0;
}
void PsgDriver::request(SoundId sound) {
    const auto index = unsigned(sound);
    if(index >= signals.size()) throw std::runtime_error("Unknown sound ID " + std::to_string(index));
    requestCommand(signals[index]);
}
void PsgDriver::requestCommand(unsigned command) {
    if(command>=commands.size())throw std::runtime_error("Unknown sound ID "+std::to_string(command));
    const auto& definition=commands[command];
    if(const auto pcm=std::get_if<PcmCommand>(&definition)){pcmRequests.push_back(*pcm);return;}
    const auto& tone=std::get<ToneCommand>(definition);
    auto& voice=voices[tone.voice];
    if((voice.priority&8)?tone.priority<=voice.priority:tone.priority<voice.priority)return;
    voice.priority=tone.priority;voice.pending=tone.program;
}
void PsgDriver::step(){
    writes.clear();
    for(unsigned i=0;i<3;++i){auto& voice=voices[i];unsigned pending=voice.pending;voice.pending=0;
        if(pending||voice.active){
            if(pending){voice.program=pending;voice.cursor=voice.volume=0;voice.active=true;}
            const auto& ops=programs.at(voice.program);unsigned cursor=voice.cursor;
            bool yielded=false;
            auto silence=[&]{writes.push_back(uint8_t(i==2?0xff:0x9f+i*32));};
            for(unsigned budget=0;budget<1024&&!yielded;++budget){
                const auto& op=ops.at(cursor++);
                switch(op.opcode){
                case Opcode::Volume:voice.volume=op.first;break;
                case Opcode::Sound: requestCommand(op.first); break;
                case Opcode::End:voice.active=false;silence();yielded=true;break;
                case Opcode::Rest:silence();voice.cursor=cursor;yielded=true;break;
                case Opcode::Write:
                    writes.push_back(uint8_t(op.first|(0x80+i*32)));
                    writes.push_back(uint8_t(op.second));
                    writes.push_back(uint8_t((i==2?0xf0:0x90+i*32)|voice.volume));voice.cursor=cursor;yielded=true;break;
                }
            }
            if(!yielded)throw std::runtime_error("PSG instruction budget exhausted");
        }
        if(!voice.active)voice.priority=voice.pending=0;
    }
}
void PsgSynth::reset(){periods={};counters={};high={};volumes={15,15,15,15};latched=noise=0;noiseCount=16;noiseHigh=false;lfsr=0x8000;clock=0;}
void PsgSynth::write(uint8_t value){
    if(value&0x80)latched=(value>>4)&7;
    unsigned voice=latched>>1;
    if(latched&1)volumes[voice]=value&15;
    else if(voice==3){noise=value&7;lfsr=0x8000;}
    else if(value&0x80)periods[voice]=(periods[voice]&0x3f0)|(value&15);
    else periods[voice]=(periods[voice]&15)|((value&63)<<4);
}
void PsgSynth::tick(){
    for(unsigned i=0;i<3;++i){if(counters[i]<=1){counters[i]=std::max(1u,periods[i]);high[i]=!high[i];}else --counters[i];}
    if(noiseCount<=1){noiseCount=(noise&3)==3?std::max(1u,periods[2]):16u<<(noise&3);noiseHigh=!noiseHigh;
        if(noiseHigh){unsigned feedback=(noise&4)?((lfsr^(lfsr>>3))&1):(lfsr&1);lfsr=uint16_t((lfsr>>1)|(feedback<<15));}
    }else --noiseCount;
}
int PsgSynth::sample(){
    clock+=3579545;while(clock>=44100*16){tick();clock-=44100*16;}
    constexpr int levels[16]={2048,1627,1292,1026,815,647,514,408,324,258,205,163,129,103,82,0};
    int sum=0;for(unsigned i=0;i<3;++i)sum+=(periods[i]<=1||high[i]?1:-1)*levels[volumes[i]];
    sum+=((lfsr&1)?1:-1)*levels[volumes[3]];return sum;
}
}
