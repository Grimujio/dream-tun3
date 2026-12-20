#pragma once
#include "tt/audio/audio.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

// SDL3 audio stream owns only device output. Audio decoding and mixing remain portable.
inline void scaleAudioSamples(int16_t* samples, size_t count, unsigned volumePercent) {
    const unsigned volume = std::min(volumePercent, 100u);
    if(volume == 0) {
        std::fill(samples, samples + count, int16_t(0));
        return;
    }
    if(volume == 100) return;
    for(size_t i = 0; i < count; ++i) samples[i] = int16_t((int32_t(samples[i]) * int32_t(volume)) / 100);
}

class SdlAudioDevice {
    static constexpr unsigned kFrameSamples = tt::AudioEngine::sampleRate / 60;
    static constexpr unsigned kFrameValues = kFrameSamples * 2;
    static constexpr int kFrameBytes = int(kFrameValues * sizeof(int16_t));
    static constexpr unsigned kBufferBlocks = 3;
    static constexpr int kMaxQueuedBytes = int(kBufferBlocks) * kFrameBytes;

    SDL_AudioStream* stream = nullptr;
    bool initialized = false;
    tt::AudioEngine synth;
    std::array<int16_t, kFrameValues> scratch{};
    bool paused = true, lastMuted = false;
    unsigned volumePercent = 100;
    unsigned submitted = 0, effectsSubmitted = 0, rendered = 0, backpressureResets = 0;
    uint64_t playedBytesBase = 0;
    uint64_t queuedBytesPut = 0;

    void flushConsumedToBase() {
        if(!stream) return;
        const int queued = SDL_GetAudioStreamQueued(stream);
        const uint64_t remaining = queued > 0 ? uint64_t(queued) : 0u;
        if(queuedBytesPut > remaining) playedBytesBase += queuedBytesPut - remaining;
        queuedBytesPut = remaining;
    }
    void clearStream() {
        if(!stream) return;
        flushConsumedToBase();
        SDL_ClearAudioStream(stream);
        queuedBytesPut = 0;
    }

public:
    explicit SdlAudioDevice(const tt::ResourceBundle& resources) : synth(resources) {
        if(!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
        initialized = true;
        const SDL_AudioSpec spec{ SDL_AUDIO_S16, 2, int(tt::AudioEngine::sampleRate) };
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if(!stream) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            initialized = false;
            return;
        }
        SDL_PauseAudioStreamDevice(stream);
    }
    SdlAudioDevice(const SdlAudioDevice&) = delete;
    SdlAudioDevice& operator=(const SdlAudioDevice&) = delete;
    ~SdlAudioDevice() { close(); }

    bool available() const { return stream != nullptr; }
    unsigned volume() const { return volumePercent; }
    void setVolume(unsigned percent) { volumePercent = std::min(percent, 100u); }
    unsigned blocksSubmitted() const { return submitted; }
    unsigned soundCommandsSubmitted() const { return effectsSubmitted; }
    unsigned framesRendered() const { return rendered; }
    unsigned overflowResets() const { return backpressureResets; }
    unsigned bufferCapacity() const { return kBufferBlocks; }
    uint64_t playedSamples() const {
        if(!stream) return playedBytesBase / 4;
        const int queued = SDL_GetAudioStreamQueued(stream);
        const uint64_t remaining = queued > 0 ? uint64_t(queued) : 0u;
        const uint64_t consumed = queuedBytesPut > remaining ? queuedBytesPut - remaining : 0u;
        return (playedBytesBase + consumed) / 4;
    }
    void close() {
        if(stream) {
            flushConsumedToBase();
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
            queuedBytesPut = 0;
        }
        if(initialized) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            initialized = false;
        }
    }
    void stop() {
        if(stream) {
            clearStream();
            SDL_PauseAudioStreamDevice(stream);
        }
        synth.stop();
        paused = true;
    }
    void pump(std::vector<tt::PlaybackRequest>& requests, bool enabled, bool muted = false, bool advance = true) {
        if(!enabled) {
            if(stream && !paused) SDL_PauseAudioStreamDevice(stream);
            paused = true;
            return;
        }
        if(stream && muted != lastMuted) clearStream();
        lastMuted = muted;
        if(!advance) return;
        if(!stream) {
            requests.clear();
            return;
        }
        bool hasNewSfx = false;
        for(const auto& request : requests) {
            if(const auto music = std::get_if<tt::MusicId>(&request)) {
                // Changing the music keeps the queued audio: a sound effect
                // already in flight must not be cut off by the next track.
                synth.play(*music);
            } else {
                synth.play(std::get<tt::SoundCommand>(request));
                ++effectsSubmitted;
                hasNewSfx = true;
            }
        }
        requests.clear();
        if(paused) {
            SDL_ResumeAudioStreamDevice(stream);
            paused = false;
        }
        // Keep queued audio tightly bounded so menu and battle SFX play promptly
        // without waiting behind catch-up or clock-drift backlog.
        const int queued = SDL_GetAudioStreamQueued(stream);
        if(queued >= kMaxQueuedBytes || (hasNewSfx && queued > kFrameBytes * 2)) {
            clearStream();
            ++backpressureResets;
        }
        synth.render(scratch.data(), kFrameSamples);
        ++rendered;
        if(muted)
            scratch.fill(0);
        else
            scaleAudioSamples(scratch.data(), scratch.size(), volumePercent);
        if(!SDL_PutAudioStreamData(stream, scratch.data(), kFrameBytes)) {
            close();
            return;
        }
        queuedBytesPut += uint64_t(kFrameBytes);
        ++submitted;
    }
};
