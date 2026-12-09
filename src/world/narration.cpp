#include "tt/world/narration.hpp"
#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
void WorldSession::beginNarration(unsigned id) {
    const auto definitions = resources.json("narration.json");
    if(definitions.at("schema") != 1) throw std::runtime_error("Unsupported narration schema");
    narration.begin(definitions.at("messages").at(std::to_string(id)));
    lastMessage = "narration/" + std::to_string(id);
    flow = Flow::Narration;
    storyRuntime.ready = false;
}
void Narration::reset(){*this=Narration{};glyphs.fill(-1);}
void Narration::begin(const Json& profile){
    reset();program=profile.at("program");if(!program.is_array()||program.size()>512)throw std::runtime_error("Invalid narration program");
    interval = 1;
    fadeInterval = 2;
    active = true;
    phase = 1;
}
void Narration::step(){
    if(!active)return;
    ++tick;
    if(phase==1||phase==4){
        if(tick % fadeInterval) return;
        ++fadeStep;
        brightness=phase==1?std::min(unsigned(fadeStep),7u):7u-std::min(unsigned(fadeStep),7u);
        if(fadeStep==8){tick=0;fadeStep=0;if(phase==1)phase=2;else{active=false;phase=0;}}
        return;
    }
    if(phase==3){if(tick>=65){phase=4;tick=0;}return;}
    if(tick % interval) return;
    while(cursor<program.size()){
        const auto& ins=program.at(cursor++);const auto op=ins.at("op").get<std::string>();
        if(op=="end"){phase=3;tick=0;return;}
        if(op == "interval") {
            const unsigned value = ins.at("frames");
            if(!value || value > 256) throw std::runtime_error("Invalid narration interval");
            interval = uint16_t(value);
            tick = 0;
            return;
        }
        if(cells>=glyphs.size())throw std::runtime_error("Narration exceeds authored layout");
        if(op=="blank"){++cells;continue;}
        if(op!="glyph")throw std::runtime_error("Unknown narration operation");
        unsigned glyph=ins.at("glyph");
        const bool unicode = glyph > 0 && glyph <= 0x10ffff && !(glyph >= 0xd800 && glyph <= 0xdfff);
        if(!unicode)throw std::runtime_error("Invalid narration glyph");
        glyphs[cells++]=int(glyph);++visible;tick=0;return;
    }
    throw std::runtime_error("Narration program has no terminator");
}
std::vector<uint32_t> Narration::render(const Content& content) const {
    std::vector<uint32_t> pixels(320*224,0);unsigned level=(brightness<<5)|(brightness<<2)|(brightness>>1);uint32_t color=level*0x010101;
    for(unsigned i=0;i<glyphs.size();++i){if(glyphs[i]<0)continue;unsigned glyph=unsigned(glyphs[i]);
        const auto& rows=content.dialogueGlyph(glyph);
        for(unsigned y=0;y<16;++y){unsigned bits=rows[y];for(unsigned x=0;x<16;++x)if(bits&(0x8000u>>x))pixels[(8+(i/16)*24+y)*320+32+(i%16)*16+x]=color;}
    }
    return pixels;
}
Json Narration::snapshot() const {
    if(!active)return {{"active",false}};
    return {{"active",true},{"phase",phase},{"brightness",brightness},{"cells",cells},{"visible",visible},{"glyphs",glyphs}};
}
}
