#include "tt/original_credits.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCredits::OriginalCredits(const Content& content):definitions(ResourceBundle(content).json("original_credits.json")){
    if(definitions.at("schema")!=2||definitions.at("cards").size()!=7||!definitions.at("ending").at("palette").is_array()
       ||!definitions.at("palette").is_array()||definitions.at("palette").size()!=32||definitions.at("ending").at("palette").size()!=16)
        throw std::runtime_error("Invalid credits resource");
    sprites.emplace(*content.characterResources(),definitions.at("sprites").get<std::string>());
    for(const auto& name:definitions.at("cards"))if(!sprites->document().at("frames").contains(name.get<std::string>()))throw std::runtime_error("Missing credits card image");
    if(!sprites->document().at("frames").contains(definitions.at("background").get<std::string>())
       ||!sprites->document().at("frames").contains(definitions.at("ending").at("image").get<std::string>()))throw std::runtime_error("Missing credits image");
}
void OriginalCredits::reset(){active=terminal=false;phase=0;card=-1;age=steps=0;palette.fill(0);target.fill(0);}
void OriginalCredits::begin(){reset();active=true;phase=1;for(unsigned i=0;i<32;++i)target[i+32]=definitions.at("palette").at(i);}
void OriginalCredits::beginEnding(){
    reset();active=terminal=true;phase=6;
    // The source initializes live colors to black before an infinite loop.
    // Display its actual final-card art visibly in the native application.
    for(unsigned i=0;i<16;++i)palette[i]=target[i]=definitions.at("ending").at("palette").at(i);
}
uint16_t OriginalCredits::highlight(uint16_t color){
    unsigned blue=color&0xe00,green=color&0xe0,red=color&0xe;
    if(blue)blue-=0x200;
    if(green<0xe0)green+=0x20;
    if(red<0xe)red+=2;
    return uint16_t(blue|green|red);
}
uint16_t OriginalCredits::approach(uint16_t color,uint16_t goal){
    unsigned result=0;for(unsigned shift:{0u,4u,8u}){int current=(color>>shift)&14,wanted=(goal>>shift)&14;if(current<wanted)current+=2;else if(current>wanted)current-=2;result|=unsigned(current)<<shift;}return uint16_t(result);
}
void OriginalCredits::step(uint16_t frame){
    if(!active||terminal)return;
    if(phase==1||phase==5){
        if(++age&1)return;
        for(unsigned i=0;i<64;++i)palette[i]=approach(palette[i],phase==1?target[i]:0);
        if(++steps==8){steps=age=0;if(phase==1){card=0;phase=2;}else{active=false;phase=0;}}
    }else if(phase==2||phase==4){
        if(frame&7)return;
        for(unsigned i=33;i<48;++i)palette[i]=phase==2?highlight(palette[i]):approach(palette[i],target[i]);
        if(++steps==7){steps=age=0;if(phase==2)phase=3;else if(card<6){++card;phase=2;}else{card=-1;phase=5;}}
    }else if(phase==3){if(++age==120){phase=4;age=0;}}
    else throw std::runtime_error("Invalid credit sequence phase");
}
std::vector<uint32_t> OriginalCredits::render() const {
    std::vector<uint32_t> pixels(320*224,0);
    auto color=[&](unsigned index){unsigned word=palette.at(index);auto expand=[](unsigned n){return (n<<5)|(n<<2)|(n>>1);};return uint32_t((expand((word>>1)&7)<<16)|(expand((word>>5)&7)<<8)|expand((word>>9)&7));};
    std::fill(pixels.begin(),pixels.end(),color(0));
    // The sprite colour table: the 64 live palette rows, repeated in the 256..319 window that baked
    // images address by palette bank, so palette highlights and fades reach the art.
    std::vector<uint32_t> colors(320,0);for(unsigned i=0;i<64;++i)colors[i]=colors[256+i]=color(i);
    auto draw=[&](const std::string& image){
        for(const auto& part:sprites->frame(image).parts){
            const unsigned width=part.width,height=part.height;
            const int left=part.x,top=part.y;
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                const int px=left+int(x),py=top+int(y);if(px<0||py<0||px>=320||py>=224)continue;
                if(sprites->rgba(part,x,y)>>24)pixels[size_t(py)*320+size_t(px)]=sprites->color(part,x,y,colors);
            }
        }
    };
    if(terminal)draw(definitions.at("ending").at("image").get<std::string>());
    else{draw(definitions.at("background").get<std::string>());if(card>=0)draw(definitions.at("cards").at(unsigned(card)).get<std::string>());}
    return pixels;
}
Json OriginalCredits::snapshot() const {if(!active)return {{"active",false}};return {{"active",active},{"terminal",terminal},{"phase",phase},{"card",card},{"palette",palette}};}
}
