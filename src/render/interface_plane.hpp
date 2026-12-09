#pragma once
// The shared plane of the interface panels: the glyph helpers and the tile
// canvas that the menu, shop and battle views draw with.
#include "tt/core/content.hpp"
#include "tt/content/interface_assets.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/render/sprite_bank.hpp"
#include <array>
#include <map>
#include <string>
#include <vector>

namespace tt {
inline constexpr unsigned interfaceTileMask = 2047;
inline constexpr unsigned interfacePaletteBankBit = 0x2000;
// A glyph occupies four 8x8 tiles; the atlas stores two pixels per byte.
inline void rasterGlyph(std::array<uint8_t,65536>& tiles,const Content& content,unsigned id,unsigned tile,unsigned ink=2,unsigned background=0){
    if(tile>2044||id==0)return;
    const auto& rows=content.dialogueGlyph(id);
    for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){unsigned bits=rows[(t/2)*8+y];
        for(unsigned x=0;x<8;x+=2){unsigned shift=15-((t%2)*8+x);tiles[(tile+t)*32+y*4+x/2]=uint8_t(((bits&(1u<<shift))?ink<<4:background<<4)|((bits&(1u<<(shift-1)))?ink:background));}}
}
inline void panelText(const Content& content, std::vector<uint32_t>& pixels, GlyphListView glyphs, int x, int y,
                      uint32_t ink) {
    for(size_t i = 0; i < glyphs.size; ++i) {
        const auto id = glyphs[i];
        const bool ascii = id < 0x10080;
        const int width = ascii ? 8 : 16;
        if(x+width>280)break;
        const auto& rows=content.dialogueGlyph(id);
        for(int row=0;row<16;++row){const auto bits=rows[size_t(row)];
            for(int col=0;col<width;++col)if((bits&(1u<<(15-col-(ascii?4:0))))&&x+col>=0&&y+row>=0&&y+row<224)
                pixels[(y+row)*320+x+col]=ink;
        }
        x+=width;
    }
}
inline std::vector<unsigned> utf8Glyphs(const std::string& text){
    std::vector<unsigned> result;
    for(size_t i=0;i<text.size();){
        const uint8_t b0=uint8_t(text[i]);
        uint32_t cp=0;
        if((b0&0x80u)==0){cp=b0;i+=1;}
        else if((b0&0xe0u)==0xc0u&&i+1<text.size()){cp=((b0&0x1fu)<<6)|(uint8_t(text[i+1])&0x3fu);i+=2;}
        else if((b0&0xf0u)==0xe0u&&i+2<text.size()){cp=((b0&0x0fu)<<12)|((uint8_t(text[i+1])&0x3fu)<<6)|(uint8_t(text[i+2])&0x3fu);i+=3;}
        else if((b0&0xf8u)==0xf0u&&i+3<text.size()){cp=((b0&0x07u)<<18)|((uint8_t(text[i+1])&0x3fu)<<12)|((uint8_t(text[i+2])&0x3fu)<<6)|(uint8_t(text[i+3])&0x3fu);i+=4;}
        else{++i;continue;}
        result.push_back(0x10000u+cp);
    }
    return result;
}
inline void panelUtf8Line(const Content& content,std::vector<uint32_t>& pixels,const std::string& text,int x,int y,int maxX,uint32_t ink){
    for(const unsigned id:utf8Glyphs(text)){
        const bool ascii=id<0x10080;const int width=ascii?8:16;
        if(x+width>maxX)break;
        const auto& rows=content.dialogueGlyph(id);
        for(int row=0;row<16;++row){const auto bits=rows[size_t(row)];
            for(int col=0;col<width;++col)if((bits&(1u<<(15-col-(ascii?4:0))))&&x+col>=0&&y+row>=0&&y+row<224)
                pixels[(y+row)*320+x+col]=ink;
        }
        x+=width;
    }
}
inline void panelUtf8Wrapped(const Content& content,std::vector<uint32_t>& pixels,const std::string& text,int leftX,int topY,int maxWidth,int maxLines,uint32_t ink){
    int x=leftX,y=topY,line=0;
    for(const unsigned id:utf8Glyphs(text)){
        const bool ascii=id<0x10080;const int width=ascii?8:16;
        if(x+width>leftX+maxWidth){
            if(++line>=maxLines)break;
            x=leftX;y+=16;
        }
        const auto& rows=content.dialogueGlyph(id);
        for(int row=0;row<16;++row){const auto bits=rows[size_t(row)];
            for(int col=0;col<width;++col)if((bits&(1u<<(15-col-(ascii?4:0))))&&x+col>=0&&y+row>=0&&y+row<224)
                pixels[(y+row)*320+x+col]=ink;
        }
        x+=width;
    }
}
inline void characterSprite(std::vector<uint32_t>& out,const SpriteBank& images,const std::string& frame,int left,int top,const std::vector<bool>* foreground=nullptr){
    for(const auto& part:images.frame(frame).parts)for(unsigned y=0;y<part.height;++y)for(unsigned x=0;x<part.width;++x){
        const int dx=left+part.x+int(x),dy=top+part.y+int(y);
        if(dx<0||dx>=256||dy<0||dy>=224)continue;
        if(foreground&&foreground->at(dy*256+dx)&&!part.priority)continue;
        const auto pixel=images.rgba(part,x,y);
        if(pixel>>24){auto& target=out[dy*320+dx+32];target=blendRgb(target,pixel,pixel>>24);}
    }
}

struct Plane {
    const Content& content;
    const InterfaceAssets& assets;
    const MenuInterfaceLayout& menu;
    const ShopInterfaceLayout& shop;
    const std::map<std::string,std::vector<uint8_t>>& banks;
    std::array<uint8_t,65536> tiles;
    std::array<uint16_t,1024> front{};
    std::array<uint32_t,64> palette{};
    unsigned nextNumberTile=0x700;
    Plane(const Content& c, const InterfaceAssets& a, bool shopMode, const std::array<uint8_t, 65536>& base)
        : content(c), assets(a), menu(a.menu), shop(a.shop), banks(a.banks) {
        const auto& colors = shopMode ? shop.palette : menu.palette;
        for(unsigned i = 0; i < 64; ++i) palette[i] = mdColorToRgb(colors[i]);
        tiles=base;
    }
    void glyph(unsigned id,unsigned tile,unsigned ink=2,unsigned background=0){
        rasterGlyph(tiles,content,id,tile,ink,background);
    }
    void text(GlyphListView glyphs, unsigned tile, unsigned limit = 4, unsigned ink = 2) {
        for(unsigned i = 0; i < std::min(limit, unsigned(glyphs.size)); ++i) glyph(glyphs[i], tile + i * 4, ink);
    }
    void map(TileMapView words, unsigned width, unsigned height, int x, int y, unsigned offset = 0,
             unsigned attribute = 0) {
        if(offset + width * height > words.size) throw std::runtime_error("Interface tile map outside resource");
        for(unsigned row = 0; row < height; ++row)
            for(unsigned col = 0; col < width; ++col)
                if(x + int(col) >= 0 && x + int(col) < 32 && y + int(row) >= 0 && y + int(row) < 32)
                    front[(y + row) * 32 + x + col] = uint16_t(words[offset + row * width + col] | attribute);
    }
    void frame(int x,int y,unsigned w,unsigned h){for(unsigned row=0;row<=h;++row)for(unsigned col=0;col<=w;++col){unsigned v=0;if(!row)v=col==0?0x8144:col==w?0x8944:0x8145;else if(row==h)v=col==0?0x9144:col==w?0x9944:0x9145;else if(!col)v=0x8146;else if(col==w)v=0x8946;if(v&&x+int(col)<32&&y+int(row)<32)front[(y+row)*32+x+col]=uint16_t(v);}}
    void clear(int x,int y,unsigned w,unsigned h){for(unsigned row=0;row<h;++row)for(unsigned col=0;col<w;++col)front[(y+row)*32+x+col]=0;}
    unsigned reserveNumberTiles(unsigned count){
        const auto start=nextNumberTile;
        nextNumberTile+=count;
        if(nextNumberTile>0x780)throw std::logic_error("Too many packed numbers in interface");
        return start;
    }
    void abbreviateNumber(std::string& decimal,unsigned capacity) const {
        if(decimal.size()<=capacity)return;
        constexpr char units[]=" KMBTPE";
        const auto group=(decimal.size()-1)/3;
        decimal.resize(decimal.size()-group*3);
        decimal+=units[group];
    }
    template<class Glyph>
    unsigned packedNumber(std::string decimal,unsigned width,unsigned rows,Glyph glyph){
        const auto pixels=width*8;
        abbreviateNumber(decimal,pixels/3);
        const auto start=reserveNumberTiles(width*rows);
        const auto advance=std::min<unsigned>(8,pixels/unsigned(decimal.size()));
        const auto left=pixels-advance*unsigned(decimal.size());
        for(unsigned row=0;row<rows;++row){
            const auto background=rawPixel(glyph(0,row),0,0);
            unsigned ink=background;
            for(unsigned y=0;y<8&&ink==background;++y)for(unsigned x=0;x<8&&ink==background;++x)
                ink=rawPixel(glyph(8,row),x,y);
            for(unsigned y=0;y<8;++y)for(unsigned x=0;x<pixels;++x){
                unsigned color=background;
                if(x>=left){
                    const auto letter=decimal[(x-left)/advance];
                    const auto first=(x-left)%advance*8/advance;
                    const auto last=((x-left)%advance+1)*8/advance;
                    if(letter>='0'&&letter<='9'){
                        for(unsigned src=first;src<last;++src){
                            const auto sample=rawPixel(glyph(unsigned(letter-'0'),row),src,y);
                            if(sample!=background){color=sample;break;}
                        }
                    }else{
                        const auto& glyphRows=content.dialogueGlyph(0x10000u+unsigned(letter));
                        const auto bits=glyphRows[rows==1?2*y:8*row+y];
                        for(unsigned src=first;src<last;++src)if(bits&(1u<<(11-src))){color=ink;break;}
                    }
                }
                auto& byte=tiles[(start+row*width+x/8)*32+y*4+(x%8)/2];
                byte=uint8_t(x&1?(byte&0xf0)|color:color<<4);
            }
        }
        return start;
    }
    void number(uint64_t value,unsigned width,int right,int y,unsigned bank=0,bool zeroes=false){
        const auto& digits = shop.digitMap;
        const auto decimal = std::to_string(value);
        if(decimal.size() > width) {
            const auto start = packedNumber(
                decimal, width, 2, [&](unsigned digit, unsigned row) { return unsigned(digits[digit * 2 + row]); });
            for(unsigned row = 0; row < 2; ++row)
                for(unsigned i = 0; i < width; ++i)
                    front[(y + row) * 32 + right - int(width) + 1 + i] =
                        uint16_t((start + row * width + i) | bank * interfacePaletteBankBit);
            return;
        }
        for(unsigned i = 0; i < width; ++i) {
            unsigned digit = value % 10;
            front[y * 32 + right - i] =
                uint16_t((value || !i || zeroes) ? digits[digit * 2] | bank * interfacePaletteBankBit : 0);
            front[(y + 1) * 32 + right - i] =
                uint16_t((value || !i || zeroes) ? digits[digit * 2 + 1] | bank * interfacePaletteBankBit : 0);
            value /= 10;
        }
    }
    void small(uint64_t value, unsigned width, int right, int y, unsigned bank = 0) {
        const auto& digits = menu.smallDigits;
        auto decimal=std::to_string(value);
        if(decimal.size()>width){
            // Sample the original digit strokes and keep a blank pixel between digits.
            // Five four-pixel digits and four gaps fit the 24-pixel maximum field.
            constexpr std::array<unsigned,4> columns{1,3,4,6};
            constexpr std::array<unsigned,4> oneColumns{2,3,4,6};
            constexpr unsigned advance=5;
            abbreviateNumber(decimal,(8*width+1)/advance);
            const auto start=reserveNumberTiles(width);
            std::fill_n(tiles.begin()+start*32,width*32,0);
            auto x=8*width+1-advance*unsigned(decimal.size());
            for(char character:decimal){
                const bool digit=character>='0'&&character<='9';
                const auto tile = digit ? unsigned(digits[unsigned(character - '0')]) : 0;
                const auto& sourceColumns=character=='1'?oneColumns:columns;
                for(unsigned row=0;row<8;++row){
                    const auto bits=digit?0:content.dialogueGlyph(0x10000u+unsigned(character))[2*row];
                    for(unsigned column=0;column<columns.size();++column){
                        const auto pixelX=x+column;
                        const auto color=digit?rawPixel(tile,sourceColumns[column],row):((bits&(1u<<(10-2*column)))?13u:0u);
                        auto& byte=tiles[(start+pixelX/8)*32+row*4+(pixelX%8)/2];
                        byte|=uint8_t(pixelX&1?color:color<<4);
                    }
                }
                x+=advance;
            }
            for(unsigned i = 0; i < width; ++i)
                front[y * 32 + right - int(width) + 1 + i] = uint16_t((start + i) | bank * interfacePaletteBankBit);
            return;
        }
        for(unsigned i = 0; i < width; ++i) {
            front[y * 32 + right - i] =
                uint16_t((value || !i) ? digits[value % 10] | bank * interfacePaletteBankBit : 0);
            value /= 10;
        }
    }
    unsigned rawPixel(unsigned tile, unsigned x, unsigned y) const {
        const auto byte = tiles[(tile & interfaceTileMask) * 32 + y * 4 + x / 2];
        return x & 1 ? byte & 15 : byte >> 4;
    }
    unsigned pixel(unsigned attr, unsigned x, unsigned y) const {
        if(attr & 0x800) x = 7 - x;
        if(attr & 0x1000) y = 7 - y;
        unsigned v = tiles[(attr & interfaceTileMask) * 32 + y * 4 + x / 2];
        v = x & 1 ? v & 15 : v >> 4;
        return v ? ((attr >> 13) & 3) * 16 + v : 0;
    }
    std::vector<uint32_t> render() const {
        std::vector<uint32_t> out(320 * 224, 0);
        const auto& back = shop.backMap;
        for(unsigned y = 0; y < 224; ++y)
            for(unsigned x = 0; x < 256; ++x) {
                unsigned v = pixel(front[(y / 8) * 32 + x / 8], x & 7, y & 7);
                if(!v) v = pixel(back[(y / 8) * 32 + x / 8], x & 7, y & 7);
                out[y * 320 + x + 32] = palette[v];
            }
        return out;
    }
    void sprite(std::vector<uint32_t>& out,const std::vector<uint8_t>& bytes,unsigned at,int left,int top,unsigned width,unsigned height,unsigned bank,bool high=false,bool flip=false,bool flipY=false)const{
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int dx=left+int(x),dy=top+int(y);if(dx<0||dx>=256||dy<0||dy>=224)continue;unsigned sx=flip?width-1-x:x,sy=flipY?height-1-y:y,t=(sx/8)*(height/8)+sy/8,v=bytes.at(at+t*32+(sy%8)*4+(sx%8)/2);v=sx&1?v&15:v>>4;if(!v)continue;unsigned attr=front[(dy/8)*32+dx/8];if(!high&&(attr&0x8000)&&pixel(attr,unsigned(dx)&7,unsigned(dy)&7))continue;out[dy*320+dx+32]=palette[bank*16+v];}
    }
    void cursor(std::vector<uint32_t>& out, int x, int y, unsigned frame, bool blink = true) const {
        const auto& bytes = banks.at(shop.uiTilesFile);
        sprite(out, bytes, 0, x + (blink && (frame & 15) > 7 ? 2 : 0), y, 16, 16, 0, true);
    }
    void name(unsigned id,unsigned tile){
        const auto found=assets.itemNames.find(id);
        if(found!=assets.itemNames.end())text(found->second,tile);
    }
    void item(unsigned id,unsigned quantity,unsigned tile,int x,int y,bool muted=false){
        name(id,tile);
        const auto iconIt=assets.itemIcons.find(id);
        const unsigned type=iconIt!=assets.itemIcons.end()?iconIt->second:0;
        if(id && type && type <= 12)
            map(shop.icons, 2, 2, x, y, (type - 1) * 4,
                muted && !(type >= 10 && type <= 11) ? interfacePaletteBankBit : 0);
        if(quantity)number(quantity,2,x+11,y,muted&&!(type>=10&&type<=11)?1:0,true);
    }
};
}
