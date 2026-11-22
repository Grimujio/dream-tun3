#pragma once
#include "tt/audio/requests.hpp"
#include <optional>
#include <filesystem>
#include <memory>
#include <vector>
namespace tt {
// Editable, offline-extracted FM register score; no ROM/CPU at runtime.
class OriginalAudio {
public:
    explicit OriginalAudio(const std::filesystem::path& content);
    ~OriginalAudio();
    OriginalAudio(const OriginalAudio&)=delete;
    OriginalAudio& operator=(const OriginalAudio&)=delete;
    void play(MusicId music);
    void stop();
    void play(SoundId sound);
    void render(int16_t* stereo,unsigned frames);
    std::optional<MusicId> currentMusic() const;
    uint64_t pcmWrites() const;
private:
    struct Impl;std::unique_ptr<Impl> impl;
};
}
