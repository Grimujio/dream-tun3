#pragma once
#include "tt/audio/requests.hpp"
#include <optional>
#include <memory>
namespace tt {
class ResourceBundle;
// Music and sound effects play from audio files through one multi-track mixer.
class AudioEngine {
public:
    static constexpr unsigned sampleRate = 44100;
    explicit AudioEngine(const ResourceBundle& resources);
    ~AudioEngine();
    AudioEngine(const AudioEngine&)=delete;
    AudioEngine& operator=(const AudioEngine&)=delete;
    void play(MusicId music);
    void stop();
    void play(SoundCommand command);
    void render(int16_t* stereo,unsigned frames);
    std::optional<MusicId> currentMusic() const;
private:
    struct Impl;std::unique_ptr<Impl> impl;
};
}
