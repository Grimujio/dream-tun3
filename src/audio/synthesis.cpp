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
#include <stdexcept>

namespace tt {
struct AudioEngine::Impl {
    struct WaveTrack {
        struct Frame {
            int16_t left, right;
        };
        std::vector<Frame> frames;
        unsigned sampleRate = 44100;
        // Source frame the file wraps to when it ends; the loop runs to the end of the file.
        double loopStart = 0;
    };
    struct WaveTrackEntry {
        std::string resource;
        unsigned loopFrame = 0;
    };
    ResourceBundle resources;
    PcmPlayer pcm;
    PsgDriver effects;
    PsgSynth psg;
    std::map<MusicId, WaveTrackEntry> tracks;
    std::map<MusicId, WaveTrack> waveCache;
    ymfm::ymfm_interface interface;
    std::unique_ptr<ymfm::ym2612> chip = std::make_unique<ymfm::ym2612>(interface);
    const WaveTrack* wave = nullptr;
    std::optional<MusicId> current;
    double wavePosition = 0;
    unsigned frameSamples = 0;
    uint64_t pcmClock = 0, pcmTime = 0, phase = 0;
    std::array<int32_t, 2> sample{};
    explicit Impl(const ResourceBundle& bundle) : resources(bundle), pcm(resources), effects(resources, pcm) {
        readTracks();
        chip->reset();
        initializePsg();
    }
    std::string audioFile(const Json& field, const std::string& extension) const {
        const auto name = field.get<std::string>();
        const auto path = fs::u8path(name);
        if(name.empty() || path.filename() != path || path.extension() != extension ||
           !resources.contains("assets/audio/" + name))
            throw ResourceError("Invalid audio resource reference: " + name);
        return "assets/audio/" + name;
    }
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
        const double size = double(frames.size());
        if(wavePosition >= size)
            wavePosition = wave->loopStart + std::fmod(wavePosition - size, size - wave->loopStart);
        const auto index = size_t(wavePosition);
        const auto next = index + 1 < frames.size() ? index + 1 : size_t(wave->loopStart);
        const auto fraction = wavePosition - double(index);
        const auto mix = [&](int16_t first, int16_t second) {
            return int(double(first) * (1 - fraction) + double(second) * fraction);
        };
        const auto result = std::pair<int, int>{ mix(frames[index].left, frames[next].left),
                                                 mix(frames[index].right, frames[next].right) };
        wavePosition += double(wave->sampleRate) / 44100.0;
        return result;
    }
    void readTracks() {
        using json_checks::bounded;
        std::string source = "assets/audio/manifest.json";
        try {
            const auto& manifest = resources.json(source);
            const auto& rows = manifest.at("tracks");
            if(manifest.at("schema") != 1 || !rows.is_array() || rows.empty())
                throw std::runtime_error("Invalid music catalog");
            for(const auto& row : rows) {
                const auto id = readMusicId(row.at("command"));
                const auto path = audioFile(row.at("file"), ".wav");
                const auto loopFrame = unsigned(bounded(row.at("loop_frame"), 1000000));
                if(!tracks.emplace(id, WaveTrackEntry{ path, loopFrame }).second)
                    throw std::runtime_error("Duplicate music ID " + std::to_string(unsigned(id)));
            }
        } catch(const Json::exception& error) {
            throw ResourceError(source + ": " + error.what());
        } catch(const std::runtime_error& error) { throw ResourceError(source + ": " + error.what()); }
    }
    void initializePsg() {
        psg.reset();
        // Original global 1E7618 setup. E7 selects the game's tone2-driven
        // white noise; ordinary music requests must not repeat this reset.
        for(uint8_t value : { 0x9f, 0xbf, 0xdf, 0xff, 0xe7 }) psg.write(value);
    }
    void write(unsigned port, unsigned reg, unsigned value) {
        chip->write(port * 2, uint8_t(reg));
        chip->write(port * 2 + 1, uint8_t(value));
    }
    void select(MusicId id) {
        const auto found = tracks.find(id);
        if(found == tracks.end()) throw std::runtime_error("Unknown music ID " + std::to_string(unsigned(id)));
        auto cached = waveCache.find(id);
        if(cached == waveCache.end()) {
            auto track = readWave(resources.bytes(found->second.resource), found->second.resource);
            track.loopStart = double(found->second.loopFrame) * double(track.sampleRate) / 60.0;
            if(track.loopStart >= double(track.frames.size()))
                throw ResourceError(found->second.resource + ": loop frame is outside the track");
            cached = waveCache.emplace(id, std::move(track)).first;
        }
        effects.onMusicRequest();
        wave = &cached->second;
        wavePosition = 0;
        current = id;
    }
    void flushEffects() {
        for(const auto& request : effects.pcmRequests) pcm.request(request.code, request.attenuation);
        effects.pcmRequests.clear();
    }
    void beginFrame() {
        effects.step();
        for(auto value : effects.writes) psg.write(value);
        flushEffects();
    }
};
AudioEngine::AudioEngine(const ResourceBundle& resources) : impl(std::make_unique<Impl>(resources)) {}
AudioEngine::~AudioEngine() = default;
void AudioEngine::play(MusicId music) { impl->select(music); }
void AudioEngine::play(PsgCommand command) {
    const bool pcm = impl->effects.request(command);
    impl->flushEffects();
    if(pcm) {
        // Native samples reach the YM2612 DAC directly. Keep the DAC enabled
        // and routed to both speakers even while music is playing.
        impl->write(0, 0x2b, 128);
        impl->write(1, 0xb6, 192);
    } else if(!impl->wave) {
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
    impl->wave = nullptr;
    impl->wavePosition = 0;
    impl->current.reset();
    impl->chip->reset();
}
uint64_t AudioEngine::pcmWrites() const { return impl->pcm.writeCount(); }
std::optional<MusicId> AudioEngine::currentMusic() const { return impl->current; }
void AudioEngine::render(int16_t* stereo, unsigned frames) {
    auto& p = *impl;
    for(unsigned i = 0; i < frames; ++i) {
        if(p.frameSamples == 0) p.beginFrame();
        p.frameSamples = (p.frameSamples + 1) % 735;
        int effect = p.psg.sample();
        p.pcmClock += 3579545;
        p.pcmTime += p.pcmClock / 44100;
        p.pcmClock %= 44100;
        p.pcm.advanceTo(p.pcmTime);
        if(p.wave) {
            const auto [left, right] = p.waveSample();
            const int pcmEffect = p.pcm.playing() ? (int(p.pcm.value()) - 128) * 128 : 0;
            stereo[i * 2] = int16_t(std::clamp(left + effect + pcmEffect, -32768, 32767));
            stereo[i * 2 + 1] = int16_t(std::clamp(right + effect + pcmEffect, -32768, 32767));
            continue;
        }
        if(!p.pcm.playing()) {
            stereo[i * 2] = stereo[i * 2 + 1] = int16_t(effect);
            continue;
        }
        // Without music, native samples still reach the output through the YM2612 DAC.
        p.write(0, 0x2a, p.pcm.value());
        p.phase += p.chip->sample_rate(7670454);
        while(p.phase >= 44100) {
            ymfm::ym2612::output_data out;
            p.chip->generate(&out);
            p.sample = { out.data[0], out.data[1] };
            p.phase -= 44100;
        }
        for(unsigned ch = 0; ch < 2; ++ch)
            stereo[i * 2 + ch] = int16_t(std::clamp(p.sample[ch] + effect, -32768, 32767));
    }
}
}
