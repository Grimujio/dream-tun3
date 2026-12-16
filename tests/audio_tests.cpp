#include "tt/audio/audio.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
#include "story_checkpoint_fixture.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>
namespace {
void check(bool c, const char* m) {
    if(!c) throw std::runtime_error(m);
}
// Frame count of a stereo 16-bit WAV, read from its data chunk.
size_t waveFrames(const std::string& bytes) {
    size_t position = 12, frames = 0;
    while(position + 8 <= bytes.size()) {
        const char* chunk = bytes.data() + position;
        const size_t size = size_t(uint8_t(chunk[4])) | (size_t(uint8_t(chunk[5])) << 8) |
                            (size_t(uint8_t(chunk[6])) << 16) | (size_t(uint8_t(chunk[7])) << 24);
        position += 8;
        if(!std::memcmp(chunk, "data", 4)) frames = size / 4;
        position += size + (size & 1);
    }
    return frames;
}
void word(std::ofstream& f, uint32_t v, unsigned n) {
    for(unsigned i = 0; i < n; ++i) f.put(char(v >> (i * 8)));
}
void append16(std::string& out, unsigned value) {
    out.push_back(char(value & 255));
    out.push_back(char((value >> 8) & 255));
}
void append32(std::string& out, unsigned value) {
    append16(out, value & 0xffff);
    append16(out, value >> 16);
}
std::string chunk(const char* id, const std::string& payload, bool pad = true) {
    std::string result(id, 4);
    append32(result, unsigned(payload.size()));
    result += payload;
    if(pad && (payload.size() & 1)) result.push_back('\0');
    return result;
}
std::string waveFile(const std::string& chunks) {
    std::string result("RIFF", 4);
    append32(result, unsigned(chunks.size() + 4));
    result += "WAVE";
    return result + chunks;
}
std::string waveFormat(unsigned rate, unsigned channels, unsigned bits) {
    std::string payload;
    append16(payload, 1);
    append16(payload, channels);
    append32(payload, rate);
    append32(payload, rate * channels * (bits / 8));
    append16(payload, channels * (bits / 8));
    append16(payload, bits);
    return chunk("fmt ", payload);
}
std::string wave16Samples(unsigned frames = 800) {
    std::string samples;
    for(unsigned i = 0; i < frames; ++i) {
        const int16_t value = (i / 8) % 2 ? 9000 : -9000;
        append16(samples, unsigned(uint16_t(value)));
    }
    return samples;
}
std::string wave16Mono(unsigned rate = 8000, unsigned frames = 800) {
    return waveFile(waveFormat(rate, 1, 16) + chunk("data", wave16Samples(frames)));
}
std::string wave8MonoOdd() {
    std::string samples;
    samples.push_back(char(64));
    samples.push_back(char(192));
    samples.push_back(char(128));
    return waveFile(waveFormat(8000, 1, 8) + chunk("data", samples, false));
}
// One 60 Hz frame per step of 100, so a rendered frame identifies its source frame.
std::string waveRamp(unsigned frames = 6) {
    std::string samples;
    for(unsigned frame = 0; frame < frames; ++frame)
        for(unsigned i = 0; i < 735; ++i) append16(samples, unsigned(uint16_t(int16_t(frame * 100))));
    return waveFile(waveFormat(44100, 1, 16) + chunk("data", samples));
}
// A constant level for a whole number of 60 Hz frames.
std::string waveLevel(int16_t value, unsigned frames, unsigned rate = 44100) {
    std::string samples;
    const unsigned totalSamples = (frames * rate) / 60;
    for(unsigned i = 0; i < totalSamples; ++i) append16(samples, unsigned(uint16_t(value)));
    return waveFile(waveFormat(rate, 1, 16) + chunk("data", samples));
}
const std::string& waveManifest() {
    static const std::string manifest =
        R"({"schema":1,"tracks":[{"command":200,"file":"wave-test.wav","loop_frame":0},{"command":201,"file":"ramp-test.wav","loop_frame":4}]})";
    return manifest;
}
// Signal N names sound N except the door sound, which is command 13; 10..12 are
// spare commands. The a/b files last two and three frames at +1000/-1000, the
// long files ten frames at 500.
const std::string& soundCatalog() {
    static const std::string catalog =
        R"({"schema":1,"signals":["enemy_attack","field_recovery","confirm","cursor","progress","treasure_open","enemy_defeated","rejected","battle_cursor","falling","door_open"],"sounds":[)"
        R"({"id":0,"signal":"enemy_attack","usage":"fixture","file":"assets/sfx/a.wav"},)"
        R"({"id":1,"signal":"field_recovery","usage":"fixture","file":"assets/sfx/b.wav"},)"
        R"({"id":2,"signal":"confirm","usage":"fixture","file":"assets/sfx/a2.wav"},)"
        R"({"id":3,"signal":"cursor","usage":"fixture","file":"assets/sfx/b2.wav"},)"
        R"({"id":4,"signal":"progress","usage":"fixture","file":"assets/sfx/long.wav"},)"
        R"({"id":5,"signal":"treasure_open","usage":"fixture","file":"assets/sfx/silent.wav"},)"
        R"({"id":6,"signal":"enemy_defeated","usage":"fixture","file":"assets/sfx/a3.wav"},)"
        R"({"id":7,"signal":"rejected","usage":"fixture","file":"assets/sfx/b3.wav"},)"
        R"({"id":8,"signal":"battle_cursor","usage":"fixture","file":"assets/sfx/long2.wav"},)"
        R"({"id":9,"signal":"falling","usage":"fixture","file":"assets/sfx/silent2.wav"},)"
        R"({"id":10,"signal":null,"usage":"fixture","file":"assets/sfx/long3.wav"},)"
        R"({"id":11,"signal":null,"usage":"fixture","file":"assets/sfx/long4.wav"},)"
        R"({"id":12,"signal":null,"usage":"fixture","file":"assets/sfx/long5.wav"},)"
        R"({"id":13,"signal":"door_open","usage":"fixture","file":"assets/sfx/long6.wav"},)"
        R"({"id":14,"signal":null,"usage":"fixture","file":"assets/sfx/long_half_rate.wav"},)"
        R"({"id":15,"signal":null,"usage":"fixture","file":"assets/sfx/a.wav"}]})";
    return catalog;
}
std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    check(at != std::string::npos, "Fixture text to replace is missing");
    return text.replace(at, from.size(), to);
}
void writeAudioFixture(const tt::fs::path& path, const std::string& bytes) {
    tt::fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(bytes.data(), std::streamsize(bytes.size()));
    check(bool(output), "Cannot write audio fixture");
}
void writeWaveBundle(const tt::fs::path& root, const std::string& wave, const std::string& manifest = waveManifest(),
                     const std::string& catalog = soundCatalog()) {
    const std::vector<std::pair<std::string, std::string>> files = {
        { "font_glyphs.json", R"({"schema":1,"glyphs":{}})" },
        { "sfx.json", catalog },
        { "assets/sfx/a.wav", waveLevel(1000, 2) },
        { "assets/sfx/a2.wav", waveLevel(1000, 2) },
        { "assets/sfx/a3.wav", waveLevel(1000, 2) },
        { "assets/sfx/b.wav", waveLevel(-1000, 3) },
        { "assets/sfx/b2.wav", waveLevel(-1000, 3) },
        { "assets/sfx/b3.wav", waveLevel(-1000, 3) },
        { "assets/sfx/long.wav", waveLevel(500, 10) },
        { "assets/sfx/long2.wav", waveLevel(500, 10) },
        { "assets/sfx/long3.wav", waveLevel(500, 10) },
        { "assets/sfx/long4.wav", waveLevel(500, 10) },
        { "assets/sfx/long5.wav", waveLevel(500, 10) },
        { "assets/sfx/long6.wav", waveLevel(500, 10) },
        { "assets/sfx/long_half_rate.wav", waveLevel(200, 10, 22050) },
        { "assets/sfx/silent.wav", waveLevel(0, 1) },
        { "assets/sfx/silent2.wav", waveLevel(0, 1) },
        { "assets/audio/manifest.json", manifest },
        { "assets/audio/wave-test.wav", wave },
        { "assets/audio/ramp-test.wav", waveRamp() },
    };
    tt::Json entries = tt::Json::object();
    for(const auto& [name, bytes] : files) {
        writeAudioFixture(root / tt::fs::u8path(name), bytes);
        entries[name] = { { "bytes", bytes.size() }, { "sha256", tt::sha256(bytes) } };
    }
    const tt::Json inputs = tt::Json::object();
    tt::Json document;
    document["schema"] = 3;
    document["format"] = "tunshi-resource-pack";
    document["files"] = entries;
    document["inputs"] = inputs;
    document["source_id"] = tt::sha256(inputs.dump(-1, ' ', true));
    document["content_id"] = tt::sha256(entries.dump(-1, ' ', true));
    writeAudioFixture(root / "build-manifest.json", document.dump(2));
}
bool waveRejected(const tt::fs::path& root, const std::string& wave) {
    writeWaveBundle(root, wave);
    tt::Content data(root);
    tt::ResourceBundle resources(data);
    try {
        // Tracks decode when they are first played, so the rejection happens on play.
        tt::AudioEngine audio(resources);
        audio.play(tt::MusicId(200));
    } catch(const tt::ResourceError&) { return true; }
    return false;
}
bool catalogRejected(const tt::fs::path& root, const std::string& manifest) {
    writeWaveBundle(root, wave16Mono(), manifest);
    tt::Content data(root);
    tt::ResourceBundle resources(data);
    try {
        tt::AudioEngine audio(resources);
    } catch(const tt::ResourceError&) { return true; }
    return false;
}
bool soundCatalogRejected(const tt::fs::path& root, const std::string& catalog) {
    writeWaveBundle(root, wave16Mono(), waveManifest(), catalog);
    tt::Content data(root);
    tt::ResourceBundle resources(data);
    try {
        tt::AudioEngine audio(resources);
    } catch(const tt::ResourceError&) { return true; }
    return false;
}
bool signalOrderRejected(const tt::fs::path& root, const std::string& catalog) {
    writeWaveBundle(root, wave16Mono(), waveManifest(), catalog);
    tt::Content data(root);
    try {
        data.soundCommand(tt::SoundSignal::Confirm);
    } catch(const std::runtime_error&) { return true; }
    return false;
}
void testWaveLayer(const tt::fs::path& testOutput) {
    const auto valid = testOutput / "wave-valid";
    writeWaveBundle(valid, wave16Mono());
    tt::Content validData(valid);
    tt::ResourceBundle validResources(validData);
    tt::AudioEngine audio(validResources);
    auto rendered = [&](unsigned frames) {
        std::vector<int16_t> samples(frames * 2);
        audio.render(samples.data(), frames);
        const auto nonzero = std::count_if(samples.begin(), samples.end(), [](int16_t sample) { return sample != 0; });
        return std::pair(std::move(samples), nonzero);
    };
    const unsigned signalCommands[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 13 };
    for(std::size_t i = 0; i < tt::soundSignalCount; ++i)
        check(validData.soundCommand(tt::SoundSignal(uint16_t(i))).id == signalCommands[i],
              "A signal did not resolve to its declared sound");
    audio.play(tt::MusicId(200));
    check(audio.currentMusic() == tt::MusicId(200), "WAV track did not become current");
    check(rendered(735 * 8).second > 1000, "WAV track is silent");
    audio.stop();
    audio.play(tt::MusicId(200));
    auto plain = rendered(735 * 2);
    audio.stop();
    audio.play(tt::MusicId(200));
    audio.play(validData.soundCommand(tt::SoundSignal::Confirm));
    auto mixed = rendered(735 * 2);
    check(plain.first != mixed.first, "WAV playback ignored a sound effect");
    audio.play(tt::MusicId(201));
    check(audio.currentMusic() == tt::MusicId(201), "Second track did not become current after WAV");
    rendered(735);
    audio.play(tt::MusicId(200));
    check(audio.currentMusic() == tt::MusicId(200), "WAV track did not resume after the second track");
    check(rendered(735 * 4).second > 1000, "WAV track after the second track is silent");
    audio.stop();
    check(!audio.currentMusic(), "Stopped WAV track kept its identity");
    // Track 201 wraps from its end to frame 4 of a six-frame ramp.
    audio.play(tt::MusicId(201));
    std::vector<int16_t> ramp(735 * 2 * 10);
    audio.render(ramp.data(), 735 * 10);
    for(unsigned frame = 0; frame < 10; ++frame)
        check(ramp[frame * 735 * 2] == int16_t((frame < 6 ? frame : 4 + (frame - 6) % 2) * 100),
              "Loop did not wrap to the declared loop frame");
    audio.stop();

    // Two effects sum sample for sample, and each ends on its own.
    audio.play(tt::SoundCommand{ 0 });
    audio.play(tt::SoundCommand{ 1 });
    std::vector<int16_t> pair(735 * 2 * 4);
    audio.render(pair.data(), 735 * 4);
    for(unsigned i = 0; i < 735 * 4; ++i) {
        const int expected = i < 735 * 2 ? 0 : i < 735 * 3 ? -1000 : 0;
        check(pair[i * 2] == expected && pair[i * 2 + 1] == expected, "Parallel sound effects did not sum");
    }
    // A music change does not cut a playing effect: the mix stays the exact sum.
    std::vector<int16_t> effect(735 * 2 * 10), music(735 * 2 * 10), both(735 * 2 * 10);
    audio.stop();
    audio.play(tt::SoundCommand{ 4 });
    audio.render(effect.data(), 735 * 10);
    audio.stop();
    audio.render(music.data(), 735 * 2);
    audio.play(tt::MusicId(200));
    audio.render(music.data() + 735 * 2 * 2, 735 * 8);
    audio.stop();
    audio.play(tt::SoundCommand{ 4 });
    audio.render(both.data(), 735 * 2);
    audio.play(tt::MusicId(200));
    audio.render(both.data() + 735 * 2 * 2, 735 * 8);
    for(size_t i = 0; i < both.size(); ++i)
        check(int(music[i]) + int(effect[i]) == int(both[i]), "A music change cut a playing sound effect");
    // A full set of voices replaces the one closest to its end; ties evict oldest first.
    audio.stop();
    for(unsigned id : { 4u, 8u, 10u, 11u, 12u, 0u, 1u, 2u, 3u }) audio.play(tt::SoundCommand{ uint16_t(id) });
    std::vector<int16_t> burst(735 * 2);
    audio.render(burst.data(), 735);
    std::vector<int> expected(735 * 2, 0);
    // Sound 0 and sound 2 have the shortest remaining time (2 frames); 0 is older so 0 is evicted.
    for(unsigned id : { 4u, 8u, 10u, 11u, 12u, 1u, 2u, 3u }) {
        audio.stop();
        audio.play(tt::SoundCommand{ uint16_t(id) });
        std::vector<int16_t> one(735 * 2);
        audio.render(one.data(), 735);
        for(size_t i = 0; i < one.size(); ++i) expected[i] += one[i];
    }
    for(size_t i = 0; i < burst.size(); ++i)
        check(burst[i] == expected[i], "A full set of voices did not evict the shortest oldest sound");
    // Same-frame burst of 10 equal-length sounds evicts the oldest 2 in FIFO order.
    audio.stop();
    for(unsigned id : { 4u, 8u, 10u, 11u, 12u, 13u, 4u, 8u, 14u, 14u }) audio.play(tt::SoundCommand{ uint16_t(id) });
    std::vector<int16_t> fifo(735 * 2);
    audio.render(fifo.data(), 735);
    // Remaining 8 voices: 6x 500 + 2x 200 = 3400.
    for(size_t i = 0; i < fifo.size(); ++i)
        check(fifo[i] == 3400, "Equal-length burst did not evict oldest voices in FIFO order");
    // A long sound further along in sample position still has more time left than a nearly-finished short sound.
    audio.stop();
    for(unsigned id : { 4u, 8u, 10u, 11u, 12u, 13u, 14u }) audio.play(tt::SoundCommand{ uint16_t(id) });
    rendered(735 * 2); // 7 long sounds now have 8 frames remaining (position 1470 at 44.1kHz, 735 at 22.05kHz).
    audio.play(tt::SoundCommand{ 0 }); // 2-frame short sound (+1000)
    rendered(735);                     // 7 long sounds have 7 frames left; sound 0 has 1 frame left.
    audio.play(
        tt::SoundCommand{ 1 }); // -1000: must evict sound 0, keeping all 7 long sounds (6*500 + 200 - 1000 = 2200).
    std::vector<int16_t> remainingCheck(735 * 2);
    audio.render(remainingCheck.data(), 735);
    for(size_t i = 0; i < remainingCheck.size(); ++i)
        check(remainingCheck[i] == 2200, "A nearly-finished short sound was not evicted before longer sounds");
    // Two commands sharing one WAV produce identical output.
    audio.stop();
    audio.play(tt::SoundCommand{ 0 });
    auto sharedA = rendered(735 * 2);
    audio.stop();
    audio.play(tt::SoundCommand{ 15 });
    auto sharedB = rendered(735 * 2);
    check(sharedA.first == sharedB.first, "Shared WAV commands did not render identically");
    audio.stop();
    bool unknown = false;
    try {
        audio.play(tt::SoundCommand{ 16 });
    } catch(const std::runtime_error&) { unknown = true; }
    check(unknown, "An unknown sound ID was accepted");
    audio.play(tt::SoundCommand{ 4 });
    audio.stop();
    check(rendered(735).second == 0, "A stopped sound effect kept playing");

    check(
        waveRejected(testOutput / "wave-bad-rate", waveFile(waveFormat(4000, 1, 16) + chunk("data", wave16Samples()))),
        "WAV below the supported sample rate was accepted");
    check(waveRejected(testOutput / "wave-bad-align",
                       waveFile(waveFormat(8000, 2, 16) + chunk("data", std::string(6, '\0')))),
          "Misaligned WAV data was accepted");
    std::string truncated = "data";
    append32(truncated, 100);
    truncated.append(8, '\0');
    check(waveRejected(testOutput / "wave-truncated", waveFile(waveFormat(8000, 1, 16) + truncated)),
          "Truncated WAV chunk was accepted");
    check(waveRejected(testOutput / "wave-missing-fmt", waveFile(chunk("data", std::string(4, '\0')))),
          "WAV without a fmt chunk was accepted");
    check(waveRejected(testOutput / "wave-duplicate-fmt", waveFile(waveFormat(8000, 1, 16) + waveFormat(8000, 1, 16) +
                                                                   chunk("data", std::string(4, '\0')))),
          "WAV with duplicate fmt chunks was accepted");
    check(waveRejected(testOutput / "wave-duplicate-data",
                       waveFile(waveFormat(8000, 1, 16) + chunk("data", std::string(4, '\0')) +
                                chunk("data", std::string(4, '\0')))),
          "WAV with duplicate data chunks was accepted");
    check(catalogRejected(testOutput / "catalog-schema",
                          R"({"schema":2,"tracks":[{"command":200,"file":"wave-test.wav","loop_frame":0}]})"),
          "Music catalog with a stale schema was accepted");
    check(
        catalogRejected(
            testOutput / "catalog-duplicate",
            R"({"schema":1,"tracks":[{"command":200,"file":"wave-test.wav","loop_frame":0},{"command":200,"file":"ramp-test.wav","loop_frame":0}]})"),
        "Music catalog with a duplicate ID was accepted");
    check(catalogRejected(testOutput / "catalog-missing",
                          R"({"schema":1,"tracks":[{"command":200,"file":"absent.wav","loop_frame":0}]})"),
          "Music catalog with an undeclared file was accepted");
    check(catalogRejected(testOutput / "catalog-path",
                          R"({"schema":1,"tracks":[{"command":200,"file":"../wave-test.wav","loop_frame":0}]})"),
          "Music catalog with a path outside the audio directory was accepted");
    check(
        soundCatalogRejected(testOutput / "sounds-schema", replaced(soundCatalog(), R"("schema":1)", R"("schema":2)")),
        "Sound catalog with a stale schema was accepted");
    check(soundCatalogRejected(testOutput / "sounds-order", replaced(soundCatalog(), R"({"id":1,)", R"({"id":9,)")),
          "Sound catalog with unordered IDs was accepted");
    check(soundCatalogRejected(testOutput / "sounds-missing",
                               replaced(soundCatalog(), "assets/sfx/b.wav", "assets/sfx/absent.wav")),
          "Sound catalog with an undeclared file was accepted");
    check(soundCatalogRejected(testOutput / "sounds-path",
                               replaced(soundCatalog(), "assets/sfx/b.wav", "assets/audio/wave-test.wav")),
          "Sound catalog pointing outside assets/sfx was accepted");
    check(signalOrderRejected(testOutput / "sounds-signal-order",
                              replaced(soundCatalog(), R"("confirm","cursor")", R"("cursor","confirm")")),
          "Sound catalog with a reordered signal list was accepted");
    check(signalOrderRejected(testOutput / "sounds-duplicate-signal",
                              replaced(soundCatalog(), R"("id":10,"signal":null)", R"("id":10,"signal":"confirm")")),
          "Sound catalog with a duplicate signal was accepted");
    const auto odd = testOutput / "wave-odd";
    writeWaveBundle(odd, wave8MonoOdd());
    tt::Content oddData(odd);
    tt::ResourceBundle oddResources(oddData);
    tt::AudioEngine oddAudio(oddResources);
    oddAudio.play(tt::MusicId(200));
    std::vector<int16_t> oddSamples(735 * 2);
    oddAudio.render(oddSamples.data(), 735);
    check(std::any_of(oddSamples.begin(), oddSamples.end(), [](int16_t sample) { return sample != 0; }),
          "Odd-sized WAV data without a pad byte was rejected or silent");
}
} // namespace
int main(int argc, char** argv) {
    try {
        const auto testOutput = tt::fs::u8path(argv[argc - 1]);
        tt::fs::create_directories(testOutput);
        testWaveLayer(testOutput);
        tt::fs::path content = argc > 1 ? argv[1] : "content";
        tt::Content data(content);
        const tt::ResourceBundle resources(data);
        tt::AudioEngine audio(resources);
        std::vector<int16_t> pcm(44100 * 2 * 3);
        tt::Json results = tt::Json::array();
        const auto soundCount = resources.json("sfx.json").at("sounds").size();
        for(std::size_t i = 0; i < tt::soundSignalCount; ++i)
            check(data.soundCommand(tt::SoundSignal(uint16_t(i))).id < soundCount,
                  "A signal points outside the sound table");
        {
            bool unknown = false;
            try {
                audio.play(tt::SoundCommand{ uint16_t(soundCount) });
            } catch(const std::runtime_error&) { unknown = true; }
            check(unknown, "A sound ID outside the table was accepted");
        }
        // Music and sound effects are independent tracks: the mix is their exact
        // sum, whatever order the requests arrive in and whenever the music changes.
        using Schedule = std::vector<std::pair<unsigned, tt::PlaybackRequest>>;
        const auto renderSchedule = [&](std::vector<int16_t>& out, const Schedule& schedule) {
            audio.stop();
            size_t done = 0;
            for(const auto& [at, request] : schedule) {
                if(at > done) {
                    audio.render(out.data() + done * 2, unsigned(at - done));
                    done = at;
                }
                std::visit([&](const auto& value) { audio.play(value); }, request);
            }
            audio.render(out.data() + done * 2, unsigned(out.size() / 2 - done));
        };
        const auto additive = [&](Schedule music, Schedule effects, const char* message) {
            const size_t frames = 735 * 16;
            std::vector<int16_t> musicOnly(frames * 2), effectOnly(frames * 2), mixed(frames * 2);
            renderSchedule(musicOnly, music);
            renderSchedule(effectOnly, effects);
            effects.insert(effects.end(), music.begin(), music.end());
            std::stable_sort(effects.begin(), effects.end(),
                             [](const auto& left, const auto& right) { return left.first < right.first; });
            renderSchedule(mixed, effects);
            for(size_t i = 0; i < mixed.size(); ++i)
                if(int(musicOnly[i]) + int(effectOnly[i]) != int(mixed[i])) {
                    check(false, message);
                    break;
                }
        };
        const tt::SoundCommand attack{ 167 }, spear{ 79 }, defeated = data.soundCommand(tt::SoundSignal::EnemyDefeated);
        for(unsigned index = 0; index < 17; ++index) {
            const tt::MusicId music = static_cast<tt::MusicId>(index < 16 ? index : 19);
            additive({ { 0, music } }, { { 0, attack } }, "An attack sound queued before the music was dropped");
            additive({ { 0, music } }, { { 5, spear } }, "An attack sound during the music was dropped");
        }
        additive({ { 0, tt::MusicId(13) }, { 3, tt::MusicId(19) } }, { { 0, defeated } },
                 "The victory music cut the kill sound");
        additive({ { 0, tt::MusicId(13) } }, { { 0, attack }, { 0, defeated } },
                 "Concurrent battle sounds were not both played");
        // The attack sounds are real waveforms, not silence that the music would mask.
        for(const auto command : { attack, spear, defeated }) {
            audio.stop();
            audio.play(command);
            audio.render(pcm.data(), unsigned(pcm.size() / 2));
            unsigned peak = 0;
            for(auto sample : pcm) peak = std::max(peak, unsigned(std::abs(int(sample))));
            check(peak > 1000, "A battle sound effect is too quiet to hear");
        }
        for(unsigned index = 0; index < 17; ++index) {
            unsigned command = index < 16 ? index : 0x13;
            audio.stop();
            audio.play(tt::MusicId(command));
            audio.render(pcm.data(), unsigned(pcm.size() / 2));
            unsigned nonzero = 0, peak = 0;
            for(auto sample : pcm) {
                nonzero += sample != 0;
                peak = std::max(peak, unsigned(std::abs(int(sample))));
            }
            check(nonzero > 1000 && peak > 100, "Music track produced no audible signal");
            auto first = pcm;
            audio.stop();
            audio.play(tt::MusicId(command));
            audio.render(pcm.data(), unsigned(pcm.size() / 2));
            check(first == pcm, "Audio reset/replay is not deterministic");
            results.push_back({ { "command", command }, { "nonzero_samples", nonzero }, { "peak", peak } });
            if(command == 4) {
                tt::fs::create_directories(testOutput / "build");
                std::ofstream f(testOutput / "build/music4-preview.wav", std::ios::binary);
                f.write("RIFF", 4);
                word(f, 36 + uint32_t(pcm.size() * 2), 4);
                f.write("WAVEfmt ", 8);
                word(f, 16, 4);
                word(f, 1, 2);
                word(f, 2, 2);
                word(f, 44100, 4);
                word(f, 176400, 4);
                word(f, 4, 2);
                word(f, 16, 2);
                f.write("data", 4);
                word(f, uint32_t(pcm.size() * 2), 4);
                for(auto sample : pcm) word(f, uint16_t(sample), 2);
            }
        }
        audio.stop();
        audio.play(tt::MusicId(4));
        audio.render(pcm.data(), unsigned(pcm.size() / 2));
        auto reference = pcm;
        audio.stop();
        audio.play(tt::MusicId(4));
        unsigned offset = 0;
        constexpr unsigned chunks[] = { 1, 17, 735, 1024, 3, 4096 };
        unsigned chunk = 0;
        while(offset < pcm.size() / 2) {
            unsigned frames = std::min(chunks[chunk++ % 6], unsigned(pcm.size() / 2) - offset);
            audio.render(pcm.data() + offset * 2, frames);
            offset += frames;
        }
        check(reference == pcm, "Audio buffer partition changed music/effect output");
        const auto& manifest = resources.json("assets/audio/manifest.json");
        unsigned loopCases = 0;
        tt::Json loopResults = tt::Json::array();
        std::set<unsigned> availableMusic;
        for(const auto& track : manifest.at("tracks")) {
            unsigned command = track.at("command"), loopFrame = track.at("loop_frame");
            availableMusic.insert(command);
            const auto duration =
                unsigned(waveFrames(resources.bytes("assets/audio/" + track.at("file").get<std::string>())) / 735);
            audio.stop();
            audio.play(tt::MusicId(command));
            check(duration > loopFrame && loopFrame > 0, "Missing audio loop case");
            // One whole file, then the loop body once more: it must repeat the file
            // from its loop frame sample for sample.
            std::vector<int16_t> firstPass(size_t(duration) * 735 * 2), wrapped(size_t(duration - loopFrame) * 735 * 2);
            audio.render(firstPass.data(), duration * 735);
            audio.render(wrapped.data(), unsigned(wrapped.size() / 2));
            check(std::equal(wrapped.begin(), wrapped.end(),
                             firstPass.begin() + std::ptrdiff_t(size_t(loopFrame) * 735 * 2)),
                  "Loop did not repeat the track from its loop frame");
            check(audio.currentMusic() == tt::MusicId(command), "Music stopped at loop boundary");
            unsigned loopNonzero = 0;
            for(auto sample : wrapped) loopNonzero += sample != 0;
            check(loopNonzero > 1000, "Music became silent after loop boundary");
            ++loopCases;
            loopResults.push_back({ { "command", command },
                                    { "file_frames", duration },
                                    { "loop_frame", loopFrame },
                                    { "post_loop_nonzero_samples", loopNonzero } });
        }
        audio.stop();
        std::fill(pcm.begin(), pcm.end(), 1);
        audio.render(pcm.data(), 100);
        check(std::all_of(pcm.begin(), pcm.begin() + 200, [](auto x) { return x == 0; }), "Stopped music not silent");
        tt::WorldSession world(data);
        world.newGame();
        const auto& events = resources.json("events.json");
        const unsigned openingMusic =
            events.at("map_music").at(std::to_string(world.observe().at("map").get<unsigned>()));
        // Audio is published through the authored event vocabulary and read back
        // through the session's public audio port.
        const auto request = [&](const tt::Json& instruction) {
            std::string next;
            world.executeEventAction(tt::test::event(instruction), next);
        };
        auto queue = world.drainAudio();
        check(world.observe().at("music") == int(openingMusic) &&
                  queue == std::vector<tt::PlaybackRequest>{ tt::MusicId(openingMusic) },
              "New game omitted or duplicated its opening map music");
        audio.stop();
        audio.play(std::get<tt::MusicId>(queue.front()));
        audio.render(pcm.data(), unsigned(pcm.size() / 2));
        check(std::count_if(pcm.begin(), pcm.end(), [](int16_t sample) { return sample != 0; }) > 1000,
              "Opening map music is silent");
        world.drainAudio();
        request({ { "op", "music" }, { "value", 4 } });
        request({ { "op", "music" }, { "value", 4 } });
        queue = world.drainAudio();
        check(queue.size() == 2, "Repeated music request was lost");
        request({ { "op", "sound" }, { "value", unsigned(tt::SoundSignal::Progress) } });
        const auto mixed = world.drainAudio();
        check(world.observe().at("music") == 4 && mixed.size() == 1 &&
                  std::get<tt::SoundCommand>(mixed.front()) == data.soundCommand(tt::SoundSignal::Progress),
              "Sound effect replaced current music");
        for(unsigned i = 0; i < 1000; ++i)
            request({ { "op", "sound" }, { "value", unsigned(tt::SoundSignal::Progress) } });
        check(world.drainAudio().size() == 256, "Undrained audio queue not bounded");
        // Bumping an ordinary building door plays the door sound through the door overlay.
        {
            const auto& instances = resources.json("buildings.json").at("instances");
            const tt::Json* door = nullptr;
            for(const auto& instance : instances)
                if(instance.at("prototype") == "taodong.city_building_door") {
                    door = &instance;
                    break;
                }
            check(door, "The compiled catalog has no ordinary building door");
            const auto cell = door->at("parts").at(0).at("cells").at(0);
            auto checkpoint = tt::test::stableNewGameCheckpoint(data);
            checkpoint["field"]["map"] = door->at("map");
            checkpoint["field"]["visual"] = door->at("visuals").at(0);
            checkpoint = tt::test::faceLeader(std::move(checkpoint), cell.at(0).get<int>() * 32,
                                              (cell.at(1).get<int>() + 1) * 32, 0);
            auto doorWorld = tt::WorldSession::fromCheckpoint(data, checkpoint);
            doorWorld->drainAudio();
            doorWorld->step(tt::InputAction::North);
            std::vector<tt::SoundCommand> sounds;
            for(const auto& request : doorWorld->drainAudio())
                if(const auto sound = std::get_if<tt::SoundCommand>(&request)) sounds.push_back(*sound);
            check(sounds == std::vector<tt::SoundCommand>{ data.soundCommand(tt::SoundSignal::DoorOpen) },
                  "Bumping an ordinary building door did not play the door sound");
        }
        std::set<unsigned> requiredMusic{ 0x13 };
        for(const auto& item : events.at("map_music").items()) requiredMusic.insert(item.value().get<unsigned>());
        for(const auto& node : events.at("nodes").items())
            if(node.value().at("op") == "music") requiredMusic.insert(node.value().at("value").get<unsigned>());
        const auto& encounters = resources.json("encounters.json");
        for(const auto& entry : encounters.at("encounters")) requiredMusic.insert(entry.at("music").get<unsigned>());
        for(auto command : requiredMusic)
            check(availableMusic.count(command) != 0, "Authored map/event/battle music missing from manifest");
        tt::Json report = { { "passed", true },
                            { "music_tracks", results },
                            { "sample_rate", 44100 },
                            { "buffer_partition_invariant", true },
                            { "full_loop_cases", loopCases },
                            { "full_loops", loopResults },
                            { "required_map_event_battle_music", requiredMusic } };
        report["independent_track_cases"] = 36;
        report["victory_music_keeps_kill_sound"] = true;
        report["concurrent_battle_sounds"] = true;
        std::ofstream out(testOutput / "original-audio-report.json");
        out << report.dump(2) << '\n';
        std::cout << report.dump(2) << '\n';
        return 0;
    } catch(const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
