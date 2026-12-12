#include "tt/scene/reaction.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class Action>void rejects(Action action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Invalid reaction state accepted");}
}
int main(){try{
    const std::array<tt::ReactionKind,3> kinds{tt::ReactionKind::Pulse,tt::ReactionKind::Cycle,tt::ReactionKind::Drift};
    const std::array<unsigned,3> durations{24,64,32};
    std::vector<std::array<int,2>> origins;for(int n=0;n<40;++n)origins.push_back({n*8,10});
    for(size_t effect=0;effect<kinds.size();++effect){
        tt::SceneReaction reaction;reaction.begin(kinds[effect],origins);
        check(reaction.active()&&reaction.commands().empty(),"Queued reaction already displays a frame");
        const auto queued=reaction.snapshot();rejects([&]{reaction.begin(kinds[effect],origins);});
        check(reaction.snapshot()==queued,"Rejected replacement changed queued reaction");
        for(unsigned phase=1;phase<=durations[effect];++phase){
            check(!reaction.step()&&reaction.active(),"Event resumed before final displayed frame");
            const auto commands=reaction.commands();const auto before=reaction.snapshot();
            check(commands.size()==40,"Reaction retained a fixed target capacity");
            if(effect==0)check(commands[0][2]==std::array<int,4>{0,2,1,0}[(phase-1)/6],"Pulse frame order changed");
            if(effect==1)check(commands[0][2]==std::array<int,8>{3,4,5,6,3,4,5,6}[(phase-1)/8],"Cycle frame order changed");
            if(effect==2){
                check(commands[0][0]==16&&commands[0][2]==(phase<=8?7:phase<=16?8:9),"Drift origin or shape changed");
                if(phase==1||phase==2)check(commands[0][1]==10,"Drift moved before the third display frame");
                if(phase==3)check(commands[0][1]==11,"Drift first displacement changed");
                if(phase==32)check(commands[0][1]==25,"Drift final displacement changed");
            }else check(commands[0][0]==0&&commands[0][1]==10,"Fixed-origin reaction moved");
            tt::SceneReaction restored;restored.restore(before);
            check(restored.commands()==commands&&restored.snapshot()==before,"Restoration changed visible phase or advanced time");
            check(reaction.commands()==commands&&reaction.snapshot()==before,"Rendering changed reaction state");
        }
        check(reaction.step()&&!reaction.active()&&reaction.commands().empty(),"Event did not resume after final frame");
        check(!reaction.step(),"Completed reaction resumed its event again");
    }
    for(int y : { -2097152, -32769, -32768, 32767, 32768, 65535, 65536, 2097152 }) {
        tt::SceneReaction drift;
        drift.begin(tt::ReactionKind::Drift, { { 12, y } });
        for(int phase = 1; phase <= 32; ++phase) {
            check(!drift.step(), "Wide-coordinate drift ended before its last frame");
            check(drift.commands().at(0).at(1) == y + (phase - 1) / 2,
                  "Drift truncated a signed position or changed its movement interval");
        }
        check(drift.step(), "Wide-coordinate drift did not release the next event");
    }
    tt::SceneReaction reaction;
    reaction.begin(tt::ReactionKind::Drift, { { 0, 100 } });
    reaction.step();
    reaction.step();
    reaction.step();
    const auto before = reaction.snapshot();
    for(unsigned fault=0;fault<7;++fault){
        auto bad=before;
        if(fault==0)bad["kind"]=2;
        if(fault==1)bad["phase"]=33;
        if(fault==2)bad["origins"]=tt::Json::array();
        if(fault==3)bad["origins"][0]={0};
        if(fault==4)bad["phase"]=true;
        if(fault==5)bad["commands"]={{0,0,7}};
        if(fault==6)bad["kind"]="none";
        rejects([&]{reaction.restore(bad);});check(reaction.snapshot()==before,"Failed restore partially replaced reaction");
    }
    for(const auto& value:tt::Json::array({0,1,2,true,"unknown"}))rejects([&]{tt::reactionKind(value);});
    reaction.reset();check(!reaction.active()&&reaction.commands().empty(),"Reset retained reaction state");
    std::cout<<"PASS named reactions: dynamic origins, exact phases, final-frame wait, pure rendering, restore and rejection\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
