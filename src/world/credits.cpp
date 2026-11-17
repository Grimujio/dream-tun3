#include "tt/original_credits.hpp"
#include "tt/core/resource_bundle.hpp"
#include <algorithm>
#include <stdexcept>
namespace tt {
OriginalCredits::OriginalCredits(const Content& content):definitions(ResourceBundle(content).json("original_credits.json")){
    if(definitions.at("schema")!=1||definitions.at("cards").size()!=7)throw std::runtime_error("Invalid credits resource");
    const ResourceBundle resources(content);
    for(const auto& file:definitions.at("files")){
        const auto name=file.at("file").get<std::string>();unsigned size=file.at("bytes");if(!size||size>65536)throw std::runtime_error("Invalid credit asset length");
        const auto raw=resources.bytes(name);if(raw.size()!=size)throw std::runtime_error("Credit asset length mismatch");
        auto& bytes=assets[name];bytes.assign(raw.begin(),raw.end());
    }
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
    auto draw=[&](const Json& layout,const std::vector<uint8_t>& tiles){
        const auto& cells=assets.at(layout.at("file").get<std::string>());unsigned width=layout.at("width"),height=layout.at("height"),left=layout.at("x").get<unsigned>()*8,top=layout.at("y").get<unsigned>()*8;
        if(cells.size()!=width*height*2||tiles.size()%32)throw std::runtime_error("Invalid credit layer");
        for(unsigned cy=0;cy<height;++cy)for(unsigned cx=0;cx<width;++cx){size_t at=(cy*width+cx)*2;unsigned attr=cells.at(at)*256+cells.at(at+1),tile=attr&2047;if(!tile)continue;if(tile*32>tiles.size())throw std::runtime_error("Credit tile outside bank");
            for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){unsigned px=left+cx*8+x,py=top+cy*8+y;if(px>=320||py>=224)continue;unsigned sx=attr&0x800?7-x:x,sy=attr&0x1000?7-y:y,value=tiles.at((tile-1)*32+sy*4+sx/2);value=sx&1?value&15:value>>4;if(value)pixels[py*320+px]=color(((attr>>13)&3)*16+value);}
        }
    };
    if(terminal){const auto& ending=definitions.at("ending");draw(ending.at("layout"),assets.at(ending.at("tiles").get<std::string>()));}
    else{const auto& tiles=assets.at(definitions.at("tiles").get<std::string>());draw(definitions.at("background"),tiles);if(card>=0)draw(definitions.at("cards").at(unsigned(card)),tiles);}
    return pixels;
}
Json OriginalCredits::snapshot() const {if(!active)return {{"active",false}};return {{"active",active},{"terminal",terminal},{"phase",phase},{"card",card},{"palette",palette}};}
}
