#include "tt/app/frame_pacer.hpp"
#include "tt/core/content.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc,char** argv){try{
    const auto testOutput=tt::fs::u8path(argv[argc-1]);tt::fs::create_directories(testOutput);
    auto require=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    tt::FramePacer clock;require(clock.due(0,true)==0,"First clock tick advanced simulation");unsigned ticks=0;
    for(uint64_t ns=16000000;ns<=10000000000;ns+=16000000)ticks+=clock.due(ns,true);
    require(ticks==600,"16 ms timer callbacks did not produce exactly 600 ticks in ten seconds");
    clock.reset();clock.due(0,true);uint64_t now=0,total=0;uint32_t seed=0x67a3d1e9;
    for(unsigned i=0;i<100000;++i){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;now+=1+seed%40000000;total+=clock.due(now,true);}
    require(total==now*60/1000000000,"Jittered timer lost fractional frame time");
    clock.reset();clock.due(0,true);require(clock.due(10000000000,true)==15,"Long stall catch-up is not bounded to 250 ms");
    require(clock.due(20000000000,false)==0&&clock.due(30000000000,true)==0,"Focus pause accumulated background ticks");
    require(clock.due(30016666667,true)==1,"Resume did not restart at 60 Hz");
    require(clock.due(1,true)==0,"Clock regression did not reset timing");clock.reset();require(clock.due(UINT64_MAX,true)==0,"Large initial clock timestamp advanced simulation");
    tt::Json report={{"passed",true},{"ten_second_timer_callbacks",625},{"ten_second_game_frames",ticks},{"jittered_callbacks",100000},{"jittered_game_frames",total},{"focus_pause_verified",true},{"stall_max_catchup_frames",15},{"full_game_complete",false}};
    if(argc>1){std::ofstream out(tt::fs::u8path(argv[1])/"frame-pacer-report.json");out<<report.dump(2);}std::cout<<report.dump(2)<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
