#include "tt/world/wave.hpp"
#include <stdexcept>
#include "tt/core/validated_json.hpp"

namespace tt {
void OriginalPalettePulse::step(uint16_t frame,const std::array<uint16_t,64>& target,std::array<uint16_t,64>& live){
    if(!enabled||(frame&rate))return;
    for(unsigned bank=0;bank<2;++bank)for(unsigned color=1;color<16;++color){
        unsigned at=bank*16+color;uint16_t before=live[at],value=before;
        if(phase<=2){value&=15;if(value!=14)value=uint16_t(value+2);}
        else if(value!=target[at])value=uint16_t(value-2);
        live[at]=uint16_t((before&0xff0)|value);
    }
    if(++phase>5)phase=0;
}
Json OriginalPalettePulse::snapshot() const {return {{"enabled",enabled},{"saved",saved},{"phase",phase},{"rate",rate}};}
void OriginalPalettePulse::restore(const Json& state){
    auto bounded=[](const Json& value,unsigned max){if(!value.is_number_integer()||value.get<int64_t>()<0||value.get<uint64_t>()>max)throw std::runtime_error("Invalid palette pulse save");return value.get<unsigned>();};
    OriginalPalettePulse candidate;candidate.enabled=state.at("enabled").get<bool>();candidate.saved=state.at("saved").get<bool>();candidate.phase=uint8_t(bounded(state.at("phase"),5));candidate.rate=uint8_t(bounded(state.at("rate"),255));*this=candidate;
}
std::string OriginalWave::modeName() const {
    switch(mode){case WaveMode::Off:return "off";case WaveMode::Growing:return "grow";case WaveMode::Shrinking:return "shrink";}
    throw std::runtime_error("Invalid wave mode");
}
void OriginalWave::setMode(const std::string& value){
    if(value=="off")mode=WaveMode::Off;
    else if(value=="grow")mode=WaveMode::Growing;
    else if(value=="shrink")mode=WaveMode::Shrinking;
    else throw std::runtime_error("Unknown wave mode: "+value);
}
void OriginalWave::step(uint16_t verticalScroll){
    if(!active())return;
    if(mode==WaveMode::Growing){if(amplitude!=30)amplitude+=2;}
    else if(amplitude)amplitude-=2;
    if(amplitude>30||(amplitude&1))throw std::runtime_error("Invalid wave amplitude");
    phase=uint16_t((phase+2)%480);sampledVerticalScroll=verticalScroll;
}
std::array<int16_t,240> OriginalWave::displacements(const Json& quarter) const {
    std::array<int16_t,240> result{};
    if(!active())return result;
    int vertical=sampledVerticalScroll<32768?int(sampledVerticalScroll):int(sampledVerticalScroll)-65536;
    while(vertical<0)vertical+=240;
    unsigned index=((phase+((unsigned(vertical)*2)&65535))&65535)%480;
    for(auto& displacement:result){
        unsigned angle=((index/2)*6)%360;const bool negative=angle>179;
        if(negative)angle-=180;
        if(angle>90)angle=180-angle;
        const auto value=((quarter.at(angle).get<unsigned>()>>7)*amplitude)>>5;
        displacement=int16_t(negative?-int(value):int(value));
        index+=2;if(index==480)index=0;
    }
    return result;
}
Json OriginalWave::snapshot() const {return {{"mode",modeName()},{"amplitude",amplitude},{"phase",phase},{"vertical_scroll",sampledVerticalScroll}};}
void OriginalWave::restore(const Json& state){
    json_checks::fields(state,{"mode","amplitude","phase","vertical_scroll"});
    OriginalWave candidate;candidate.setMode(state.at("mode").get<std::string>());
    candidate.amplitude=uint16_t(json_checks::bounded(state.at("amplitude"),30));
    candidate.phase=uint16_t(json_checks::bounded(state.at("phase"),478));
    candidate.sampledVerticalScroll=uint16_t(json_checks::bounded(state.at("vertical_scroll"),65535));
    if((candidate.amplitude&1)||(candidate.phase&1))throw std::runtime_error("Invalid wave state phase");
    *this=candidate;
}
}
