#pragma once

#include <cstdint>
#include <vector>
namespace tt {
class ResourceBundle;
// Native sample player. Typed timing phases, imported bytes; no Z80 execution.
class OriginalPcm {
public:
    struct DacWrite {uint64_t cycle;uint8_t value;};
    explicit OriginalPcm(const ResourceBundle& resources);
    bool supportsCode(unsigned code) const;
    void reset();
    void request(unsigned code,unsigned attenuation);
    void request(unsigned code); // Code-only bus write preserves attenuation.
    void setAttenuation(unsigned attenuation); // Parameter-only bus write.
    void advanceTo(uint64_t cycle,std::vector<DacWrite>* writes=nullptr);
    uint8_t value()const{return dac;}
    bool playing()const{return active||pending!=0;}
    uint64_t position()const{return now;}
    uint64_t writeCount()const{return emitted;}
private:
    struct Clip {std::vector<uint8_t> bytes;unsigned delay=1,next=0;};
    enum class Phase {Poll,PriorityCheck,Check,ReadCode,Start,StartStatus,Parameter,Sample,Output,Finish,FinishClear,FinishStatus};
    std::vector<Clip> clips;
    Phase phase=Phase::Poll;
    uint64_t now=0,nextTick=46,emitted=0;
    unsigned pending=0,parameter=0,latchedCode=0,clip=0,index=0,volume=0;
    bool active=false,priority=false;
    uint8_t dac=128,nextDac=128;
};
}
