#pragma once
#include "tt/original_audio.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
// WinMM owns only device buffers. Score timing and synthesis remain portable.
inline void scaleAudioSamples(int16_t* samples,size_t count,unsigned volumePercent){
    const unsigned volume=std::min(volumePercent,100u);
    if(volume==0){std::fill(samples,samples+count,int16_t(0));return;}
    if(volume==100)return;
    for(size_t i=0;i<count;++i)
        samples[i]=int16_t((int32_t(samples[i])*int32_t(volume))/100);
}
class NativeAudioDevice {
    struct Buffer {std::array<int16_t,1470> samples{};WAVEHDR header{};};
    std::array<Buffer,8> buffers;
    HWAVEOUT device=nullptr;
    tt::OriginalAudio synth;
    bool paused=true,lastMuted=false;
    unsigned volumePercent=100;
    unsigned submitted=0,effectsSubmitted=0,rendered=0,backpressureResets=0;
public:
    explicit NativeAudioDevice(const tt::ResourceBundle& resources):synth(resources){
        WAVEFORMATEX format{};format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=2;format.nSamplesPerSec=44100;format.wBitsPerSample=16;format.nBlockAlign=4;format.nAvgBytesPerSec=176400;
        if(waveOutOpen(&device,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR){device=nullptr;return;}
        for(auto& b:buffers){b.header.lpData=reinterpret_cast<LPSTR>(b.samples.data());b.header.dwBufferLength=DWORD(b.samples.size()*sizeof(int16_t));
            if(waveOutPrepareHeader(device,&b.header,sizeof b.header)!=MMSYSERR_NOERROR){close();return;}}
        waveOutPause(device);
    }
    ~NativeAudioDevice(){close();}
    bool available()const{return device!=nullptr;}
    unsigned volume()const{return volumePercent;}
    void setVolume(unsigned percent){volumePercent=std::min(percent,100u);}
    unsigned blocksSubmitted()const{return submitted;}
    unsigned soundCommandsSubmitted()const{return effectsSubmitted;}
    unsigned framesRendered()const{return rendered;}
    unsigned overflowResets()const{return backpressureResets;}
    unsigned bufferCapacity()const{return unsigned(buffers.size());}
    uint64_t pcmWrites()const{return synth.pcmWrites();}
    uint64_t playedSamples()const{MMTIME time{};time.wType=TIME_SAMPLES;if(!device||waveOutGetPosition(device,&time,sizeof time)!=MMSYSERR_NOERROR)return 0;if(time.wType==TIME_SAMPLES)return time.u.sample;if(time.wType==TIME_BYTES)return time.u.cb/4;return 0;}
    void close(){if(device){waveOutReset(device);for(auto& b:buffers)if(b.header.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(device,&b.header,sizeof b.header);waveOutClose(device);device=nullptr;}}
    void stop(){if(device){waveOutReset(device);waveOutPause(device);}synth.stop();paused=true;}
    void pump(std::vector<tt::PlaybackRequest>& requests,bool enabled,bool muted=false,bool advance=true){
        if(!enabled){if(device&&!paused)waveOutPause(device);paused=true;return;}
        if(device&&muted!=lastMuted){waveOutReset(device);if(!paused)waveOutRestart(device);}lastMuted=muted;
        if(!advance)return;
        for(const auto& request:requests){
            if(const auto music=std::get_if<tt::MusicId>(&request)){
                if(device){waveOutReset(device);if(!paused)waveOutRestart(device);}
                synth.play(*music);
            }else{
                synth.play(std::get<tt::SoundId>(request));
                ++effectsSubmitted;
            }
        }
        requests.clear();
        if(!device)return;
        if(paused){waveOutRestart(device);paused=false;}
        Buffer* next=nullptr;for(auto& b:buffers)if(!(b.header.dwFlags&WHDR_INQUEUE)){next=&b;break;}
        // A stalled UI may produce several catch-up ticks at once. Retain the
        // current audio timeline rather than accumulating unbounded latency.
        if(!next){waveOutReset(device);waveOutRestart(device);++backpressureResets;next=&buffers.front();}
        synth.render(next->samples.data(),735);++rendered;
        if(muted)next->samples.fill(0);
        else scaleAudioSamples(next->samples.data(),next->samples.size(),volumePercent);
        if(waveOutWrite(device,&next->header,sizeof next->header)!=MMSYSERR_NOERROR){close();return;}
        ++submitted;
    }
};
