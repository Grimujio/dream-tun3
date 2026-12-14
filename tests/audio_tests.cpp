#include "tt/audio/audio.hpp"
#include "tt/audio/pcm.hpp"
#include "tt/audio/psg.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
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
const std::string& waveManifest() {
    static const std::string manifest =
        R"({"schema":1,"tracks":[{"command":200,"file":"wave-test.wav","loop_frame":0},{"command":201,"file":"ramp-test.wav","loop_frame":4}]})";
    return manifest;
}
void writeAudioFixture(const tt::fs::path& path, const std::string& bytes) {
    tt::fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(bytes.data(), std::streamsize(bytes.size()));
    check(bool(output), "Cannot write audio fixture");
}
void writeWaveBundle(const tt::fs::path& root, const std::string& wave, const std::string& manifest = waveManifest()) {
    const std::string psg =
        R"({"schema":2,"signals":{"enemy_attack":0,"field_recovery":0,"confirm":0,"cursor":0,"progress":0,"treasure_open":0,"enemy_defeated":0,"rejected":0,"battle_cursor":0,"falling":0},"commands":[{"operation":"psg","voice":0,"priority":15,"program":1}],"programs":[{"instructions":[{"op":"end"}]},{"instructions":[{"op":"volume","value":0},{"op":"write","first":1,"second":10},{"op":"rest"},{"op":"end"}]}]})";
    const std::string pcm =
        R"({"schema":2,"z80_clock":3579545,"samples":[{"id":1,"file":"assets/pcm/tick.bin","length":1,"delay":1}]})";
    const std::vector<std::pair<std::string, std::string>> files = {
        { "font_glyphs.json", R"({"schema":1,"glyphs":{}})" },
        { "pcm.json", pcm },
        { "psg.json", psg },
        { "assets/pcm/tick.bin", std::string(1, char(128)) },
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
int main(int argc,char** argv){try{
    const auto testOutput=tt::fs::u8path(argv[argc-1]);tt::fs::create_directories(testOutput);
    testWaveLayer(testOutput);
    tt::fs::path content=argc>1?argv[1]:"content";tt::Content data(content);const tt::ResourceBundle resources(data);
    tt::AudioEngine audio(resources);std::vector<int16_t> pcm(44100*2*3);tt::Json results=tt::Json::array();
    // The original music clear overlaps only the first PSG priority byte;
    // pending programs survive, while a subsequent lower-priority voice0 wins.
    std::vector<int16_t> transition(735*2*6),transitionReference(transition.size());
    audio.stop();
    audio.play(tt::MusicId(4));
    audio.play(data.soundCommand(tt::SoundSignal::FieldRecovery));
    audio.play(tt::MusicId(5));
    audio.render(transition.data(), 735 * 6);
    audio.stop();
    audio.play(tt::MusicId(5));
    audio.play(data.soundCommand(tt::SoundSignal::FieldRecovery));
    audio.render(transitionReference.data(), 735 * 6);
    check(transition==transitionReference,"Music selection discarded a pending PSG program");
    audio.stop();
    audio.play(tt::MusicId(4));
    audio.play(data.soundCommand(tt::SoundSignal::FieldRecovery));
    audio.play(tt::MusicId(5));
    audio.play(data.soundCommand(tt::SoundSignal::Confirm));
    audio.render(transition.data(), 735 * 6);
    audio.stop();
    audio.play(tt::MusicId(5));
    audio.play(data.soundCommand(tt::SoundSignal::Confirm));
    audio.render(transitionReference.data(), 735 * 6);
    check(transition==transitionReference,"Old PSG priority blocked an effect after music selection");
    {
        tt::PcmPlayer pcmPlayer(resources);
        tt::PsgDriver driver(resources, pcmPlayer);
        driver.request(tt::PsgCommand{ 167 });
        check(driver.pcmRequests.size() == 1 && driver.pcmRequests.front().code == 227,
              "Raw PSG command 167 did not queue its PCM sample");
    }
    {
        // Party sword users resolve to command 167 (PCM 227); spear/bow users
        // resolve to 79 (PCM 246). Rendering must produce a real waveform while
        // a battle score owns the FM chip, not merely a queued DAC request.
        tt::AudioEngine attackAudio(resources);
        const auto audibleOverMusic = [&](unsigned command) {
            constexpr unsigned frames = 735 * 12;
            std::vector<int16_t> musicOnly(frames * 2);
            attackAudio.stop();
            attackAudio.play(tt::MusicId(13));
            attackAudio.render(musicOnly.data(), frames);
            attackAudio.stop();
            std::vector<int16_t> withAttack(musicOnly.size());
            attackAudio.play(tt::MusicId(13));
            attackAudio.play(tt::PsgCommand{ uint16_t(command) });
            attackAudio.render(withAttack.data(), frames);
            unsigned peak = 0;
            for(size_t i = 0; i < musicOnly.size(); ++i)
                peak = std::max(peak, unsigned(std::abs(int(withAttack[i]) - int(musicOnly[i]))));
            check(peak > 1000, "Attack PCM command produced no audible signal over battle music");
            check(attackAudio.pcmWrites() > 0, "Attack PCM command produced no DAC writes");
        };
        audibleOverMusic(167);
        audibleOverMusic(79);
    }
    {
        tt::PcmPlayer pcmPlayer(resources);
        tt::PsgDriver driver(resources, pcmPlayer);
        for(auto pair : std::vector<std::pair<unsigned, unsigned>>{ { 2, 67 }, { 3, 74 } }) {
            driver.reset();
            driver.request(tt::PsgCommand{ uint16_t(pair.first) });
            driver.onMusicRequest();
            driver.request(tt::PsgCommand{ uint16_t(pair.second) });
            const unsigned voice = pair.first == 2 ? 1 : 2;
            check(driver.voices[voice].priority == 15 && driver.voices[voice].pending == 1,
                  "Music selection cleared another PSG voice's priority");
        }
    }
    std::vector<int16_t> ordered(735*2),orderedReference(ordered.size());
    for(unsigned index=0;index<17;++index){unsigned music=index<16?index:19;
        audio.stop();audio.play(tt::MusicId(music));audio.render(orderedReference.data(),735);
        for(auto effect :
            { data.soundCommand(tt::SoundSignal::EnemyAttack), data.soundCommand(tt::SoundSignal::Falling) }) {
            audio.stop();
            audio.play(effect);
            audio.play(tt::MusicId(music));
            audio.render(ordered.data(), 735);
            // Music selection no longer carries a sample of its own, so a queued
            // effect keeps playing instead of being replaced.
            check(ordered != orderedReference, "A later music request dropped a queued PCM effect");
            check(audio.pcmWrites() > 1, "A later music request replaced a queued PCM effect");
            audio.stop();
            audio.play(tt::MusicId(music));
            audio.play(effect);
            audio.render(ordered.data(), 735);
            check(ordered!=orderedReference,"Deferred music setup overwrote a later PCM effect");
            check(audio.pcmWrites()>1,"Post-music PCM request did not play its actual sample");
        }
    }
    for(unsigned index=0;index<17;++index){unsigned command=index<16?index:0x13;
        audio.stop();
        audio.play(tt::MusicId(command));
        audio.render(pcm.data(), unsigned(pcm.size() / 2));
        unsigned nonzero = 0, peak = 0;
        for(auto sample:pcm){nonzero+=sample!=0;peak=std::max(peak,unsigned(std::abs(int(sample))));}
        check(nonzero > 1000 && peak > 100, "Music track produced no audible signal");
        auto first=pcm;audio.stop();audio.play(tt::MusicId(command));audio.render(pcm.data(),unsigned(pcm.size()/2));check(first==pcm,"Audio reset/replay is not deterministic");
        results.push_back({{"command",command},{"nonzero_samples",nonzero},{"peak",peak}});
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
    audio.stop();audio.play(tt::MusicId(4));audio.render(pcm.data(),unsigned(pcm.size()/2));auto reference=pcm;
    audio.stop();audio.play(tt::MusicId(4));unsigned offset=0;constexpr unsigned chunks[]={1,17,735,1024,3,4096};unsigned chunk=0;
    while(offset<pcm.size()/2){unsigned frames=std::min(chunks[chunk++%6],unsigned(pcm.size()/2)-offset);audio.render(pcm.data()+offset*2,frames);offset+=frames;}
    check(reference == pcm, "Audio buffer partition changed music/effect output");
    const auto& manifest=resources.json("assets/audio/manifest.json");unsigned loopCases=0;
    tt::Json loopResults=tt::Json::array();std::set<unsigned> availableMusic;
    for(const auto& track:manifest.at("tracks")){
        unsigned command = track.at("command"), loopFrame = track.at("loop_frame");
        availableMusic.insert(command);
        const auto duration =
            unsigned(waveFrames(resources.bytes("assets/audio/" + track.at("file").get<std::string>())) / 735);
        audio.stop();audio.play(tt::MusicId(command));
        check(duration > loopFrame && loopFrame > 0, "Missing audio loop case");
        // One whole file, then the loop body once more: it must repeat the file
        // from its loop frame sample for sample.
        std::vector<int16_t> firstPass(size_t(duration) * 735 * 2), wrapped(size_t(duration - loopFrame) * 735 * 2);
        audio.render(firstPass.data(), duration * 735);
        audio.render(wrapped.data(), unsigned(wrapped.size() / 2));
        check(
            std::equal(wrapped.begin(), wrapped.end(), firstPass.begin() + std::ptrdiff_t(size_t(loopFrame) * 735 * 2)),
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
    audio.stop();std::fill(pcm.begin(),pcm.end(),1);audio.render(pcm.data(),100);check(std::all_of(pcm.begin(),pcm.begin()+200,[](auto x){return x==0;}),"Stopped music not silent");
    tt::WorldSession world(data);
    world.newGame();
    const auto& events = resources.json("events.json");
    const unsigned openingMusic=events.at("map_music").at(std::to_string(world.observe().at("map").get<unsigned>()));
    // Audio is published through the authored event vocabulary and read back
    // through the session's public audio port.
    const auto request = [&](const tt::Json& instruction) {
        std::string next;
        world.executeEventAction(tt::test::event(instruction), next);
    };
    auto queue=world.drainAudio();
    check(world.observe().at("music")==int(openingMusic)&&queue==std::vector<tt::PlaybackRequest>{tt::MusicId(openingMusic)},"New game omitted or duplicated its opening map music");
    audio.stop();audio.play(std::get<tt::MusicId>(queue.front()));audio.render(pcm.data(),unsigned(pcm.size()/2));
    check(std::count_if(pcm.begin(),pcm.end(),[](int16_t sample){return sample!=0;})>1000,"Opening map music is silent");
    world.drainAudio();request({{"op","music"},{"value",4}});request({{"op","music"},{"value",4}});
    queue=world.drainAudio();check(queue.size()==2,"Repeated music request was lost");
    request({ { "op", "sound" }, { "value", unsigned(tt::SoundSignal::Progress) } });
    const auto mixed=world.drainAudio();
    check(world.observe().at("music") == 4 && mixed.size() == 1 &&
              std::get<tt::PsgCommand>(mixed.front()) == data.soundCommand(tt::SoundSignal::Progress),
          "Sound effect replaced current music");
    for(unsigned i = 0; i < 1000; ++i) request({ { "op", "sound" }, { "value", unsigned(tt::SoundSignal::Progress) } });
    check(world.drainAudio().size()==256,"Undrained audio queue not bounded");
    std::set<unsigned> requiredMusic{0x13};
    for(const auto& item:events.at("map_music").items())requiredMusic.insert(item.value().get<unsigned>());
    for(const auto& node:events.at("nodes").items())if(node.value().at("op")=="music")requiredMusic.insert(node.value().at("value").get<unsigned>());
    const auto& encounters=resources.json("encounters.json");
    for(const auto& entry:encounters.at("encounters"))requiredMusic.insert(entry.at("music").get<unsigned>());
    for(auto command:requiredMusic)check(availableMusic.count(command)!=0,"Authored map/event/battle music missing from manifest");
    tt::Json report = { { "passed", true },
                        { "music_tracks", results },
                        { "sample_rate", 44100 },
                        { "buffer_partition_invariant", true },
                        { "full_loop_cases", loopCases },
                        { "full_loops", loopResults },
                        { "required_map_event_battle_music", requiredMusic },
                        { "native_pcm_sample_playback", true },
                        { "z80_dac_executed", false },
                        { "full_audio_complete", false } };
    report["ordered_music_pcm_cases"] = 68;
    report["music_pending_program_preserved"] = true;
    report["music_first_priority_handover"] = true;
    report["music_other_priority_preservation_cases"] = 2;
    std::ofstream out(testOutput / "original-audio-report.json");
    out << report.dump(2) << '\n';
    std::cout << report.dump(2) << '\n';
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
