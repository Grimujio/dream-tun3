#include "tt/world/wave.hpp"
#include "tt/render/palette.hpp"
#include <limits>
#include <stdexcept>
#include "tt/core/validated_json.hpp"

namespace tt {
void PalettePulse::step(uint32_t frame, const Palette& target, Palette& live) {
    if(!enabled||(frame&rate))return;
    for(unsigned bank=0;bank<2;++bank)for(unsigned color=1;color<16;++color){
            const unsigned at = bank * 16 + color;
            const uint32_t goal = phase <= 2 ? 0xff0000u : (target[at] & 0xff0000u);
            live[at] = (live[at] & 0x00ffffu) | approachColor(live[at] & 0xff0000u, goal);
    }
    if(++phase>5)phase=0;
}
Json PalettePulse::snapshot() const {return {{"enabled",enabled},{"saved",saved},{"phase",phase},{"rate",rate}};}
void PalettePulse::restore(const Json& state){
    auto bounded=[](const Json& value,unsigned max){if(!value.is_number_integer()||value.get<int64_t>()<0||value.get<uint64_t>()>max)throw std::runtime_error("Invalid palette pulse save");return value.get<unsigned>();};
    PalettePulse candidate;candidate.enabled=state.at("enabled").get<bool>();candidate.saved=state.at("saved").get<bool>();candidate.phase=uint8_t(bounded(state.at("phase"),5));candidate.rate=uint8_t(bounded(state.at("rate"),255));*this=candidate;
}
std::string WaveEffect::modeName() const {
    switch(mode){case WaveMode::Off:return "off";case WaveMode::Growing:return "grow";case WaveMode::Shrinking:return "shrink";}
    throw std::runtime_error("Invalid wave mode");
}
void WaveEffect::setMode(const std::string& value){
    if(value=="off")mode=WaveMode::Off;
    else if(value=="grow")mode=WaveMode::Growing;
    else if(value=="shrink")mode=WaveMode::Shrinking;
    else throw std::runtime_error("Unknown wave mode: "+value);
}
void WaveEffect::step(int64_t verticalScroll) {
    if(!active())return;
    if(mode==WaveMode::Growing){if(amplitude!=30)amplitude+=2;}
    else if(amplitude)amplitude-=2;
    if(amplitude>30||(amplitude&1))throw std::runtime_error("Invalid wave amplitude");
    phase=uint16_t((phase+2)%480);sampledVerticalScroll=verticalScroll;
}
std::array<int16_t, 240> WaveEffect::displacements(const std::array<uint8_t, 91>& quarter) const {
    std::array<int16_t,240> result{};
    if(!active())return result;
    constexpr int verticalPeriod = 240;
    const auto normalized = (sampledVerticalScroll % verticalPeriod + verticalPeriod) % verticalPeriod;
    unsigned index = (phase + unsigned(normalized) * 2) % (verticalPeriod * 2);
    for(auto& displacement:result){
        unsigned angle=((index/2)*6)%360;const bool negative=angle>179;
        if(negative)angle-=180;
        if(angle>90)angle=180-angle;
        const auto value = (unsigned(quarter[angle]) * amplitude) >> 5;
        displacement=int16_t(negative?-int(value):int(value));
        index+=2;if(index==480)index=0;
    }
    return result;
}
Json WaveEffect::snapshot() const {return {{"mode",modeName()},{"amplitude",amplitude},{"phase",phase},{"vertical_scroll",sampledVerticalScroll}};}
void WaveEffect::restore(const Json& state){
    json_checks::fields(state,{"mode","amplitude","phase","vertical_scroll"});
    WaveEffect candidate;candidate.setMode(state.at("mode").get<std::string>());
    candidate.amplitude=uint16_t(json_checks::bounded(state.at("amplitude"),30));
    candidate.phase=uint16_t(json_checks::bounded(state.at("phase"),478));
    const auto& scroll = state.at("vertical_scroll");
    if(!scroll.is_number_integer() ||
       (scroll.is_number_unsigned() && scroll.get<uint64_t>() > uint64_t(std::numeric_limits<int64_t>::max())))
        throw std::runtime_error("Invalid wave camera offset");
    candidate.sampledVerticalScroll = scroll.get<int64_t>();
    if((candidate.amplitude&1)||(candidate.phase&1))throw std::runtime_error("Invalid wave state phase");
    *this=candidate;
}
}
