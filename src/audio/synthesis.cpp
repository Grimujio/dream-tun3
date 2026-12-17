#include "tt/audio/audio.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/content/audio_requests.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt {
struct AudioEngine::Impl {
    struct Wave {
        struct Frame {
            int16_t left, right;
        };
        std::vector<Frame> frames;
        unsigned sampleRate = 44100;
        // Source frame a music file wraps to when it ends; the loop runs to the end of the file.
        double loopStart = 0;
    };
    struct MusicEntry {
        std::string resource;
        unsigned loopFrame = 0;
    };
    struct Voice {
        const Wave* wave = nullptr;
        double position = 0;
        uint64_t sequence = 0;
    };
    struct CachedMusic {
        Wave wave;
        uint64_t lastUsed = 0;
    };
    // Sound effects never preempt each other or the music: every request starts
    // its own voice, and only a full set of voices replaces the one closest to
    // its end.
    static constexpr std::size_t voiceCount = 8;
    // Keep the most recent tracks warm (e.g. overworld, town, dungeon, battle,
    // victory) without retaining every decoded music file for the whole session.
    static constexpr std::size_t musicCacheLimit = 8;
    ResourceBundle resources;
    std::map<MusicId, MusicEntry> tracks;
    std::map<MusicId, CachedMusic> musicCache;
    uint64_t musicUseCounter = 0;
    std::vector<std::string> sounds;
    std::map<std::string, Wave> soundCache;
    const Wave* music = nullptr;
    double musicPosition = 0;
    std::optional<MusicId> current;
    std::array<Voice, voiceCount> voices{};
    uint64_t nextVoiceSequence = 0;
    explicit Impl(const ResourceBundle& bundle) : resources(bundle) {
        readTracks();
        readSounds();
    }
    std::string audioFile(const Json& field) const {
        const auto name = field.get<std::string>();
        const auto path = fs::u8path(name);
        if(name.empty() || path.filename() != path || path.extension() != ".wav" ||
           !resources.contains("assets/audio/" + name))
            throw ResourceError("Invalid audio resource reference: " + name);
        return "assets/audio/" + name;
    }
    std::string soundFile(const Json& field) const {
        const auto name = field.get<std::string>();
        const auto path = fs::u8path(name);
        if(name.empty() || path.parent_path() != fs::u8path("assets/sfx") || path.filename().empty() ||
           path.filename() == "." || path.filename() == ".." || path.extension() != ".wav" || !resources.contains(name))
            throw ResourceError("Invalid sound resource reference: " + name);
        return name;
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
    static Wave readWave(const std::string& data, const std::string& source) {
        const auto layout = validateWaveHeader(data, source);
        Wave wave;
        wave.sampleRate = layout.rate;
        const size_t count = layout.sampleBytes / layout.frameBytes;
        static_assert(sizeof(Wave::Frame) == 4, "Wave::Frame must match tightly packed 16-bit stereo PCM");
        if(layout.bits == 16 && layout.channels == 2) {
            wave.frames.resize(count);
            std::memcpy(wave.frames.data(), layout.samples, layout.sampleBytes);
            return wave;
        }
        wave.frames.reserve(count);
        for(size_t offset = 0; offset < layout.sampleBytes; offset += layout.frameBytes) {
            const auto sample = [&](unsigned channel) {
                const char* at = layout.samples + offset + channel * (layout.bits / 8);
                if(layout.bits == 8) return int16_t((int(uint8_t(*at)) - 128) * 256);
                return static_cast<int16_t>(uint16_t(uint8_t(at[0])) | (uint16_t(uint8_t(at[1])) << 8));
            };
            const auto left = sample(0);
            wave.frames.push_back({ left, layout.channels == 2 ? sample(1) : left });
        }
        return wave;
    }
    // Linear interpolation between source frames; `following` is the frame the
    // source continues with after the last one.
    static std::pair<int, int> interpolate(const Wave& wave, double position, size_t following) {
        const auto index = size_t(position);
        const auto next = index + 1 < wave.frames.size() ? index + 1 : following;
        const auto fraction = position - double(index);
        const auto mix = [&](int16_t first, int16_t second) {
            return int(double(first) * (1 - fraction) + double(second) * fraction);
        };
        return { mix(wave.frames[index].left, wave.frames[next].left),
                 mix(wave.frames[index].right, wave.frames[next].right) };
    }
    std::pair<int, int> musicSample() {
        const auto& frames = music->frames;
        const double size = double(frames.size());
        if(musicPosition >= size)
            musicPosition = music->loopStart + std::fmod(musicPosition - size, size - music->loopStart);
        const auto result = interpolate(*music, musicPosition, size_t(music->loopStart));
        musicPosition += double(music->sampleRate) / double(AudioEngine::sampleRate);
        return result;
    }
    static std::pair<int, int> voiceSample(Voice& voice) {
        const auto result = interpolate(*voice.wave, voice.position, voice.wave->frames.size() - 1);
        voice.position += double(voice.wave->sampleRate) / double(AudioEngine::sampleRate);
        return result;
    }
    static bool finished(const Voice& voice) {
        return !voice.wave || voice.position >= double(voice.wave->frames.size());
    }
    static double remainingSeconds(const Voice& voice) {
        return (double(voice.wave->frames.size()) - voice.position) / double(voice.wave->sampleRate);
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
                const auto path = audioFile(row.at("file"));
                const auto loopFrame = unsigned(bounded(row.at("loop_frame"), 1000000));
                if(!tracks.emplace(id, MusicEntry{ path, loopFrame }).second)
                    throw std::runtime_error("Duplicate music ID " + std::to_string(unsigned(id)));
            }
        } catch(const Json::exception& error) {
            throw ResourceError(source + ": " + error.what());
        } catch(const std::runtime_error& error) { throw ResourceError(source + ": " + error.what()); }
    }
    void readSounds() {
        std::string source = "sfx.json";
        try {
            const auto& document = resources.json(source);
            const auto& rows = document.at("sounds");
            if(document.at("schema") != 1 || !rows.is_array() || rows.empty())
                throw std::runtime_error("Invalid sound catalog");
            for(const auto& row : rows) {
                if(!row.at("id").is_number_unsigned() || row.at("id").get<std::size_t>() != sounds.size() ||
                   sounds.size() > std::numeric_limits<uint16_t>::max())
                    throw std::runtime_error("Sound IDs must be 0..n-1 in order");
                sounds.push_back(soundFile(row.at("file")));
            }
        } catch(const Json::exception& error) {
            throw ResourceError(source + ": " + error.what());
        } catch(const std::runtime_error& error) { throw ResourceError(source + ": " + error.what()); }
    }
    // Changing the music never touches a playing sound effect.
    void select(MusicId id) {
        const auto found = tracks.find(id);
        if(found == tracks.end()) throw std::runtime_error("Unknown music ID " + std::to_string(unsigned(id)));
        auto cached = musicCache.find(id);
        if(cached == musicCache.end()) {
            auto wave = readWave(resources.bytes(found->second.resource), found->second.resource);
            wave.loopStart = double(found->second.loopFrame) * double(wave.sampleRate) / 60.0;
            if(wave.loopStart >= double(wave.frames.size()))
                throw ResourceError(found->second.resource + ": loop frame is outside the track");
            if(musicCache.size() >= musicCacheLimit) {
                auto oldest = musicCache.begin();
                for(auto it = std::next(oldest); it != musicCache.end(); ++it)
                    if(it->second.lastUsed < oldest->second.lastUsed) oldest = it;
                if(music == &oldest->second.wave) music = nullptr;
                musicCache.erase(oldest);
            }
            cached = musicCache.emplace(id, CachedMusic{ std::move(wave), 0 }).first;
        }
        cached->second.lastUsed = ++musicUseCounter;
        music = &cached->second.wave;
        musicPosition = 0;
        current = id;
    }
    void start(SoundCommand command) {
        if(command.id >= sounds.size()) throw std::runtime_error("Unknown sound ID " + std::to_string(command.id));
        const auto& resource = sounds[command.id];
        auto cached = soundCache.find(resource);
        if(cached == soundCache.end())
            cached = soundCache.emplace(resource, readWave(resources.bytes(resource), resource)).first;
        Voice* target = &voices[0];
        for(auto& voice : voices) {
            if(finished(voice)) {
                target = &voice;
                break;
            }
            const double voiceLeft = remainingSeconds(voice);
            const double targetLeft = remainingSeconds(*target);
            if(voiceLeft < targetLeft || (voiceLeft == targetLeft && voice.sequence < target->sequence))
                target = &voice;
        }
        target->wave = &cached->second;
        target->position = 0;
        target->sequence = ++nextVoiceSequence;
    }
};
AudioEngine::AudioEngine(const ResourceBundle& resources) : impl(std::make_unique<Impl>(resources)) {}
AudioEngine::~AudioEngine() = default;
void AudioEngine::play(MusicId music) { impl->select(music); }
void AudioEngine::play(SoundCommand command) { impl->start(command); }
void AudioEngine::stop() {
    impl->music = nullptr;
    impl->musicPosition = 0;
    impl->current.reset();
    for(auto& voice : impl->voices) voice = {};
}
std::optional<MusicId> AudioEngine::currentMusic() const { return impl->current; }
void AudioEngine::render(int16_t* stereo, unsigned frames) {
    auto& p = *impl;
    for(unsigned i = 0; i < frames; ++i) {
        int32_t left = 0, right = 0;
        if(p.music) {
            const auto [musicLeft, musicRight] = p.musicSample();
            left += musicLeft;
            right += musicRight;
        }
        for(auto& voice : p.voices) {
            if(Impl::finished(voice)) {
                voice.wave = nullptr;
                continue;
            }
            const auto [voiceLeft, voiceRight] = Impl::voiceSample(voice);
            left += voiceLeft;
            right += voiceRight;
        }
        stereo[i * 2] = int16_t(std::clamp(left, -32768, 32767));
        stereo[i * 2 + 1] = int16_t(std::clamp(right, -32768, 32767));
    }
}
}
