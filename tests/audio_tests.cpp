#include "tt/audio/audio.hpp"
#include "tt/audio/pcm.hpp"
#include "tt/audio/psg.hpp"
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/session.hpp"
#include "story_test_fixture.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>
namespace {void check(bool c,const char* m){if(!c)throw std::runtime_error(m);}void word(std::ofstream& f,uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)f.put(char(v>>(i*8)));}}
int main(int argc,char** argv){try{
    const auto testOutput=tt::fs::u8path(argv[argc-1]);tt::fs::create_directories(testOutput);
    tt::fs::path content=argc>1?argv[1]:"content";tt::Content data(content);const tt::ResourceBundle resources(data);
    tt::AudioEngine audio(resources);std::vector<int16_t> pcm(44100*2*3);tt::Json results=tt::Json::array();
    // The original music clear overlaps only the first PSG priority byte;
    // pending programs survive, while a subsequent lower-priority voice0 wins.
    std::vector<int16_t> transition(735*2*6),transitionReference(transition.size());
    audio.stop();
    audio.play(tt::MusicId(4));
    audio.play(tt::SoundId::FieldRecovery);
    audio.play(tt::MusicId(5));
    audio.render(transition.data(), 735 * 6);
    audio.stop();
    audio.play(tt::MusicId(5));
    audio.play(tt::SoundId::FieldRecovery);
    audio.render(transitionReference.data(), 735 * 6);
    check(transition==transitionReference,"Music selection discarded a pending PSG program");
    audio.stop();
    audio.play(tt::MusicId(4));
    audio.play(tt::SoundId::FieldRecovery);
    audio.play(tt::MusicId(5));
    audio.play(tt::SoundId::Confirm);
    audio.render(transition.data(), 735 * 6);
    audio.stop();
    audio.play(tt::MusicId(5));
    audio.play(tt::SoundId::Confirm);
    audio.render(transitionReference.data(), 735 * 6);
    check(transition==transitionReference,"Old PSG priority blocked an effect after music selection");
    {
        tt::PcmPlayer pcmPlayer(resources);
        tt::PsgDriver driver(resources, pcmPlayer);
        for(auto pair : std::vector<std::pair<unsigned, unsigned>>{ { 2, 67 }, { 3, 74 } }) {
            driver.reset();
            driver.requestCommand(pair.first);
            driver.onMusicRequest();
            driver.requestCommand(pair.second);
            const unsigned voice = pair.first == 2 ? 1 : 2;
            check(driver.voices[voice].priority == 15 && driver.voices[voice].pending == 1,
                  "Music selection cleared another PSG voice's priority");
        }
    }
    std::vector<int16_t> ordered(735*2),orderedReference(ordered.size());
    for(unsigned index=0;index<17;++index){unsigned music=index<16?index:19;
        audio.stop();audio.play(tt::MusicId(music));audio.render(orderedReference.data(),735);
        for(auto effect : { tt::SoundId::EnemyAttack, tt::SoundId::Falling }) {
            audio.stop();
            audio.play(effect);
            audio.play(tt::MusicId(music));
            audio.render(ordered.data(), 735);
            // Code1 contains one sample. Its inherited attenuation can shift
            // DAC timing, so a fresh parameter0 waveform is not a valid golden.
            check(audio.pcmWrites()==1,"A later music request did not replace queued PCM");
            audio.stop();
            audio.play(tt::MusicId(music));
            audio.play(effect);
            audio.render(ordered.data(), 735);
            check(ordered!=orderedReference,"Deferred music setup overwrote a later PCM effect");
            check(audio.pcmWrites()>1,"Post-music PCM request did not play its actual sample");
        }
    }
    for(unsigned index=0;index<17;++index){unsigned command=index<16?index:0x13;
        audio.stop();audio.play(tt::MusicId(command));audio.render(pcm.data(),unsigned(pcm.size()/2));check(audio.pcmWrites()>0,"Music score did not execute PCM commands");unsigned nonzero=0,peak=0;
        for(auto sample:pcm){nonzero+=sample!=0;peak=std::max(peak,unsigned(std::abs(int(sample))));}
        check(nonzero>1000&&peak>100,"Music score produced no audible signal");
        auto first=pcm;audio.stop();audio.play(tt::MusicId(command));audio.render(pcm.data(),unsigned(pcm.size()/2));check(first==pcm,"Audio reset/replay is not deterministic");
        results.push_back({{"command",command},{"nonzero_samples",nonzero},{"peak",peak}});
        if(command==4){tt::fs::create_directories(testOutput/"build");std::ofstream f(testOutput/"build/fm-music4-preview.wav",std::ios::binary);f.write("RIFF",4);word(f,36+uint32_t(pcm.size()*2),4);f.write("WAVEfmt ",8);word(f,16,4);word(f,1,2);word(f,2,2);word(f,44100,4);word(f,176400,4);word(f,4,2);word(f,16,2);f.write("data",4);word(f,uint32_t(pcm.size()*2),4);for(auto sample:pcm)word(f,uint16_t(sample),2);}
    }
    audio.stop();audio.play(tt::MusicId(4));audio.render(pcm.data(),unsigned(pcm.size()/2));auto reference=pcm;
    audio.stop();audio.play(tt::MusicId(4));unsigned offset=0;constexpr unsigned chunks[]={1,17,735,1024,3,4096};unsigned chunk=0;
    while(offset<pcm.size()/2){unsigned frames=std::min(chunks[chunk++%6],unsigned(pcm.size()/2)-offset);audio.render(pcm.data()+offset*2,frames);offset+=frames;}
    check(reference==pcm,"Audio buffer partition changed FM/PCM/PSG output");
    const auto& manifest=resources.json("assets/audio/manifest.json");unsigned loopCases=0;
    tt::Json loopResults=tt::Json::array();std::set<unsigned> availableMusic;
    for(const auto& track:manifest.at("tracks")){
        unsigned command=track.at("command"),duration=track.at("frames");availableMusic.insert(command);
        audio.stop();audio.play(tt::MusicId(command));
        check(duration>0,"Missing audio loop case");std::vector<int16_t> scratch(735*2);
        uint64_t pcmBeforeLoop=0;unsigned loopNonzero=0;
        for(unsigned frame=0;frame<duration+180;++frame){audio.render(scratch.data(),735);if(frame+1==duration)pcmBeforeLoop=audio.pcmWrites();if(frame>=duration)for(auto sample:scratch)loopNonzero+=sample!=0;}
        check(audio.currentMusic()==tt::MusicId(command),"Music stopped at loop boundary");check(loopNonzero>1000,"Music became silent after loop boundary");++loopCases;
        loopResults.push_back({{"command",command},{"score_frames",duration},{"post_loop_frames",180},{"post_loop_nonzero_samples",loopNonzero},{"pcm_writes_before_loop",pcmBeforeLoop},{"pcm_writes_after_loop",audio.pcmWrites()}});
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
    request({{"op","sound"},{"value",unsigned(tt::SoundId::Progress)}});
    const auto mixed=world.drainAudio();
    check(world.observe().at("music")==4&&mixed.size()==1&&std::get<tt::SoundId>(mixed.front())==tt::SoundId::Progress,"Sound effect replaced current music");
    for(unsigned i=0;i<1000;++i)request({{"op","sound"},{"value",unsigned(tt::SoundId::Progress)}});
    check(world.drainAudio().size()==256,"Undrained audio queue not bounded");
    std::set<unsigned> requiredMusic{0x13};
    for(const auto& item:events.at("map_music").items())requiredMusic.insert(item.value().get<unsigned>());
    for(const auto& node:events.at("nodes").items())if(node.value().at("op")=="music")requiredMusic.insert(node.value().at("value").get<unsigned>());
    const auto& encounters=resources.json("encounters.json");
    for(const auto& entry:encounters.at("encounters"))requiredMusic.insert(entry.at("music").get<unsigned>());
    for(auto command:requiredMusic)check(availableMusic.count(command)!=0,"Authored map/event/battle music missing from manifest");
    tt::Json report={{"passed",true},{"fm_commands",results},{"sample_rate",44100},{"buffer_partition_invariant",true},{"full_loop_cases",loopCases},{"full_loops",loopResults},{"required_map_event_battle_music",requiredMusic},{"native_pcm_sample_playback",true},{"z80_dac_executed",false},{"full_audio_complete",false}};report["ordered_music_pcm_cases"]=68;report["music_setup_applied_before_later_effects"]=true;report["music_pending_program_preserved"]=true;report["music_first_priority_handover"]=true;report["music_other_priority_preservation_cases"]=2;std::ofstream out(testOutput/"original-audio-report.json");out<<report.dump(2)<<'\n';std::cout<<report.dump(2)<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
