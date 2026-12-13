#include "tt/audio/audio.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/audio/psg.hpp"
#include "tt/audio/pcm.hpp"
#include "ymfm_opn.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>

namespace tt {
struct AudioEngine::Impl {
    struct Write {unsigned frame,port,reg,value;};
    struct PcmRequest {unsigned frame,code,volume;};
    struct ParameterWrite {unsigned frame,value;};
    struct Score {unsigned frames=0,loopTick=0,parameterStart=0,selectionPcm=0;std::vector<Write> coldFm,writes;std::vector<PcmRequest> pcm;std::vector<ParameterWrite> parameters;std::vector<unsigned> ticks;};
    struct Track {std::string resource;unsigned frames,loop;std::vector<ParameterWrite> parameters;};
    struct WaveTrack {
        struct Frame {
            int16_t left, right;
        };
        std::vector<Frame> frames;
        unsigned sampleRate = 44100;
        bool loop = true;
    };
    struct WaveTrackEntry {
        std::string resource;
        bool loop = true;
    };
    ResourceBundle resources;
    PcmPlayer pcm;
    PsgDriver effects;
    PsgSynth psg;
    std::map<MusicId,Track> tracks;
    std::map<MusicId, WaveTrackEntry> waveEntries;
    std::map<MusicId, WaveTrack> waveCache;
    std::map<MusicId,Score> cache;
    ymfm::ymfm_interface interface;std::unique_ptr<ymfm::ym2612> chip=std::make_unique<ymfm::ym2612>(interface);
    const Score* score=nullptr;
    const WaveTrack* wave = nullptr;
    std::optional<MusicId> current;
    double wavePosition = 0;
    unsigned frame=0,row=0,pcmRow=0,parameterRow=0,frameSamples=0;
    uint64_t phase=0,pcmClock=0,pcmTime=0;std::array<int32_t,2> sample{};
    unsigned timerValue=0,timerControl=0,scoreTick=0;uint64_t timerElapsed=0;bool timerFlag=false,skipTimerAdvance=true;
    explicit Impl(const ResourceBundle& bundle):resources(bundle),pcm(resources),effects(resources,pcm){
        readTracks();
        chip->reset();initializePsg();
    }
    std::string audioFile(const Json& field, const std::string& extension) const {
        const auto name=field.get<std::string>();
        const auto path=fs::u8path(name);
        if(name.empty() || path.filename() != path || path.extension() != extension ||
           !resources.contains("assets/audio/" + name))
            throw ResourceError("Invalid audio resource reference: "+name);
        return "assets/audio/"+name;
    }
    std::string audioResource(const Json& field) const { return audioFile(field, ".json"); }
    static unsigned little16(const char* data) {
        return unsigned(uint8_t(data[0])) | (unsigned(uint8_t(data[1])) << 8);
    }
    static unsigned little32(const char* data) { return little16(data) | (little16(data + 2) << 16); }
    struct WaveLayout {
        unsigned format = 0, channels = 0, bits = 0, rate = 0;
        const char* samples = nullptr;
        size_t sampleBytes = 0, frameBytes = 0;
    };
    static WaveLayout validateWaveHeader(const std::string& data, const std::string& source) {
        auto invalid = [&](const char* message) -> WaveLayout { throw ResourceError(source + ": " + message); };
        if(data.size() < 12 || std::memcmp(data.data(), "RIFF", 4) || std::memcmp(data.data() + 8, "WAVE", 4))
            return invalid("invalid WAV header");
        WaveLayout layout;
        bool haveFormat = false, haveData = false;
        size_t position = 12;
        while(position < data.size()) {
            if(data.size() - position < 8) return invalid("truncated WAV chunk");
            const char* chunk = data.data() + position;
            const auto size = size_t(little32(chunk + 4));
            position += 8;
            if(size > data.size() - position) return invalid("truncated WAV chunk");
            if(!std::memcmp(chunk, "fmt ", 4)) {
                if(haveFormat) return invalid("duplicate WAV fmt chunk");
                if(size < 16) return invalid("short WAV fmt chunk");
                haveFormat = true;
                layout.format = little16(data.data() + position);
                layout.channels = little16(data.data() + position + 2);
                layout.rate = little32(data.data() + position + 4);
                layout.bits = little16(data.data() + position + 14);
            } else if(!std::memcmp(chunk, "data", 4)) {
                if(haveData) return invalid("duplicate WAV data chunk");
                haveData = true;
                layout.samples = data.data() + position;
                layout.sampleBytes = size;
            }
            if((size & 1) && size == data.size() - position)
                position = data.size();
            else
                position += size + (size & 1);
        }
        if(!haveFormat || !haveData) return invalid("missing WAV fmt or data chunk");
        if(layout.format != 1 || (layout.bits != 8 && layout.bits != 16) ||
           (layout.channels != 1 && layout.channels != 2))
            return invalid("unsupported WAV encoding");
        if(layout.rate < 8000 || layout.rate > 192000) return invalid("unsupported WAV sample rate");
        layout.frameBytes = size_t(layout.channels) * (layout.bits / 8);
        if(!layout.frameBytes || layout.sampleBytes < layout.frameBytes) return invalid("empty WAV data");
        if(layout.sampleBytes % layout.frameBytes) return invalid("misaligned WAV data");
        return layout;
    }
    static WaveTrack readWave(const std::string& data, const std::string& source) {
        const auto layout = validateWaveHeader(data, source);
        WaveTrack track;
        track.sampleRate = layout.rate;
        track.frames.reserve(layout.sampleBytes / layout.frameBytes);
        for(size_t offset = 0; offset < layout.sampleBytes; offset += layout.frameBytes) {
            const auto sample = [&](unsigned channel) {
                const char* at = layout.samples + offset + channel * (layout.bits / 8);
                if(layout.bits == 8) return int16_t((int(uint8_t(*at)) - 128) * 256);
                return static_cast<int16_t>(uint16_t(uint8_t(at[0])) | (uint16_t(uint8_t(at[1])) << 8));
            };
            const auto left = sample(0);
            track.frames.push_back({ left, layout.channels == 2 ? sample(1) : left });
        }
        return track;
    }
    std::pair<int, int> waveSample() {
        if(!wave || wave->frames.empty()) return { 0, 0 };
        const auto& frames = wave->frames;
        if(wavePosition >= double(frames.size())) {
            if(!wave->loop) return { 0, 0 };
            wavePosition = std::fmod(wavePosition, double(frames.size()));
        }
        const auto index = size_t(wavePosition);
        const auto next = index + 1 < frames.size() ? index + 1 : (wave->loop ? 0 : index);
        const auto fraction = wavePosition - double(index);
        const auto mix = [&](int16_t first, int16_t second) {
            return int(double(first) * (1 - fraction) + double(second) * fraction);
        };
        const auto result = std::pair<int, int>{ mix(frames[index].left, frames[next].left),
                                                 mix(frames[index].right, frames[next].right) };
        wavePosition += double(wave->sampleRate) / 44100.0;
        return result;
    }
    void readTracks(){
        using json_checks::bounded;
        std::string source="assets/audio/manifest.json";
        try{
            const auto& manifest=resources.json(source);
            const auto& rows=manifest.at("tracks");
            if(manifest.at("schema") != 2 || manifest.at("frame_rate") != 60 || manifest.at("fm_clock") != 7670454 ||
               !rows.is_array() || rows.empty())
                throw std::runtime_error("Invalid music catalog");
            unsigned fmTracks = 0;
            for(const auto& row:rows){
                const auto id=readMusicId(row.at("command"));
                const auto format = row.value("format", std::string("fm"));
                if(format == "wav") {
                    const auto path = audioFile(row.at("file"), ".wav");
                    const auto loop = row.value("loop", true);
                    validateWaveHeader(resources.bytes(path), path);
                    if(tracks.count(id) || !waveEntries.emplace(id, WaveTrackEntry{ path, loop }).second)
                        throw std::runtime_error("Duplicate music ID " + std::to_string(unsigned(id)));
                    continue;
                }
                if(format != "fm") throw std::runtime_error("Unknown music track format " + format);
                ++fmTracks;
                const auto frames=unsigned(bounded(row.at("frames"),18001));
                if(frames<2)throw std::runtime_error("Music must have at least two frames");
                const auto loop=unsigned(bounded(row.at("loop_frame"),frames-2));
                if(waveEntries.count(id) ||
                   !tracks.emplace(id, Track{ audioResource(row.at("file")), frames, loop, {} }).second)
                    throw std::runtime_error("Duplicate music ID "+std::to_string(unsigned(id)));
            }
            if(!manifest.contains("pcm_parameters"))return;
            source=audioResource(manifest.at("pcm_parameters"));
            const auto& parameters=resources.json(source);
            if(parameters.at("schema") != 2 || parameters.at("frame_rate") != 60 || !parameters.at("tracks").is_array())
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
            if(seen.size() != fmTracks) throw std::runtime_error("Missing PCM parameter track");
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
        if(const auto entry = waveEntries.find(id); entry != waveEntries.end()) {
            auto cached = waveCache.find(id);
            if(cached == waveCache.end()) {
                auto track = readWave(resources.bytes(entry->second.resource), entry->second.resource);
                track.loop = entry->second.loop;
                cached = waveCache.emplace(id, std::move(track)).first;
            }
            effects.onMusicRequest();
            score = nullptr;
            wave = &cached->second;
            wavePosition = 0;
            current = id;
            return;
        }
        const auto found=tracks.find(id);
        if(found==tracks.end())throw std::runtime_error("Unknown music ID "+std::to_string(unsigned(id)));
        if(!cache.count(id)){
            const auto& track=found->second;
            const auto& data=resources.json(track.resource);
            Score parsed;
            if(data.at("schema") != 3 || data.at("command") != unsigned(id) || data.at("frames") != track.frames ||
               data.at("loop_frame") != track.loop)
                throw ResourceError(track.resource+": score does not match the music catalog");
            parsed.frames=track.frames;parsed.parameters=track.parameters;
            if(!data.at("register_writes").is_array()||data.at("register_writes").size()>200000)
                throw ResourceError(track.resource+": invalid FM register writes");
            unsigned previous=0;
            for(const auto& r:data.at("register_writes")){
                if(!r.is_array()||r.size()!=4)throw std::runtime_error("Invalid FM register row");
                Write w{r.at(0).get<unsigned>(),r.at(1).get<unsigned>(),r.at(2).get<unsigned>(),r.at(3).get<unsigned>()};
                if(w.frame<previous||w.frame>=parsed.frames||w.port>1||w.reg>255||w.value>255)throw std::runtime_error("Invalid FM register data");
                previous=w.frame;parsed.writes.push_back(w);
            }
            const auto& coldFm=data.at("cold_fm");
            if(!coldFm.is_array()||coldFm.size()>256)throw ResourceError(track.resource+": invalid FM initialization");
            using json_checks::bounded;
            for(const auto& r:coldFm){
                if(!r.is_array()||r.size()!=3)throw ResourceError(track.resource+": invalid FM initialization row");
                parsed.coldFm.push_back({0,unsigned(bounded(r[0],1)),unsigned(bounded(r[1],255)),unsigned(bounded(r[2],255))});
            }
            previous=0;
            for(const auto& r:data.at("pcm_requests")){
                if(!r.is_array()||r.size()!=3)throw std::runtime_error("Invalid PCM score row");
                PcmRequest request{r.at(0).get<unsigned>(),r.at(1).get<unsigned>(),r.at(2).get<unsigned>()};
                if(request.frame<previous||request.frame>=parsed.frames||!pcm.supportsCode(request.code)||request.volume>4)throw ResourceError(track.resource+": invalid PCM score request or unknown sample");
                previous=request.frame;parsed.pcm.push_back(request);
            }
            parsed.selectionPcm=unsigned(bounded(data.at("selection_pcm"),255));
            if(!pcm.supportsCode(parsed.selectionPcm))throw ResourceError(track.resource+": invalid PCM selection");
            parsed.parameterStart=unsigned(bounded(data.at("parameter_start"),parsed.parameters.size()));
            const auto& ticks=data.at("tick_frames");
            if(!ticks.is_array()||ticks.empty())throw ResourceError(track.resource+": missing timer updates");
            previous=0;
            for(const auto& tick:ticks){
                const auto frame=unsigned(bounded(tick,parsed.frames-1));
                if(frame<=previous)throw ResourceError(track.resource+": unordered timer updates");
                parsed.ticks.push_back(frame);
                previous=frame;
            }
            parsed.loopTick=unsigned(bounded(data.at("loop_tick"),parsed.ticks.size()-1));
            cache.emplace(id,std::move(parsed));
        }
        const bool warm=score!=nullptr;
        effects.onMusicRequest();
        wave = nullptr;
        wavePosition = 0;
        score = &cache.at(id);
        current = id;
        frame = row = pcmRow = parameterRow = scoreTick = 0;
        if(!warm){
            frameSamples=0;phase=0;sample={};chip=std::make_unique<ymfm::ym2612>(interface);chip->reset();
            write(0,0x2a,128);skipTimerAdvance=true;
            for(const auto& w:score->coldFm)write(w.port,w.reg,w.value);
        }
        parameterRow=score->parameterStart;
        applyScoreFrame(true);
    }
    void flushEffects(){
        for(const auto& request:effects.pcmRequests)pcm.request(request.code,request.attenuation);
        effects.pcmRequests.clear();
    }
    void applyScoreFrame(bool selecting=false){
        while(row<score->writes.size()&&score->writes[row].frame<=frame){const auto& w=score->writes[row++];write(w.port,w.reg,w.value);}
        if(selecting)pcm.request(score->selectionPcm);
        while(parameterRow<score->parameters.size()&&score->parameters[parameterRow].frame<=frame){const auto& p=score->parameters[parameterRow++];pcm.setAttenuation(p.value);}
        while(pcmRow<score->pcm.size()&&score->pcm[pcmRow].frame<=frame){const auto& r=score->pcm[pcmRow++];pcm.request(r.code,r.volume);}
    }
    void beginFrame(){
        if(score){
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
        }
        effects.step();for(auto value:effects.writes)psg.write(value);flushEffects();
    }
};
AudioEngine::AudioEngine(const ResourceBundle& resources):impl(std::make_unique<Impl>(resources)){}
AudioEngine::~AudioEngine()=default;
void AudioEngine::play(MusicId music){impl->select(music);}
void AudioEngine::play(PsgCommand command) {
    const bool pcm = impl->effects.request(command);
    impl->flushEffects();
    if(pcm) {
        // Native samples reach the YM2612 DAC directly. Keep the DAC enabled
        // and routed to both speakers even while an FM score owns channel 6.
        impl->write(0, 0x2b, 128);
        impl->write(1, 0xb6, 192);
    } else if(!impl->score && !impl->wave) {
        impl->write(0, 0x2b, 128);
        impl->write(1, 0xb6, 192);
    }
}
void AudioEngine::stop() {
    impl->pcm.reset();
    impl->pcmTime = impl->pcmClock = impl->phase = 0;
    impl->frameSamples = 0;
    impl->sample = {};
    impl->effects.reset();
    impl->initializePsg();
    impl->score = nullptr;
    impl->wave = nullptr;
    impl->wavePosition = 0;
    impl->current.reset();
    impl->chip->reset();
    impl->timerValue = impl->timerControl = impl->scoreTick = 0;
    impl->timerElapsed = 0;
    impl->timerFlag = false;
    impl->skipTimerAdvance = true;
}
uint64_t AudioEngine::pcmWrites()const{return impl->pcm.writeCount();}
std::optional<MusicId> AudioEngine::currentMusic()const{return impl->current;}
void AudioEngine::render(int16_t* stereo,unsigned frames){
    auto& p=*impl;
    for(unsigned i=0;i<frames;++i){
        if(p.frameSamples==0)p.beginFrame();
        p.frameSamples=(p.frameSamples+1)%735;
        int effect=p.psg.sample();
        p.pcmClock+=3579545;p.pcmTime+=p.pcmClock/44100;p.pcmClock%=44100;p.pcm.advanceTo(p.pcmTime);
        if(p.wave) {
            const auto [left, right] = p.waveSample();
            const int pcmEffect = p.pcm.playing() ? (int(p.pcm.value()) - 128) * 128 : 0;
            stereo[i * 2] = int16_t(std::clamp(left + effect + pcmEffect, -32768, 32767));
            stereo[i * 2 + 1] = int16_t(std::clamp(right + effect + pcmEffect, -32768, 32767));
            continue;
        }
        if(!p.score&&!p.pcm.playing()){stereo[i*2]=stereo[i*2+1]=int16_t(effect);continue;}
        p.write(0,0x2a,p.pcm.value());
        p.phase+=p.chip->sample_rate(7670454);
        while(p.phase>=44100){ymfm::ym2612::output_data out;p.chip->generate(&out);p.sample={out.data[0],out.data[1]};p.phase-=44100;}
        for(unsigned ch=0;ch<2;++ch)stereo[i*2+ch]=int16_t(std::clamp(p.sample[ch]+effect,-32768,32767));
    }
}
}
