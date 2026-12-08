#pragma once
#include "tt/world/session.hpp"
namespace tt {
inline constexpr unsigned worldSaveVersion = 12;
inline constexpr unsigned oldestWorldSaveVersion = 10;
inline constexpr char worldSaveEnvelope[]="tunshi-world-v8";

// The host supplies a directory. Tests never discover an OS/user save path.
class WorldSaveSlots {
public:
    WorldSaveSlots(const Content& content,fs::path directory):content(content),directory(std::move(directory)){}
    fs::path path(unsigned slot) const;
    void save(unsigned slot,const WorldSession& world) const;
    std::unique_ptr<WorldSession> load(unsigned slot,bool emptyStartsNewGame=false) const;
    std::array<RecordPreview,3> previews() const;
private:
    const Content& content;
    fs::path directory;
};
}
