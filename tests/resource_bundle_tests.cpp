#include "tt/core/resource_bundle.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/audio/audio.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Operation> void rejects(Operation operation){
    bool failed=false;try{operation();}catch(const std::exception&){failed=true;}
    check(failed,"Invalid resource bundle accepted");
}
void write(const tt::fs::path& file,const std::string& data){
    tt::fs::create_directories(file.parent_path());
    std::ofstream output(file,std::ios::binary);output.write(data.data(),std::streamsize(data.size()));
    if(!output)throw std::runtime_error("Cannot write resource fixture");
}
void manifest(const tt::fs::path& root,tt::Json files){
    const tt::Json inputs={{"editable.txt",tt::sha256("authoring input")}};
    write(root/"build-manifest.json",tt::Json{{"schema",3},{"format","tunshi-resource-pack"},{"inputs",inputs},{"files",files},
        {"source_id",tt::sha256(inputs.dump())},{"content_id",tt::sha256(files.dump())}}.dump());
}
tt::Json entry(const std::string& data){return {{"bytes",data.size()},{"sha256",tt::sha256(data)}};}
std::string waveTone() {
    std::string samples;
    for(unsigned i = 0; i < 400; ++i) {
        const int16_t value = (i / 20) % 2 ? 8000 : -8000;
        samples.push_back(char(value & 255));
        samples.push_back(char((value >> 8) & 255));
    }
    std::string wav = "RIFF";
    const auto u16 = [&](unsigned value) {
        wav.push_back(char(value & 255));
        wav.push_back(char((value >> 8) & 255));
    };
    const auto u32 = [&](unsigned value) {
        u16(value & 65535);
        u16(value >> 16);
    };
    u32(36 + unsigned(samples.size()));
    wav += "WAVEfmt ";
    u32(16);
    u16(1);
    u16(1);
    u32(44100);
    u32(88200);
    u16(2);
    u16(16);
    wav += "data";
    u32(unsigned(samples.size()));
    wav += samples;
    return wav;
}
}

int main(int argc,char** argv){try{
    check(argc==3,"Expected compiled content and isolated output");
    check(tt::sha256("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","Empty SHA256 vector differs");
    check(tt::sha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","Short SHA256 vector differs");
    check(tt::sha256(std::string(1000000,'a'))=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0","Multi-block SHA256 vector differs");
    const auto root=tt::fs::u8path(argv[2]);tt::fs::create_directories(root);
    const std::string data="{\"value\":42}";
    tt::Json files={{"sample.json",entry(data)}};write(root/"sample.json",data);manifest(root,files);
    tt::ResourceBundle bundle(root);check(bundle.json("sample.json").at("value")==42,"Declared JSON cannot load");
    check(bundle.contains("sample.json")&&!bundle.contains("undeclared.json"),"Resource presence did not follow declaration");
    write(root/"undeclared.json",data);rejects([&]{bundle.json("undeclared.json");});
    write(root/"sample.json","{\"value\":43}");check(bundle.json("sample.json").at("value")==42,"Loaded JSON was replaced by a cache miss");
    bool located=false;
    try{tt::ResourceBundle fresh(root);fresh.json("sample.json");}
    catch(const tt::ResourceError& error){
        const std::string message=error.what();
        located=message.find("sample.json")!=std::string::npos&&message.find("Checksum mismatch")!=std::string::npos
            &&message.find(root.filename().u8string())!=std::string::npos;
        if(located)std::cout<<message<<'\n';
    }
    check(located,"Corrupt resource diagnostic lost its filename, bundle or reason");
    write(root/"sample.json",data+" ");check(bundle.json("sample.json").at("value")==42,"Loaded JSON checksum ran on a cache hit");
    rejects([&]{tt::ResourceBundle fresh(root);fresh.json("sample.json");});
    write(root/"sample.json",data);
    for(const std::string name:{"../escape","/absolute","a/../sample.json","a\\sample.json","drive:sample","a//b"}){
        manifest(root,{{name,entry(data)}});rejects([&]{tt::ResourceBundle invalid(root);});
    }
    manifest(root,files);auto original=tt::readJson(root/"build-manifest.json");
    for(const auto& field:{"content_id","source_id"}){
        auto changed=original;changed[field]=std::string(64,'0');write(root/"build-manifest.json",changed.dump());
        rejects([&]{tt::ResourceBundle invalid(root);});
    }
    auto old=original;old["schema"]=2;old.erase("format");write(root/"build-manifest.json",old.dump());
    try{tt::ResourceBundle invalid(root);throw std::logic_error("Old resource pack accepted");}
    catch(const tt::ResourceError& error){
        check(std::string(error.what()).find("Unsupported resource pack format or version")!=std::string::npos,
              "Old resource pack did not identify the unsupported version");
    }
    manifest(root,{{"absent.json",entry(data)}});
    check(tt::ResourceBundle(root).contains("absent.json"),"Missing declared file silently disabled resource");
    rejects([&]{tt::ResourceBundle(root).bytes("absent.json");});
    manifest(root,{{"invalid.json",entry("not json")}});write(root/"invalid.json","not json");
    rejects([&]{tt::ResourceBundle(root).json("invalid.json");});
    // Optional modules follow the manifest, independent of loose files on disk.
    const auto optional=root/"optional";
    const std::string glyphs=tt::Json{{"schema",1},{"glyphs",tt::Json::object()}}.dump();
    tt::Json optionalFiles={{"font_glyphs.json",entry(glyphs)}};
    write(optional/"font_glyphs.json",glyphs);manifest(optional,optionalFiles);
    write(optional / "events.json", "invalid loose event graph");
    tt::Content noModules(optional);
    tt::ResourceBundle sharedOne(noModules),sharedTwo(noModules);
    check(&sharedOne.identity()==&sharedTwo.identity(),"Content consumers duplicated the validated manifest");
    write(optional/"font_glyphs.json","modified after Content creation");
    const auto cachedGlyphs=sharedOne.jsonDocument("font_glyphs.json");
    auto beforeCache=sharedOne.statistics();const auto repeatedGlyphs=sharedTwo.jsonDocument("font_glyphs.json");
    auto afterCache=sharedOne.statistics();
    check(cachedGlyphs.get()==repeatedGlyphs.get(),"Cached JSON readers received separate decoded objects");
    check(beforeCache.fileReads==afterCache.fileReads && beforeCache.checksums==afterCache.checksums
          && beforeCache.jsonDecodes==afterCache.jsonDecodes,"Repeated JSON access repeated resource work");
    const auto bank = tt::Json{ { "schema", 1 }, { "glyphs", { { "19968", std::vector<std::string>(16, "8000") } } } };
    const auto bankBytes=bank.dump();
    auto invalid=bank;
    invalid["glyphs"]["19968"][0] = "0XFG";
    const auto checkFontFailure=[&](const tt::Json& files){
        manifest(optional,files);
        try{tt::Content content(optional);}
        catch(const std::exception& error){
            check(std::string(error.what()).find("font_glyphs.json")!=std::string::npos,"Missing font filename");
            return;
        }
        throw std::runtime_error("Invalid or unavailable sole font bank accepted");
    };
    tt::fs::remove(optional/"font_glyphs.json");
    checkFontFailure(tt::Json::object());
    checkFontFailure({{"font_glyphs.json",entry(bankBytes)}});
    write(optional/"font_glyphs.json",invalid.dump());
    checkFontFailure({{"font_glyphs.json",entry(invalid.dump())}});
    write(optional/"font_glyphs.json",bankBytes);

    optionalFiles = { { "font_glyphs.json", entry(bankBytes) }, { "events.json", entry("unavailable") } };
    manifest(optional,optionalFiles);
    tt::Content independent(optional);
    const auto& decodedGlyph = independent.dialogueGlyph(19968);
    bool glyphMatches=decodedGlyph.size()==16;
    for(size_t row=0;row<16&&glyphMatches;++row)
        glyphMatches =
            decodedGlyph[row] == uint16_t(std::stoul(bank["glyphs"]["19968"][row].get<std::string>(), nullptr, 16));
    check(glyphMatches,"Base font depended on declared story contents");
    check(tt::ResourceBundle(independent).statistics().fileReads==1,"Base Content read the event graph");
    // Two consumers of one Content share loaded objects; a second Content
    // independently performs the first load for its own declared inputs.
    const std::string cacheJson="{\"value\":\"first\"}",cacheBytes="first-binary";
    tt::Json cacheFiles={{"font_glyphs.json",entry(glyphs)},{"cache.json",entry(cacheJson)},{"cache.bin",entry(cacheBytes)}};
    const auto cacheRoot=root/"shared-cache";write(cacheRoot/"font_glyphs.json",glyphs);
    write(cacheRoot/"cache.json",cacheJson);write(cacheRoot/"cache.bin",cacheBytes);manifest(cacheRoot,cacheFiles);
    tt::Content sharedContent(cacheRoot);
    tt::ResourceBundle readerOne(sharedContent),readerTwo(sharedContent);
    beforeCache=readerOne.statistics();
    const auto firstDocument=readerOne.jsonDocument("cache.json");
    const auto firstData=readerOne.byteData("cache.bin");
    afterCache=readerOne.statistics();
    check(afterCache.fileReads-beforeCache.fileReads==2 && afterCache.checksums-beforeCache.checksums==2
          && afterCache.jsonDecodes-beforeCache.jsonDecodes==1,"First resource access did not load, hash and decode once");
    write(cacheRoot/"cache.json","{\"value\":\"modified\"}");write(cacheRoot/"cache.bin","modified-binary");
    beforeCache=readerOne.statistics();
    const auto repeatedDocument=readerTwo.jsonDocument("cache.json");
    const auto repeatedData=readerTwo.byteData("cache.bin");
    afterCache=readerOne.statistics();
    check(beforeCache.fileReads==afterCache.fileReads && beforeCache.checksums==afterCache.checksums
          && beforeCache.jsonDecodes==afterCache.jsonDecodes,"Cache hits repeated disk, hash or decode work");
    check(firstDocument.get()==repeatedDocument.get() && firstData.get()==repeatedData.get()
          && repeatedDocument->at("value")=="first" && *repeatedData==cacheBytes,"Cache readers did not share immutable objects");
    const auto otherRoot=root/"other-cache";write(otherRoot/"font_glyphs.json",glyphs);
    const std::string otherJson="{\"value\":\"second\"}",otherBytes="second-binary";
    tt::Json otherFiles={{"font_glyphs.json",entry(glyphs)},{"cache.json",entry(otherJson)},{"cache.bin",entry(otherBytes)}};
    write(otherRoot/"cache.json",otherJson);write(otherRoot/"cache.bin",otherBytes);manifest(otherRoot,otherFiles);
    tt::Content otherContent(otherRoot);tt::ResourceBundle otherReader(otherContent);
    beforeCache=otherReader.statistics();
    const auto otherDocument=otherReader.jsonDocument("cache.json");const auto otherData=otherReader.byteData("cache.bin");
    afterCache=otherReader.statistics();
    check(afterCache.fileReads-beforeCache.fileReads==2 && afterCache.checksums-beforeCache.checksums==2
          && afterCache.jsonDecodes-beforeCache.jsonDecodes==1,"Another Content did not load its own resources");
    check(otherDocument.get()!=firstDocument.get() && otherData.get()!=firstData.get()
          && otherDocument->at("value")=="second" && *otherData==otherBytes,"Content caches leaked across resource identities");
    // Read Python's real compiler output, including binary PCM and non-ASCII
    // input names, rather than only manifests generated by this test itself.
    const auto content=tt::fs::u8path(argv[1]);tt::ResourceBundle compiled(content);
    const auto eventFirst = compiled.jsonDocument("events.json");
    beforeCache = compiled.statistics();
    const auto eventSecond = compiled.jsonDocument("events.json");
    afterCache=compiled.statistics();
    check(eventFirst.get()==eventSecond.get() && beforeCache.fileReads==afterCache.fileReads
          && beforeCache.checksums==afterCache.checksums && beforeCache.jsonDecodes==afterCache.jsonDecodes,
          "Repeated compiled event graph access repeated static resource work");
    check(compiled.json("pcm.json").at("schema") == 2, "Current PCM schema differs");
    check(compiled.json("psg.json").at("schema") == 2, "Current PSG schema differs");
    const auto audio=compiled.json("assets/audio/manifest.json");
    // An independent audio-only fixture deliberately omits the story graph.
    // Retain just the compiler-declared audio resource set.
    const auto audioRoot=root/"audio";tt::Json audioFiles=tt::Json::object();
    const auto compiledManifest=tt::readJson(content/"build-manifest.json");
    for(const auto& row:compiledManifest.at("files").items()){
        const auto& name=row.key();
        if(name == "pcm.json" || name == "psg.json" || name.rfind("assets/audio/", 0) == 0 ||
           name.rfind("assets/pcm/", 0) == 0) {
            write(audioRoot/tt::fs::u8path(name),compiled.bytes(name));audioFiles[name]=row.value();
        }
    }
    manifest(audioRoot,audioFiles);tt::AudioEngine standalone{tt::ResourceBundle(audioRoot)};
    standalone.play(tt::readMusicId(audio.at("tracks").at(0).at("command")));
    std::vector<int16_t> samples(1470);standalone.render(samples.data(),735);
    auto waveAudio = audio;
    waveAudio["tracks"].push_back({ { "command", 32000 }, { "file", "test-tone.wav" }, { "loop_frame", 0 } });
    const auto tone = waveTone();
    write(audioRoot / "assets/audio/test-tone.wav", tone);
    audioFiles["assets/audio/test-tone.wav"] = entry(tone);
    audioFiles["assets/audio/manifest.json"] = entry(waveAudio.dump());
    write(audioRoot / "assets/audio/manifest.json", waveAudio.dump());
    manifest(audioRoot, audioFiles);
    {
        tt::AudioEngine wave{ tt::ResourceBundle(audioRoot) };
        wave.play(tt::MusicId(32000));
        std::fill(samples.begin(), samples.end(), 0);
        wave.render(samples.data(), 400);
        check(wave.currentMusic() == tt::MusicId(32000) &&
                  std::any_of(samples.begin(), samples.end(), [](int16_t sample) { return sample != 0; }),
              "Generic WAV music track did not play");
    }
    const auto originalManifestBytes = compiled.bytes("assets/audio/manifest.json");
    write(audioRoot / "assets/audio/manifest.json", originalManifestBytes);
    audioFiles["assets/audio/manifest.json"] = entry(originalManifestBytes);
    audioFiles.erase("assets/audio/test-tone.wav");
    tt::fs::remove(audioRoot / "assets/audio/test-tone.wav");
    manifest(audioRoot, audioFiles);
    for(const auto& name :
        { std::string("pcm.json"), std::string("psg.json"), std::string("assets/audio/manifest.json") }) {
        const auto originalBytes=compiled.bytes(name);const auto originalEntry=audioFiles.at(name);
        auto invalid = tt::Json::parse(originalBytes);
        invalid["schema"] = name == "assets/audio/manifest.json" ? 2 : 1;
        const auto data = invalid.dump();
        write(audioRoot / tt::fs::u8path(name), data);
        audioFiles[name] = entry(data);
        manifest(audioRoot, audioFiles);
        rejects([&] {
            tt::AudioEngine rejected{ tt::ResourceBundle(audioRoot) };
            rejected.play(tt::readMusicId(audio.at("tracks").at(0).at("command")));
        });
        write(audioRoot/tt::fs::u8path(name),originalBytes);audioFiles[name]=originalEntry;manifest(audioRoot,audioFiles);
    }
    // A loop frame outside its file is rejected when the track is decoded.
    {
        auto outside = tt::Json::parse(originalManifestBytes);
        outside["tracks"].at(0)["loop_frame"] = 1000000;
        const auto data = outside.dump();
        write(audioRoot / "assets/audio/manifest.json", data);
        audioFiles["assets/audio/manifest.json"] = entry(data);
        manifest(audioRoot, audioFiles);
        rejects([&] {
            tt::AudioEngine rejected{ tt::ResourceBundle(audioRoot) };
            rejected.play(tt::readMusicId(audio.at("tracks").at(0).at("command")));
        });
        write(audioRoot / "assets/audio/manifest.json", originalManifestBytes);
        audioFiles["assets/audio/manifest.json"] = entry(originalManifestBytes);
        manifest(audioRoot, audioFiles);
    }
    // The standard pack does not reference the final PCM descriptor. A new
    // effect can use a new PSG program with this shorter sample catalog.
    auto psg = compiled.json("psg.json");
    auto descriptors = compiled.json("pcm.json");
    const auto command = unsigned(psg.at("signals").at("progress").get<unsigned>());
    const auto sound = tt::PsgCommand{ uint16_t(command) };
    const auto program=psg.at("programs").size();
    const unsigned removedSample=descriptors.at("samples").back().at("id");
    descriptors["samples"].erase(descriptors.at("samples").size()-1);
    psg["commands"].at(
        command) = { { "operation", "psg" }, { "voice", 0 }, { "priority", 15 }, { "program", program } };
    const tt::Json instructions={{{"op","volume"},{"value",0}},{{"op","write"},{"first",5},{"second",3}},{{"op","end"}}};
    psg["programs"].push_back({{"instructions",instructions}});
    const auto replaceAudio=[&](const std::string& name,const std::string& bytes){
        write(audioRoot/tt::fs::u8path(name),bytes);
        audioFiles[name]=entry(bytes);
    };
    replaceAudio("psg.json", psg.dump());
    replaceAudio("pcm.json", descriptors.dump());
    manifest(audioRoot,audioFiles);
    tt::AudioEngine dynamic{tt::ResourceBundle(audioRoot)};
    dynamic.play(sound);
    std::fill(samples.begin(),samples.end(),0);
    dynamic.render(samples.data(),735);
    check(std::any_of(samples.begin(),samples.end(),[](int16_t pcm){return pcm!=0;}),"Added PSG program did not play");

    psg["commands"].at(command) = { { "operation", "pcm" }, { "code", removedSample }, { "parameter", 1 } };
    replaceAudio("psg.json", psg.dump());
    manifest(audioRoot,audioFiles);
    bool missingSample=false;
    try{tt::AudioEngine invalid{tt::ResourceBundle(audioRoot)};}
    catch(const tt::ResourceError& error){
        const std::string reason=error.what();
        missingSample = reason.find("psg.json/commands/") != std::string::npos &&
                        reason.find("Unknown PCM sample reference") != std::string::npos;
        if(missingSample)std::cout<<reason<<'\n';
    }
    check(missingSample,"Bad PCM reference did not identify the broken command");

    replaceAudio("psg.json", compiled.bytes("psg.json"));
    replaceAudio("pcm.json", compiled.bytes("pcm.json"));
    manifest(audioRoot,audioFiles);
    tt::AudioEngine restored{tt::ResourceBundle(audioRoot)};
    rejects([&] { restored.play(tt::PsgCommand{ 65535 }); });
    const std::string track = "assets/audio/" + audio.at("tracks").at(0).at("file").get<std::string>();
    auto corrupted = compiled.bytes(track);
    corrupted.at(corrupted.size() / 2) ^= 1;
    write(audioRoot / tt::fs::u8path(track), corrupted);
    rejects([&]{tt::AudioEngine invalid{tt::ResourceBundle(audioRoot)};invalid.play(tt::readMusicId(audio.at("tracks").at(0).at("command")));});
    const auto clip = compiled.json("pcm.json").at("samples").at(0).at("file").get<std::string>();
    auto pcm=compiled.bytes(clip);pcm[0]^=1;write(audioRoot/tt::fs::u8path(clip),pcm);
    rejects([&]{tt::AudioEngine invalid{tt::ResourceBundle(audioRoot)};});
    std::cout << "PASS SHA256 vectors; declared/modified/missing/unsafe resources; Python manifest identity; "
                 "standalone audio without story/ROM binding; music and PCM corruption rejection\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
