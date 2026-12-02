#include "tt/render/scene.hpp"
#include <stdexcept>
namespace tt {
static std::vector<uint8_t> bytes(const ResourceBundle& resources,const std::string& name) {
    const auto data=resources.bytes(name);
    if(data.size()>16*1024*1024)throw ResourceError("Scene asset "+name+": exceeds size limit");
    return std::vector<uint8_t>(data.begin(),data.end());
}
static int be16(const std::vector<uint8_t>& b,size_t i){return b.at(i)*256+b.at(i+1);}
void Scene::load(const ResourceBundle& resources,const std::string& directory) {
    const auto invalid=[&](const char* message){return ResourceError("Scene "+directory+" in "+resources.identity()+": "+message);};
    const auto asset=[&](const char* name){return bytes(resources,directory+"/"+name);};
    Scene next;auto meta=asset("metadata.bin");if(meta.size()!=12)throw invalid("Bad metadata");
    next.width=meta[0];next.height=meta[1];next.entryX=be16(meta,6);next.entryY=be16(meta,8);
    next.layout=asset("layout.bin");next.attributes=asset("attributes.bin");next.tiles=asset("tiles.bin");next.blocks=asset("blocks.bin");next.palette=asset("palette.bin");
    size_t count=size_t(next.width)*next.height;
    if(next.width<1||next.height<1||count>16384||next.layout.size()!=count||next.attributes.size()!=count||next.tiles.empty()||next.tiles.size()%32||next.blocks.empty()||next.blocks.size()%32||next.palette.size()!=128)throw invalid("Invalid resource lengths");
    for(auto block:next.layout) {if((size_t(block)+1)*32>next.blocks.size())throw invalid("Block reference out of bounds");
        for(int j=0;j<16;++j){int tile=be16(next.blocks,size_t(block)*32+j*2)&2047;if(tile<512||size_t(tile-511)*32>next.tiles.size())throw invalid("Tile reference out of bounds");}}
    next.metadata=std::move(meta);*this=std::move(next);
}
std::vector<uint32_t> Scene::render(int cx,int cy,int w,int h,const std::array<uint16_t,64>* paletteOverride,const std::vector<int>* rowOffsets) const {
    if(w<1||h<1||w>4096||h>4096)throw std::runtime_error("Invalid render dimensions");
    if(rowOffsets&&rowOffsets->size()!=size_t(h))throw std::runtime_error("Invalid render row offsets");
    auto expand=[](unsigned v){return (v<<5)|(v<<2)|(v>>1);};
    uint32_t colors[64];for(size_t i=0;i<64;++i){unsigned p=paletteOverride?unsigned((*paletteOverride)[i]):unsigned(be16(palette,i*2));colors[i]=(expand((p>>1)&7)<<16)|(expand((p>>5)&7)<<8)|expand((p>>9)&7);}
    std::vector<uint32_t> out(size_t(w)*h,colors[0]);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
        int wx=cx+x,wy=cy+y;if(rowOffsets)wx-=(*rowOffsets)[size_t(y)];
        if(wx<0||wy<0||wx>=width*32||wy>=height*32)continue;
        int block=layout[size_t(wy/32)*width+wx/32];int pos=(wy%32/8)*4+wx%32/8;int word=be16(blocks,size_t(block)*32+pos*2);int tile=(word&2047)-512;
        int px=wx&7,py=wy&7;if(word&0x800)px=7-px;if(word&0x1000)py=7-py;
        int nibble=tiles[size_t(tile)*32+py*4+px/2];nibble=px&1?nibble&15:nibble>>4;
        out[size_t(y)*w+x]=colors[nibble?((word>>13)&3)*16+nibble:0];
    }
    return out;
}
}
