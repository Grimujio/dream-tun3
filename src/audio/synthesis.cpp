#include "tt/original_audio.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/original_psg.hpp"
#include "tt/original_pcm.hpp"
#include "ymfm_opn.h"
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <stdexcept>

namespace tt {
struct OriginalAudio::Impl {
    struct Write {unsigned frame,port,reg,value;};
    struct PcmRequest {unsigned frame,code,volume;};
    struct ParameterWrite {unsigned frame,value;};
    struct Score {unsigned frames=0,loop=0,loopTick=0;std::vector<Write> writes;std::vector<PcmRequest> pcm;std::vector<ParameterWrite> parameters;std::vector<unsigned> ticks;bool legacyPcmPrologue=false,legacyFmPrologue=false;};
    struct Track {std::string resource;unsigned frames,loop;std::vector<ParameterWrite> parameters;};
    ResourceBundle resources;
    OriginalPcm pcm;
    OriginalPsgDriver effects;
    OriginalPsgSynth psg;
    std::map<MusicId,Track> tracks;
    std::map<MusicId,Score> cache;
    ymfm::ymfm_interface interface;std::unique_ptr<ymfm::ym2612> chip=std::make_unique<ymfm::ym2612>(interface);
    const Score* score=nullptr;
    std::optional<MusicId> current;
    unsigned frame=0,row=0,pcmRow=0,parameterRow=0,frameSamples=0;
    uint64_t phase=0,pcmClock=0,pcmTime=0;std::array<int32_t,2> sample{};
    unsigned timerValue=0,timerControl=0,scoreTick=0;uint64_t timerElapsed=0;bool timerFlag=false,skipTimerAdvance=true;
    explicit Impl(const ResourceBundle& bundle):resources(bundle),pcm(resources),effects(resources,pcm){
        readTracks();
        chip->reset();initializePsg();
    }
    std::string audioResource(const Json& field) const {
        const auto name=field.get<std::string>();
        const auto path=fs::u8path(name);
        if(name.empty()||path.filename()!=path||path.extension()!=".json"||!resources.contains("assets/audio/"+name))
            throw ResourceError("Invalid audio resource reference: "+name);
        return "assets/audio/"+name;
    }
    void readTracks(){
        using json_checks::bounded;
        std::string source="assets/audio/manifest.json";
        try{
            const auto& manifest=resources.json(source);
            const auto& rows=manifest.at("tracks");
            if(manifest.at("schema")!=2||manifest.contains("source_rom_sha256")||manifest.at("frame_rate")!=60
               ||manifest.at("fm_clock")!=7670454||!rows.is_array()||rows.empty())
                throw std::runtime_error("Invalid music catalog");
            for(const auto& row:rows){
                const auto id=readMusicId(row.at("command"));
                const auto frames=unsigned(bounded(row.at("frames"),18001));
                if(frames<2)throw std::runtime_error("Music must have at least two frames");
                const auto loop=unsigned(bounded(row.at("loop_frame"),frames-2));
                if(!tracks.emplace(id,Track{audioResource(row.at("file")),frames,loop,{}}).second)
                    throw std::runtime_error("Duplicate music ID "+std::to_string(unsigned(id)));
            }
            if(!manifest.contains("pcm_parameters"))return;
            source=audioResource(manifest.at("pcm_parameters"));
            const auto& parameters=resources.json(source);
            if(parameters.at("schema")!=2||parameters.contains("source_rom_sha256")||parameters.at("frame_rate")!=60
               ||!parameters.at("tracks").is_array())
                throw std::runtime_error("Invalid PCM parameter catalog");
            std::set<MusicId> seen;
            for(const auto& row:parameters.at("tracks")){
                const auto id=readMusicId(row.at("command"));
                const auto track=tracks.find(id);
                if(track==tracks.end()||!seen.insert(id).second||row.at("frames")!=track->second.frames)
                    throw std::runtime_error("Unknown, duplicate or mismatched parameter track "+std::to_string(unsigned(id)));
                auto& writes=track->second.parameters;
                unsigned previous=0;
                if(!row.at("writes").is_array())throw std::runtime_error("Expected PCM parameter writes");
                for(const auto& value:row.at("writes")){
                    if(!value.is_array()||value.size()!=2)throw std::runtime_error("Invalid PCM parameter row");
                    const auto frame=unsigned(bounded(value[0],track->second.frames-1));
                    if(frame<previous)throw std::runtime_error("Unordered PCM parameter frames");
                    writes.push_back({frame,unsigned(bounded(value[1],4))});
                    previous=frame;
                }
            }
            if(seen.size()!=tracks.size())throw std::runtime_error("Missing PCM parameter track");
        }catch(const Json::exception& error){throw ResourceError(source+": "+error.what());}
        catch(const std::runtime_error& error){throw ResourceError(source+": "+error.what());}
    }
    void initializePsg(){
        psg.reset();
        // Original global 1E7618 setup. E7 selects the game's tone2-driven
        // white noise; ordinary music requests must not repeat this reset.
        for(uint8_t value:{0x9f,0xbf,0xdf,0xff,0xe7})psg.write(value);
    }
    void write(unsigned port,unsigned reg,unsigned value){
        chip->write(port*2,uint8_t(reg));chip->write(port*2+1,uint8_t(value));
        if(port==0&&reg==0x26)timerValue=value;
        else if(port==0&&reg==0x27){if(value&32)timerFlag=false;if(!(value&2)||!(timerControl&2))timerElapsed=0;timerControl=value;}
    }
    void select(MusicId id){
        const auto found=tracks.find(id);
        if(found==tracks.end())throw std::runtime_error("Unknown music ID "+std::to_string(unsigned(id)));
        if(!cache.count(id)){
            const auto& track=found->second;
            const auto& data=resources.json(track.resource);
            Score parsed;
            if(data.at("schema")!=2||data.contains("source_rom_sha256")||data.at("command")!=unsigned(id)
               ||data.at("frames")!=track.frames||data.at("loop_frame")!=track.loop)
                throw ResourceError(track.resource+": score does not match the music catalog");
            parsed.frames=track.frames;parsed.loop=track.loop;parsed.parameters=track.parameters;
            if(!data.at("register_writes").is_array()||data.at("register_writes").size()>200000)
                throw ResourceError(track.resource+": invalid FM register writes");
            unsigned previous=0;
            for(const auto& r:data.at("register_writes")){
                if(!r.is_array()||r.size()!=4)throw std::runtime_error("Invalid FM register row");
                Write w{r.at(0).get<unsigned>(),r.at(1).get<unsigned>(),r.at(2).get<unsigned>(),r.at(3).get<unsigned>()};
                if(w.frame<previous||w.frame>=parsed.frames||w.port>1||w.reg>255||w.value>255)throw std::runtime_error("Invalid FM register data");
                previous=w.frame;parsed.writes.push_back(w);
            }
            if(parsed.writes.size()>=3){const auto& a=parsed.writes[0];const auto& b=parsed.writes[1];const auto& c=parsed.writes[2];parsed.legacyFmPrologue=a.frame==0&&a.port==0&&a.reg==0x26&&a.value==255&&b.frame==0&&b.port==0&&b.reg==0x27&&b.value==0x2f&&c.frame==0&&c.port==0&&c.reg==0x2b&&c.value==128;}
            previous=0;
            for(const auto& r:data.at("pcm_requests")){
                if(!r.is_array()||r.size()!=3)throw std::runtime_error("Invalid PCM score row");
                PcmRequest request{r.at(0).get<unsigned>(),r.at(1).get<unsigned>(),r.at(2).get<unsigned>()};
                if(request.frame<previous||request.frame>=parsed.frames||!pcm.supportsCode(request.code)||request.volume>4)throw ResourceError(track.resource+": invalid PCM score request or unknown sample");
                previous=request.frame;parsed.pcm.push_back(request);
            }
            if(parsed.pcm.size()>=2){const auto& a=parsed.pcm[0];const auto& b=parsed.pcm[1];parsed.legacyPcmPrologue=a.frame==0&&a.code==0&&a.volume==0&&b.frame==0&&b.code==1&&b.volume==0;}
            if(parsed.legacyFmPrologue){
                // Each original Timer B update acknowledges register27. Keep
                // these musical updates separate from their cold60Hz capture
                // positions, so a warm request can inherit the timer remainder.
                // The final capture frame establishes the repeated driver
                // state after performing its writes; it must execute once.
                for(const auto& w:parsed.writes)if(w.frame&&w.frame<parsed.frames&&w.port==0&&w.reg==0x27&&(parsed.ticks.empty()||parsed.ticks.back()!=w.frame))parsed.ticks.push_back(w.frame);
                parsed.loopTick=unsigned(std::lower_bound(parsed.ticks.begin(),parsed.ticks.end(),parsed.loop+1)-parsed.ticks.begin());
                if(parsed.ticks.empty()||parsed.loopTick>=parsed.ticks.size())throw std::runtime_error("Invalid FM timer loop");
            }
            cache.emplace(id,std::move(parsed));
        }
        const bool warm=score!=nullptr;
        effects.onMusicRequest();score=&cache.at(id);current=id;frame=row=pcmRow=parameterRow=scoreTick=0;
        if(!warm){frameSamples=0;phase=0;sample={};chip=std::make_unique<ymfm::ym2612>(interface);chip->reset();write(0,0x2a,128);skipTimerAdvance=true;}
        else if(score->legacyFmPrologue)row=3;
        // The first three legacy FM rows are global Timer B/DAC setup, not
        // music selection. A warm request preserves chip/envelope/sample-clock
        // state and the pending timer tick. Its update cadence uses the actual
        // inherited Timer B remainder rather than restarting a cold score.
        applyScoreFrame(true);
    }
    void flushEffects(){
        for(const auto& request:effects.pcmRequests)pcm.request(request.code,request.attenuation);
        effects.pcmRequests.clear();
    }
    void applyScoreFrame(bool selecting=false){
        while(row<score->writes.size()&&score->writes[row].frame<=frame){const auto& w=score->writes[row++];write(w.port,w.reg,w.value);}
        if(selecting&&score->legacyPcmPrologue){
            // Legacy frame0 includes global hardware initialization (code0,
            // parameter0) followed by the music request's code1-only write.
            // Initialization belongs to stop/reset, not every track switch.
            pcmRow=2;pcm.request(1);
            if(!score->parameters.empty()&&score->parameters[0].frame==0&&score->parameters[0].value==0)parameterRow=1;
        }
        while(parameterRow<score->parameters.size()&&score->parameters[parameterRow].frame<=frame){const auto& p=score->parameters[parameterRow++];pcm.setAttenuation(p.value);}
        while(pcmRow<score->pcm.size()&&score->pcm[pcmRow].frame<=frame){const auto& r=score->pcm[pcmRow++];pcm.request(r.code,r.volume);}
    }
    void beginFrame(){
        if(score){
            if(score->legacyFmPrologue){
                if(skipTimerAdvance)skipTimerAdvance=false;
                else if(timerControl&2){timerElapsed+=7670454;uint64_t period=uint64_t(256-timerValue)*16*144*60;if(timerElapsed>=period){timerElapsed%=period;if(timerControl&8)timerFlag=true;}}
                if(timerFlag){
                    if(scoreTick>=score->ticks.size()){
                        scoreTick=score->loopTick;unsigned restart=score->ticks[scoreTick];
                        row=unsigned(std::lower_bound(score->writes.begin(),score->writes.end(),restart,[](const Write& w,unsigned f){return w.frame<f;})-score->writes.begin());
                        pcmRow=unsigned(std::lower_bound(score->pcm.begin(),score->pcm.end(),restart,[](const PcmRequest& w,unsigned f){return w.frame<f;})-score->pcm.begin());
                        parameterRow=unsigned(std::lower_bound(score->parameters.begin(),score->parameters.end(),restart,[](const ParameterWrite& w,unsigned f){return w.frame<f;})-score->parameters.begin());
                    }
                    frame=score->ticks[scoreTick++];applyScoreFrame();
                }
            }else{
            if(frame>=score->frames-1){
                frame=score->loop+1;
                row=unsigned(std::lower_bound(score->writes.begin(),score->writes.end(),frame,[](const Write& w,unsigned f){return w.frame<f;})-score->writes.begin());
                pcmRow=unsigned(std::lower_bound(score->pcm.begin(),score->pcm.end(),frame,[](const PcmRequest& w,unsigned f){return w.frame<f;})-score->pcm.begin());
                parameterRow=unsigned(std::lower_bound(score->parameters.begin(),score->parameters.end(),frame,[](const ParameterWrite& w,unsigned f){return w.frame<f;})-score->parameters.begin());
            }
            applyScoreFrame();
            ++frame;
            }
        }
        effects.step();for(auto value:effects.writes)psg.write(value);flushEffects();
    }
};
OriginalAudio::OriginalAudio(const ResourceBundle& resources):impl(std::make_unique<Impl>(resources)){}
OriginalAudio::~OriginalAudio()=default;
void OriginalAudio::play(MusicId music){impl->select(music);}
void OriginalAudio::play(SoundId sound){impl->effects.request(unsigned(sound));impl->flushEffects();if(!impl->score){impl->write(0,0x2b,128);impl->write(1,0xb6,192);}}
void OriginalAudio::stop(){impl->pcm.reset();impl->pcmTime=impl->pcmClock=impl->phase=0;impl->frameSamples=0;impl->sample={};impl->effects.reset();impl->initializePsg();impl->score=nullptr;impl->current.reset();impl->chip->reset();impl->timerValue=impl->timerControl=impl->scoreTick=0;impl->timerElapsed=0;impl->timerFlag=false;impl->skipTimerAdvance=true;}
uint64_t OriginalAudio::pcmWrites()const{return impl->pcm.writeCount();}
std::optional<MusicId> OriginalAudio::currentMusic()const{return impl->current;}
void OriginalAudio::render(int16_t* stereo,unsigned frames){
    auto& p=*impl;
    for(unsigned i=0;i<frames;++i){
        if(p.frameSamples==0)p.beginFrame();
        p.frameSamples=(p.frameSamples+1)%735;
        int effect=p.psg.sample();
        p.pcmClock+=3579545;p.pcmTime+=p.pcmClock/44100;p.pcmClock%=44100;p.pcm.advanceTo(p.pcmTime);
        if(!p.score&&!p.pcm.playing()){stereo[i*2]=stereo[i*2+1]=int16_t(effect);continue;}
        p.write(0,0x2a,p.pcm.value());
        p.phase+=p.chip->sample_rate(7670454);
        while(p.phase>=44100){ymfm::ym2612::output_data out;p.chip->generate(&out);p.sample={out.data[0],out.data[1]};p.phase-=44100;}
        for(unsigned ch=0;ch<2;++ch)stereo[i*2+ch]=int16_t(std::clamp(p.sample[ch]+effect,-32768,32767));
    }
}
}
