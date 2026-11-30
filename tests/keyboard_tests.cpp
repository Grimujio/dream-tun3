#include "tt/app/keyboard.hpp"
#include "tt/original_battle_menu.hpp"
#ifdef _WIN32
#include "../src/platform/game_preferences.hpp"
#include "../src/platform/win32_audio.hpp"
#include <fstream>
#endif
#include <iostream>
#include <stdexcept>

int main(){
    using tt::InputAction;
    auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    tt::KeyboardBindings bindings;
    const auto key=[&](unsigned code){return bindings.actions([code](unsigned key){return key==code;});};
    for(auto entry:{std::pair<unsigned,InputAction>{'J',InputAction::Confirm},{'K',InputAction::Cancel},
                    {'L',InputAction::Menu},{'1',InputAction::WorldMap},{'N',InputAction::WorldMap},
                    {0x61,InputAction::WorldMap},{13,InputAction::Confirm},{27,InputAction::Cancel},
                    {'W',InputAction::North},{'A',InputAction::West},{'S',InputAction::South},{'D',InputAction::East}})
        check(key(entry.first).has(entry.second),"Keyboard mapping mismatch");
    for(unsigned old:{'B','C','X','Z'})check(key(old).empty(),"Unmapped key produced a game action");
    check(bindings.titleConfirm('J')&&bindings.titleConfirm('L'),"Title confirmation mapping changed");
    check(bindings.matches(tt::KeyAction::Cancel,'K')&&!bindings.titleConfirm('K'),"Title cancellation mapping changed");

    tt::InputTracker input;
    const auto first=input.sample(key('J')|key('A'));
    check(first.isPressed(InputAction::Confirm)&&first.isPressed(InputAction::West),"First input did not emit both press edges");
    const auto held=input.sample(key('J')|key('A'));
    check(held.isHeld(InputAction::Confirm)&&held.pressed.empty(),"Held keys emitted additional press edges");
    const auto released=input.sample({});
    check(released.held.empty()&&released.pressed.empty(),"Key release emitted input");
    check(input.sample(key('K')).isPressed(InputAction::Cancel),"Cancel did not emit a new edge");
    input.reset();
    check(input.sample(key('K')).isPressed(InputAction::Cancel),"Reset kept the previous hold state");

    tt::OriginalBattleList list;
    list.begin(0,12);
    input.sample({});
    check(!list.move(input.sample({}),12),"Empty frame moved the battle list");
    check(list.move(input.sample(key('S')),12)&&list.index()==2,"Press did not move the battle list");
    for(unsigned tick=0;tick<8;++tick)
        check(!list.move(input.sample(key('S')),12),"Held direction repeated early");
    check(list.move(input.sample(key('S')),12)&&list.index()==4,"Held direction did not repeat at the list interval");
    list.move(input.sample({}),12);
    check(list.move(input.sample(key('W')),12)&&list.index()==2,"Released direction prevented a new press");
    using tt::KeyAction;
    check(!bindings.rebind(KeyAction::Confirm,'W')&&!bindings.rebind(KeyAction::Confirm,0),"Invalid bind changed the mapping");
    check(bindings.rebind(KeyAction::Confirm,'X')&&bindings.rebind(KeyAction::Save,'P'),"Valid bind rejected");
    check(key('X').has(InputAction::Confirm)&&key('J').empty()&&key(13).empty(),"Old confirm aliases survived a rebind");
    check(bindings.titleConfirm('X')&&!bindings.titleConfirm('J')&&!bindings.titleConfirm(32),"Title did not follow the confirm binding");
    check(bindings.matches(KeyAction::Save,'P')&&!bindings.matches(KeyAction::Save,0x74)&&key('P').empty(),"Shortcut leaked into held actions");
    auto table=bindings.entries();
    tt::KeyboardBindings loaded;
    check(loaded.replace(table)&&loaded.matches(KeyAction::Confirm,'X'),"Valid stored mapping rejected");
    table[unsigned(KeyAction::Mute)]={'X',0,0};
    check(!loaded.replace(table)&&loaded.matches(KeyAction::Confirm,'X'),"Conflicting stored mapping partially applied");
    bindings={};
    check(bindings.titleConfirm('J')&&bindings.titleConfirm(32),"Reset did not restore defaults");
#ifdef _WIN32
    {
        const auto file=std::filesystem::temp_directory_path()/L"tunshi_game_settings_test.json";
        struct Guard {
            std::filesystem::path path;
            ~Guard(){std::error_code ec;std::filesystem::remove(path,ec);}
        } guard{file};
        std::error_code ec;
        std::filesystem::remove(file,ec);

        const auto defaults=loadGamePreferences(file);
        check(defaults.volume==100&&defaults.difficulty==tt::BattleDifficulty::Easy,"Missing settings did not use defaults");

        GamePreferences saved;
        check(saved.bindings.rebind(KeyAction::Confirm,'X'),"Test rebind failed");
        saved.difficulty=tt::BattleDifficulty::Hard;
        saved.volume=35;
        saveGamePreferences(file,saved);
        const auto reloaded=loadGamePreferences(file);
        check(reloaded.volume==35&&reloaded.difficulty==tt::BattleDifficulty::Hard&&reloaded.bindings.matches(KeyAction::Confirm,'X'),
              "Saved game preferences did not round-trip");

        saved.volume=0;
        saveGamePreferences(file,saved);
        check(loadGamePreferences(file).volume==0,"Zero volume did not round-trip");

        saved.volume=250;
        saveGamePreferences(file,saved);
        check(loadGamePreferences(file).volume==100,"Out-of-range volume was not clamped on save");

        {
            std::ofstream legacy(file,std::ios::binary|std::ios::trunc);
            legacy<<"{\"difficulty\":\"hard\"}";
        }
        const auto legacyLoaded=loadGamePreferences(file);
        check(legacyLoaded.difficulty==tt::BattleDifficulty::Hard&&legacyLoaded.volume==100,
              "Legacy settings without volume did not default to 100");

        {
            std::ofstream invalid(file,std::ios::binary|std::ios::trunc);
            invalid<<"{\"volume\":150}";
        }
        check(loadGamePreferences(file).volume==100,"Invalid stored volume was not ignored");

        std::array<int16_t,4> full{10000,-10000,32767,-32768};
        scaleAudioSamples(full.data(),full.size(),100);
        check(full[0]==10000&&full[1]==-10000&&full[2]==32767&&full[3]==-32768,"100% volume modified samples");

        auto half=full;
        scaleAudioSamples(half.data(),half.size(),50);
        check(half[0]==5000&&half[1]==-5000&&half[2]==16383&&half[3]==-16384,"50% volume scaling mismatch");

        auto muted=full;
        scaleAudioSamples(muted.data(),muted.size(),0);
        check(muted[0]==0&&muted[1]==0&&muted[2]==0&&muted[3]==0,"0% volume did not silence samples");
    }
#endif
    std::cout<<"PASS keyboard mappings, press/hold/release, battle list repeat and game preferences\n";
}
