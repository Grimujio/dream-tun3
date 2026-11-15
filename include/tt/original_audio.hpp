#pragma once
#include <cstdint>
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
    void select(unsigned command);
    void stop();
    void sound(unsigned command);
    void render(int16_t* stereo,unsigned frames);
    unsigned command() const;
    uint64_t pcmWrites() const;
private:
    struct Impl;std::unique_ptr<Impl> impl;
};
}
