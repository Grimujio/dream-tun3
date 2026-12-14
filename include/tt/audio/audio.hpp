#pragma once
#include "tt/audio/requests.hpp"
#include <optional>
#include <memory>
namespace tt {
class ResourceBundle;
// Music plays from audio files; sound effects are synthesized from declarations.
class AudioEngine {
public:
    explicit AudioEngine(const ResourceBundle& resources);
    ~AudioEngine();
    AudioEngine(const AudioEngine&)=delete;
    AudioEngine& operator=(const AudioEngine&)=delete;
    void play(MusicId music);
    void stop();
    void play(PsgCommand command);
    void render(int16_t* stereo,unsigned frames);
    std::optional<MusicId> currentMusic() const;
    uint64_t pcmWrites() const;
private:
    struct Impl;std::unique_ptr<Impl> impl;
};
}
