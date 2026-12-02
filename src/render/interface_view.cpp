#include "tt/render/interface_view.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
// A glyph occupies four 8x8 tiles; the atlas stores two pixels per byte.
void rasterGlyph(std::array<uint8_t,65536>& tiles,const Content& content,unsigned id,unsigned tile,unsigned ink=2,unsigned background=0){
    if(tile>2044||id==0)return;
    const auto& rows=content.dialogueGlyph(id);
    for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){unsigned bits=rows[(t/2)*8+y];
        for(unsigned x=0;x<8;x+=2){unsigned shift=15-((t%2)*8+x);tiles[(tile+t)*32+y*4+x/2]=uint8_t(((bits&(1u<<shift))?ink<<4:background<<4)|((bits&(1u<<(shift-1)))?ink:background));}}
}
void panelText(const Content& content,std::vector<uint32_t>& pixels,const Json& glyphs,int x,int y,uint32_t ink){
    for(const auto& glyph:glyphs){
        const auto id=glyph.get<unsigned>();const bool ascii=id<0x10080;const int width=ascii?8:16;
        if(x+width>280)break;
        const auto& rows=content.dialogueGlyph(id);
        for(int row=0;row<16;++row){const auto bits=rows[size_t(row)];
            for(int col=0;col<width;++col)if((bits&(1u<<(15-col-(ascii?4:0))))&&x+col>=0&&y+row>=0&&y+row<224)
                pixels[(y+row)*320+x+col]=ink;
        }
        x+=width;
    }
}
std::vector<unsigned> utf8Glyphs(const std::string& text){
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
void panelUtf8Line(const Content& content,std::vector<uint32_t>& pixels,const std::string& text,int x,int y,int maxX,uint32_t ink){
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
void panelUtf8Wrapped(const Content& content,std::vector<uint32_t>& pixels,const std::string& text,int leftX,int topY,int maxWidth,int maxLines,uint32_t ink){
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
void characterSprite(std::vector<uint32_t>& out,const SpriteBank& images,const std::string& frame,int left,int top,const std::vector<bool>* foreground=nullptr){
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
    const Json& data;
    const std::map<std::string,std::vector<uint8_t>>& banks;
    std::array<uint8_t,65536> tiles;
    std::array<uint16_t,1024> front{};
    std::array<uint32_t,64> palette{};
    unsigned nextNumberTile=0x700;
    Plane(const Content& c,const InterfaceAssets& a,bool shop,const std::array<uint8_t,65536>& base):content(c),assets(a),data(*a.definitions),banks(a.banks){
        const auto& colors=data.at(shop?"shop":"menu").at("palette");for(unsigned i=0;i<64;++i)palette[i]=mdColorToRgb(colors.at(i));
        tiles=base;
    }
    void glyph(unsigned id,unsigned tile,unsigned ink=2,unsigned background=0){
        rasterGlyph(tiles,content,id,tile,ink,background);
    }
    void text(const Json& glyphs,unsigned tile,unsigned limit=4,unsigned ink=2){for(unsigned i=0;i<std::min(limit,unsigned(glyphs.size()));++i)glyph(glyphs.at(i),tile+i*4,ink);}
    void map(const Json& words,unsigned width,unsigned height,int x,int y,unsigned offset=0,unsigned attribute=0){
        if(offset+width*height>words.size())throw std::runtime_error("Interface tile map outside resource");
        for(unsigned row=0;row<height;++row)for(unsigned col=0;col<width;++col)if(x+int(col)>=0&&x+int(col)<32&&y+int(row)>=0&&y+int(row)<32)front[(y+row)*32+x+col]=uint16_t(words.at(offset+row*width+col).get<unsigned>()|attribute);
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
        const auto& digits=data.at("shop").at("digit_map");
        const auto decimal=std::to_string(value);
        if(decimal.size()>width){
            const auto start=packedNumber(decimal,width,2,[&](unsigned digit,unsigned row){return digits.at(digit*2+row).get<unsigned>();});
            for(unsigned row=0;row<2;++row)for(unsigned i=0;i<width;++i)
                front[(y+row)*32+right-int(width)+1+i]=uint16_t((start+row*width+i)|bank*0x2000);
            return;
        }
        for(unsigned i=0;i<width;++i){unsigned digit=value%10;front[y*32+right-i]=uint16_t((value||!i||zeroes)?digits.at(digit*2).get<unsigned>()|bank*0x2000:0);front[(y+1)*32+right-i]=uint16_t((value||!i||zeroes)?digits.at(digit*2+1).get<unsigned>()|bank*0x2000:0);value/=10;}
    }
    void small(uint64_t value,unsigned width,int right,int y,unsigned bank=0){
        const auto& digits=data.at("menu").at("small_digits");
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
                const auto tile=digit?digits.at(unsigned(character-'0')).get<unsigned>():0;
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
            for(unsigned i=0;i<width;++i)front[y*32+right-int(width)+1+i]=uint16_t((start+i)|bank*0x2000);
            return;
        }
        for(unsigned i=0;i<width;++i){front[y*32+right-i]=uint16_t((value||!i)?digits.at(value%10).get<unsigned>()|bank*0x2000:0);value/=10;}
    }
    unsigned rawPixel(unsigned tile,unsigned x,unsigned y)const{const auto byte=tiles[(tile&2047)*32+y*4+x/2];return x&1?byte&15:byte>>4;}
    unsigned pixel(unsigned attr,unsigned x,unsigned y)const{if(attr&0x800)x=7-x;if(attr&0x1000)y=7-y;unsigned v=tiles[(attr&2047)*32+y*4+x/2];v=x&1?v&15:v>>4;return v?((attr>>13)&3)*16+v:0;}
    std::vector<uint32_t> render()const{std::vector<uint32_t> out(320*224,0);const auto& back=data.at("shop").at("back_map");for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){unsigned v=pixel(front[(y/8)*32+x/8],x&7,y&7);if(!v)v=pixel(back.at((y/8)*32+x/8),x&7,y&7);out[y*320+x+32]=palette[v];}return out;}
    void sprite(std::vector<uint32_t>& out,const std::vector<uint8_t>& bytes,unsigned at,int left,int top,unsigned width,unsigned height,unsigned bank,bool high=false,bool flip=false,bool flipY=false)const{
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int dx=left+int(x),dy=top+int(y);if(dx<0||dx>=256||dy<0||dy>=224)continue;unsigned sx=flip?width-1-x:x,sy=flipY?height-1-y:y,t=(sx/8)*(height/8)+sy/8,v=bytes.at(at+t*32+(sy%8)*4+(sx%8)/2);v=sx&1?v&15:v>>4;if(!v)continue;unsigned attr=front[(dy/8)*32+dx/8];if(!high&&(attr&0x8000)&&pixel(attr,unsigned(dx)&7,unsigned(dy)&7))continue;out[dy*320+dx+32]=palette[bank*16+v];}
    }
    void cursor(std::vector<uint32_t>& out,int x,int y,unsigned frame,bool blink=true)const{const auto& bytes=banks.at(data.at("shop").at("ui_tiles").at("file"));sprite(out,bytes,0,x+(blink&&(frame&15)>7?2:0),y,16,16,0,true);}
    void name(unsigned id,unsigned tile){
        const auto found=assets.itemNames.find(id);
        if(found!=assets.itemNames.end())text(found->second,tile);
    }
    void item(unsigned id,unsigned quantity,unsigned tile,int x,int y,bool muted=false){
        name(id,tile);
        const auto iconIt=assets.itemIcons.find(id);
        const unsigned type=iconIt!=assets.itemIcons.end()?iconIt->second:0;
        if(id&&type&&type<=12)map(data.at("shop").at("icons"),2,2,x,y,(type-1)*4,muted&&!(type>=10&&type<=11)?0x2000:0);
        if(quantity)number(quantity,2,x+11,y,muted&&!(type>=10&&type<=11)?1:0,true);
    }
};

class ShopCanvas {
public:
    enum class Caption {Actions,Stock,BuyQuantity,SellQuantity,Total};
    enum class Comparison {Increase,Same,Decrease};

    ShopCanvas(const Content& content,const InterfaceAssets& assets,const std::array<uint8_t,65536>& base,bool forge=false)
        :plane(content,assets,true,base),shop(assets.definitions->at("shop")),numberBank(forge?1u:0u){}

    void frame(int x,int y,unsigned width,unsigned height){
        plane.frame(column(x),row(y),width/8,height/8);
    }
    void clear(int x,int y,unsigned width,unsigned height){
        plane.clear(column(x),row(y),width/8,height/8);
    }
    void caption(Caption caption,int x,int y){
        const auto& words=shop.at("maps");
        switch(caption){
        case Caption::Actions:plane.map(words,6,2,column(x),row(y));break;
        case Caption::Stock:plane.map(words,6,2,column(x),row(y),12);break;
        case Caption::BuyQuantity:plane.map(words,8,2,column(x),row(y),40);break;
        case Caption::SellQuantity:plane.map(words,8,2,column(x),row(y),64);break;
        case Caption::Total:plane.map(words,4,2,column(x),row(y),56);break;
        }
    }
    void currency(int x,int y){plane.map(shop.at("currency"),1,2,column(x),row(y));}
    void minus(int x,int y){plane.map(plane.data.at("menu").at("minus"),1,2,column(x),row(y));}
    void number(unsigned value,unsigned digits,int right,int y){
        plane.number(value,digits,column(right),row(y),numberBank);
    }
    void itemIcon(unsigned encodedType,int x,int y){
        const unsigned type=encodedType&15;
        if(type&&type<=12)plane.map(shop.at("icons"),2,2,column(x),row(y),(type-1)*4);
    }
    void comparison(Comparison result,int x,int y){
        plane.map(shop.at("compare"),2,2,column(x),row(y),static_cast<unsigned>(result)*4);
    }
    void listName(unsigned item,unsigned visibleRow,int x,int y){
        plane.name(item,0x200+visibleRow*16);
        plane.map(shop.at("list_map"),8,2,column(x),row(y),visibleRow*16);
    }
    void quantityName(unsigned item,int x,int y){
        plane.name(item,0x260);
        plane.map(shop.at("quantity_map"),8,2,column(x),row(y));
    }
    std::vector<uint32_t> render() const{return plane.render();}
    std::vector<bool> foreground() const{
        std::vector<bool> result(256*224,false);
        for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
            const unsigned attr=plane.front[(y/8)*32+x/8];
            result[y*256+x]=(attr&0x8000)&&plane.pixel(attr,x&7,y&7);
        }
        return result;
    }
    void portrait(std::vector<uint32_t>& image,const SpriteBank& sprite,const char* name,int x,int y,
                  const std::vector<bool>& foreground)const{
        characterSprite(image,sprite,name,x-32,y,&foreground);
    }
    void text(std::vector<uint32_t>& image,const Json& glyphs,int x,int y,bool selectedMaterial=false)const{
        panelText(plane.content,image,glyphs,x,y,selectedMaterial?0xffdf70:plane.palette[2]);
    }
    void multiplier(std::vector<uint32_t>& image,int x,int y)const{
        text(image,Json::array({0x10000u+'x'}),x,y);
    }
    void cursor(std::vector<uint32_t>& image,int x,int y,unsigned frame,bool blink=true)const{
        plane.cursor(image,x-32,y,frame,blink);
    }
private:
    static int column(int x){return (x-32)/8;}
    static int row(int y){return y/8;}
    Plane plane;
    const Json& shop;
    unsigned numberBank;
};

}
InterfaceView::InterfaceView(const Content& content):content(content),assets(content.interfaceAssets()),menuTiles(buildTiles(false)),shopTiles(buildTiles(true)){}
std::array<std::uint8_t,65536> InterfaceView::buildTiles(bool shop) const {
    std::array<std::uint8_t,65536> tiles{};
    const auto& data=*this->assets->definitions;
    const auto& banks=this->assets->banks;
    auto load=[&](const Json& bank,unsigned tile){const auto& bytes=banks.at(bank.at("file"));if(tile*32+bytes.size()>tiles.size())throw std::runtime_error("Interface bank exceeds tile atlas");std::copy(bytes.begin(),bytes.end(),tiles.begin()+tile*32);};
    load(data.at("shop").at("ui_tiles"),0x140);load(data.at("shop").at("back_tiles"),0x500);
    const auto& labels=data.at(shop?"shop":"menu").at("labels");
    for(unsigned i=0;i<labels.size()&&labels.at(i).get<unsigned>();++i)rasterGlyph(tiles,content,labels.at(i).get<unsigned>(),4+i*4);
    return tiles;
}
const Json& InterfaceView::uiForWorld(unsigned actor) const {
    const auto* presentation=assets->characterResources->forWorldActor(actor);
    if(!presentation)throw std::runtime_error("Unknown character interface actor");
    return presentation->at("ui");
}
const SpriteBank* InterfaceView::imagesForWorld(unsigned actor) const {
    const auto* presentation=assets->characterResources->forWorldActor(actor);
    return presentation?&assets->characterImages.at(presentation->at("ui").at("file").get<std::string>()):nullptr;
}
unsigned InterfaceView::imageSpacing(const std::array<uint8_t,8>& actors,const char* field) const {
    unsigned spacing=32;
    for(unsigned actor:actors)if(imagesForWorld(actor))spacing=std::min(spacing,uiForWorld(actor).at(field).get<unsigned>());
    return spacing;
}
std::vector<uint32_t> InterfaceView::menu(const MenuPresentation& presentation)const{
    const auto& definitions=*this->assets->definitions;
    const auto& banks=this->assets->banks;
    const auto& menu=presentation.state;
    Plane v(content,*this->assets,false,menuTiles);const auto& a=definitions.at("menu");const auto& s=definitions.at("shop");
    for(const auto& presentation:assets->characterResources->presentations()){
        const auto& ui=presentation.at("ui");for(unsigned i=0;i<2;++i)v.glyph(ui.at("name_glyphs").at(i),ui.at("glyph_tiles").at(i));
    }
    struct Portrait {const SpriteBank* images;int x,y;};std::vector<Portrait> portraits;
    auto portrait=[&](unsigned id,int x,int y){if(const auto* images=imagesForWorld(id))portraits.push_back({images,x*8,y*8});};
    auto finish=[&]{auto out=v.render();for(const auto& p:portraits)characterSprite(out,*p.images,"menu",p.x,p.y);return out;};
    auto summary=[&](size_t seat,int x,int y){
        const auto& character=presentation.actors[seat];
        if(!character.present)return;
        const auto& c=character;
        v.map(uiForWorld(character.sprite).at("name_map"),4,2,x,y);
        v.map(a.at("status"),7,3,x,y+2);
        const unsigned dim=!c.hp;
        // The two label tiles end at x+1. The slash uses x+6, and the frame starts at x+10.
        v.small(c.level,4,x+5,y+2,dim);
        v.small(c.hp,4,x+5,y+3,dim);
        v.small(c.maxHp,3,x+9,y+3,dim);
        v.small(c.mp,4,x+5,y+4,dim);
        v.small(c.maxMp,3,x+9,y+4,dim);
    };
    auto root=[&]{v.frame(2,1,5,19);v.frame(2,22,9,3);v.frame(12,1,18,24);v.map(a.at("root_map"),4,18,3,2);v.number(presentation.gold,7,9,23);v.map(s.at("currency"),1,2,10,23);for(unsigned i=0;i<4;++i){if(!presentation.actors[i].present)break;int y=2+i*6;portrait(presentation.actors[i].sprite,presentation.actors[i].rear?15:13,y);summary(i,20,y);}};
    int arrowX=8,arrowY=16+int(menu.row)*16;bool showArrow=true;
    const auto actorSeat=std::min<size_t>(menu.actor,presentation.actors.size()-1);
    const unsigned actor=presentation.actors[actorSeat].sprite;
    const MenuActor* c=presentation.actors[actorSeat].present?&presentation.actors[actorSeat]:nullptr;
    if((menu.page==MenuPage::Items||menu.page==MenuPage::Tactics)&&menu.stage==MenuStage::Recipient){
        root();v.clear(2,1,10,25);v.frame(2,1,9,3);v.frame(2,5,3,3);unsigned quantity=0;
        if(menu.page==MenuPage::Items){const auto& entry=presentation.selectedEntry;v.name(entry.item,0x358);quantity=entry.quantity;}
        else if(c){unsigned id=c->tactics[menu.row];if(const auto it=this->assets->skillNames.find(id);it!=this->assets->skillNames.end()){v.text(it->second,0x358);quantity=this->assets->skillCosts.at(id);}}
        v.map(a.at("use_name"),8,2,3,2);v.number(quantity,2,4,6,0,true);auto out=finish();
        const bool group=menu.page==MenuPage::Items?presentation.selectedItemGroup:presentation.selectedTacticGroup;
        if(group){for(unsigned i=0;i<4&&presentation.actors[i].sprite;++i)v.cursor(out,136,16+i*48,presentation.frame);}else v.cursor(out,136,16+menu.recipient*48,presentation.frame);return out;
    }
    if(menu.page==MenuPage::Root||menu.page==MenuPage::Formation||menu.choosingActor){root();if(menu.page==MenuPage::Formation||menu.choosingActor){arrowX=136;arrowY=16+int(menu.choosingActor?menu.actor:menu.row)*48;}}
    else if(menu.page==MenuPage::Status&&c){
        v.frame(2,1,5,3);v.frame(13,1,17,24);v.frame(2,7,9,18);v.map(a.at("root_map"),4,2,3,2,24);portrait(actor,14,2);summary(actorSeat,20,2);v.map(a.at("status_map"),12,17,14,8);v.map(a.at("status_left"),8,17,3,8);v.clear(14,20,16,2);const auto gear=c->equipmentStats;const uint64_t base[]={c->strength,c->defense,c->intelligence,c->speed};const int contributions[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(base[i],3,23,8+i*3);v.number(unsigned(std::abs(contributions[i])),3,29,8+i*3,contributions[i]<0?1:0);if(contributions[i]<0)v.map(a.at("minus"),1,2,27,17);}v.number(c->remainingXp,5,29,23);v.text(definitions.at("skill_names").at(11),0x200);
        unsigned skillTile=0x210;
        for(auto skill:c->specialSkills){
            if(skillTile>=0x260)break;
            v.text(this->assets->skillNames.at(skill),skillTile);
            skillTile+=16;
        }
        if(menu.stage!=MenuStage::Overview&&!c->traits.empty()){
            v.clear(0,7,32,20);
            v.frame(0,7,31,19);
            showArrow=false;
        }else if(!c->traits.empty()){
            const unsigned selectedTrait=menu.row%unsigned(c->traits.size());
            arrowX=144+int(selectedTrait)*48;
            arrowY=160;
            showArrow=true;
        }else{
            showArrow=false;
        }
    }else if(menu.page==MenuPage::Items){
        v.frame(1,1,5,3);v.frame(7,1,23,3);v.frame(1,5,29,3);v.frame(1,9,29,17);v.map(a.at("root_map"),4,2,2,2);v.map(a.at("actions"),18,2,10,2);v.map(a.at("description"),28,2,2,6);v.map(a.at("bag_map"),22,16,5,10);
        const auto& entries=presentation.bagEntries;unsigned first=menu.first;
        for(unsigned i=0;i<16&&first+i<entries.size();++i){const auto& entry=entries[first+i];v.item(entry.item,entry.quantity,0x200+i*16,3+(i&1)*14,10+(i/2)*2,true);}
        if(menu.stage==MenuStage::Overview){arrowX=64+int(menu.action)*56;arrowY=16;}else{unsigned index=menu.row;arrowX=8+int(index&1)*112;arrowY=80+int((index-first)/2)*16;unsigned id=entries.at(index).item;if(menu.stage==MenuStage::Confirm)v.text(definitions.at("prompts").at(0),0x320,14);else if(const auto it=this->assets->itemDescriptions.find(id);it!=this->assets->itemDescriptions.end())v.text(it->second,0x320,14);}
    }else if(menu.page==MenuPage::Equipment&&c){
        v.frame(1,1,29,7);v.frame(1,9,29,3);v.frame(1,13,29,13);v.map(a.at("equipment"),20,6,4,2);v.map(a.at("attributes"),10,11,17,14);v.map(a.at("description"),28,2,2,10);for(unsigned i=0;i<6;++i){unsigned id=c->equipmentItems[i];const auto iconIt=this->assets->itemIcons.find(id);unsigned type=iconIt!=this->assets->itemIcons.end()?iconIt->second:0;v.name(id,0x358+i*16);if(id&&type&&type<=12)v.map(s.at("icons"),2,2,a.at("icon_xy").at(i*2),a.at("icon_xy").at(i*2+1),(type-1)*4);}const auto gear=c->equipmentStats;const int contributions[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(unsigned(std::abs(contributions[i])),3,25,14+i*3,contributions[i]<0?1:0);if(contributions[i]<0)v.map(a.at("minus"),1,2,23,23);}arrowX=a.at("cursor_xy").at(menu.field*2).get<int>()-128;arrowY=a.at("cursor_xy").at(menu.field*2+1).get<int>()-128;
        unsigned id=c->equipmentItems[menu.field];
        if((menu.stage!=MenuStage::Overview)){
            const auto& rows=c->equipmentOptions;
            v.map(a.at("candidate_map"),8,12,5,14);for(unsigned i=0;i<6&&menu.first+i<rows.size();++i)if(rows[menu.first+i])v.item(rows[menu.first+i]->item,rows[menu.first+i]->quantity,0x200+i*16,3,14+i*2);
            if(menu.row<rows.size()){const auto entry=rows[menu.row];id=entry?entry->item:0;const auto candidate=c->equipmentPreview?*c->equipmentPreview:gear;const int values[]={candidate.attack,candidate.defense,candidate.intelligence,candidate.speed},current[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(unsigned(std::abs(values[i])),3,29,14+i*3,values[i]<current[i]?1:values[i]>current[i]?2:0);if(values[i]<0)v.map(a.at("minus"),1,2,27,23);}}
            arrowX=8;arrowY=112+int(menu.row-menu.first)*16;
        }
        if(const auto it=this->assets->itemDescriptions.find(id);it!=this->assets->itemDescriptions.end())v.text(it->second,0x320,14);
    }else if(menu.page==MenuPage::Tactics&&c){
        v.frame(1,1,5,7);v.frame(7,1,23,7);v.frame(1,9,29,3);v.frame(1,13,29,13);v.map(definitions.at("tactics").at("actions"),4,6,2,2);portrait(actor,9,3);summary(actorSeat,15,3);v.map(a.at("description"),28,2,2,10);v.map(a.at("bag_map"),22,12,5,14);const auto& skills=c->tactics;unsigned first=menu.first;
        for(unsigned i=0;i<12&&i+first<skills.size();++i){unsigned id=skills[i+first];const auto nameIt=this->assets->skillNames.find(id);unsigned kind=0,cost=0;if(nameIt!=this->assets->skillNames.end()){kind=this->assets->skillIcons.at(id);cost=this->assets->skillCosts.at(id);v.text(nameIt->second,0x200+i*16,4,!kind&&cost<=c->mp?2:3);v.map(definitions.at("tactics").at("icons"),2,2,3+(i&1)*14,14+(i/2)*2,kind*4);v.number(cost,2,14+(i&1)*14,14+(i/2)*2,kind||cost>c->mp?1:0,true);}}
        if(menu.stage==MenuStage::Overview){arrowX=0;arrowY=16+int(menu.action)*16;}else{arrowX=8+int(menu.row&1)*112;arrowY=112+int((menu.row-first)/2)*16;if(menu.stage==MenuStage::Confirm||menu.prompt)v.text(definitions.at("prompts").at(menu.stage==MenuStage::Confirm?0:menu.prompt),0x320,14);else if(menu.row<skills.size()){if(const auto it=this->assets->skillDescriptions.find(skills[menu.row]);it!=this->assets->skillDescriptions.end())v.text(it->second,0x320,14);}}
        if(menu.action==1&&(menu.stage!=MenuStage::Overview)){v.clear(8,2,6,6);v.frame(7,1,7,7);unsigned row=0;for(unsigned i=0;i<4;++i){if(presentation.actors[i].present&&i!=actorSeat){v.map(uiForWorld(presentation.actors[i].sprite).at("name_map"),4,2,8,2+row*2);++row;}}if(menu.stage==MenuStage::Transfer){arrowX=48;arrowY=16+int(menu.recipient)*16;}}
    }else if(menu.page==MenuPage::Keys){v.frame(1,1,29,25);v.map(a.at("key_map"),28,24,2,2);for(const auto& item:presentation.keyItems)if(!item.empty()&&item.id<10)v.text(definitions.at("key_names").at(item.id),0x200+item.position*16);showArrow=false;}
    else if(menu.page==MenuPage::Reserve){
        root();for(auto& p:portraits)p.x-=96;auto saved=v.front;v.front={};
        for(unsigned y=0;y<26;++y)for(unsigned x=0;x<=18;++x)v.front[y*32+x]=saved[y*32+x+12];
        for(unsigned i=0;i<4;++i){
            const auto& reserve=presentation.actors[i+4];if(!reserve.present)break;
            portrait(reserve.sprite,20,2+i*6);v.map(uiForWorld(reserve.sprite).at("name_map"),4,2,26,2+i*6);
            v.map(a.at("status"),7,3,26,4+i*6);
            v.small(reserve.level,3,30,4+i*6);v.small(reserve.maxHp,3,30,5+i*6);v.small(reserve.maxMp,3,30,6+i*6);
        }
        arrowX=menu.partyFrom==255?48:192;arrowY=16+int(menu.row)*48;
    }
    else if(menu.page==MenuPage::Display){root();v.frame(2,20,9,5);v.map(a.at("display_map"),8,4,3,21);arrowX=8;arrowY=168+int(menu.row)*16;}
    else if(isRecordPage(menu.page)){

        const bool loadOnly=menu.page==MenuPage::LoadRecords;

        v.frame(1,0,loadOnly?5:11,3);

        if(loadOnly){Json label=Json::array();for(unsigned row=0;row<2;++row)for(unsigned col=6;col<10;++col)label.push_back(a.at("record_actions").at(row*10+col));v.map(label,4,2,2,1);}

        else v.map(a.at("record_actions"),10,2,2,1);

        for(unsigned slot=0;slot<3;++slot){unsigned y=5+slot*8;v.frame(1,y-1,29,7);v.map(a.at("record_time"),12,2,6,y);

            const auto& record=menu.recordPreviews[slot];unsigned seconds=record.frames/60;v.number(seconds/3600,3,5,y);v.number((seconds/60)%60,2,10,y);v.number(seconds%60,2,15,y);}

        const bool selecting=loadOnly||menu.stage!=MenuStage::Overview;

        arrowX=selecting?0:int(menu.action)*48;arrowY=selecting?40+int(menu.row)*64:8;}

    auto out=finish();
    if(menu.page==MenuPage::Status&&c){
        if(menu.stage==MenuStage::Overview){
            panelUtf8Line(content,out,"特性",144,160,176,v.palette[2]);
            for(size_t i=0;i<std::min<size_t>(2,c->traits.size());++i){
                const auto& trait=c->traits[i];
                panelUtf8Line(content,out,trait.name,192+int(i)*48,160,272,trait.unlocked?v.palette[2]:v.palette[3]);
            }
        }else if(!c->traits.empty()){
            const auto& trait=c->traits[menu.row%c->traits.size()];
            const std::string status=trait.unlocked?" 已解锁":(" "+std::to_string(trait.minLevel)+"级解锁");
            panelUtf8Line(content,out,trait.name,40,64,280,v.palette[2]);
            panelUtf8Line(content,out,status,40+int(utf8Glyphs(trait.name).size())*16,64,280,trait.unlocked?v.palette[2]:v.palette[3]);
            panelUtf8Wrapped(content,out,trait.description,40,82,240,8,v.palette[2]);
        }
    }

    if(isRecordPage(menu.page))for(unsigned slot=0;slot<3;++slot){

        const auto& record=menu.recordPreviews[slot];

        const auto& recordActors=presentation.recordActors[slot];
        const unsigned spacing=imageSpacing(recordActors,"record_spacing");

        if(!record.valid)continue;

        for(unsigned i=0;i<8;++i){

            const unsigned actor=recordActors[i];

            if(const auto* images=imagesForWorld(actor))characterSprite(out,*images,"record",16+i*spacing,(7+slot*8)*8);

        }

    }

    if(menu.choosingActor)v.cursor(out,8,16+menu.rootRow*16,presentation.frame,false);
    if(menu.page==MenuPage::Items&&(menu.stage!=MenuStage::Overview))v.cursor(out,64+menu.action*56,16,presentation.frame,false);
    if(menu.page==MenuPage::Equipment&&(menu.stage!=MenuStage::Overview))v.cursor(out,a.at("cursor_xy").at(menu.field*2).get<int>()-128,a.at("cursor_xy").at(menu.field*2+1).get<int>()-128,presentation.frame,false);
    if(menu.page==MenuPage::Tactics&&(menu.stage!=MenuStage::Overview)&&menu.stage!=MenuStage::Recipient){v.cursor(out,0,16+menu.action*16,presentation.frame,false);if(menu.stage==MenuStage::Transfer)v.cursor(out,8+(menu.row&1)*112,112+((menu.row-menu.first)/2)*16,presentation.frame,false);}
    if(menu.page==MenuPage::Reserve&&menu.partyFrom!=255&&(presentation.frame&3)>1)v.cursor(out,48,16+menu.partyFrom*48,presentation.frame,true);
    if(menu.page==MenuPage::Display)v.cursor(out,8,16+menu.rootRow*16,presentation.frame,false);
    if(menu.page==MenuPage::Records&&(menu.stage!=MenuStage::Overview))v.cursor(out,menu.action*48,8,presentation.frame,false);
    if(showArrow)v.cursor(out,arrowX,arrowY,presentation.frame);
    if(menu.page==MenuPage::Formation&&menu.partyFrom!=255&&(presentation.frame&3)>1)v.cursor(out,140,18+menu.partyFrom*48,presentation.frame,true);
    if(menu.page==MenuPage::Items&&menu.stage==MenuStage::List&&menu.armed!=255&&menu.armed>=menu.first&&menu.armed<menu.first+16&&(presentation.frame&3)>1)v.cursor(out,12+(menu.armed&1)*112,82+((menu.armed-menu.first)/2)*16,presentation.frame,true);
    if(menu.page==MenuPage::Tactics&&menu.stage==MenuStage::List&&menu.armed!=255&&menu.armed>=menu.first&&menu.armed<menu.first+12&&(presentation.frame&3)>1)v.cursor(out,12+(menu.armed&1)*112,114+((menu.armed-menu.first)/2)*16,presentation.frame,true);
    return out;
}
std::vector<uint32_t> InterfaceView::shop(const ShopPresentation& presentation)const{
    const auto& definitions=*this->assets->definitions;
    const auto& banks=this->assets->banks;
    const auto& state=presentation.state;
    if(state.forge&&state.stage!=ShopStage::Action)return crafting(presentation);

    using Caption=ShopCanvas::Caption;
    using Comparison=ShopCanvas::Comparison;
    ShopCanvas view(content,*this->assets,shopTiles);
    const auto& assets=definitions.at("shop");
    view.frame(40,8,120,24);
    view.frame(168,8,104,24);
    view.frame(40,40,232,24);
    view.frame(40,72,168,88);
    view.frame(216,72,56,88);
    view.frame(40,168,232,40);
    view.caption(Caption::Actions,56,16);
    view.caption(Caption::Stock,224,80);
    view.number(presentation.gold,7,256,16);
    view.currency(264,16);

    const auto& rows=presentation.rows;
    const unsigned first=state.first,selected=presentation.selected;
    if(state.stage!=ShopStage::Action){
        for(unsigned row=0;row<5&&first+row<rows.size();++row){
            const auto& item=rows[first+row];
            const auto* info=item.definition?&*item.definition:nullptr;
            const int y=80+16*int(row);
            view.listName(item.item,row,72,y);
            if(!info)continue;
            view.itemIcon(info->shopIcon(),56,y);
            view.number(state.sell?info->sellPrice.value_or(0):info->price,5,184,y);
            view.currency(192,y);
        }
        view.number(selected?presentation.selectedQuantity:0,5,264,96);
    }
    if(state.stage==ShopStage::Quantity){
        const unsigned price=presentation.price;
        view.clear(56,80,144,80);
        view.quantityName(selected,72,80);
        view.itemIcon(presentation.selectedDefinition?presentation.selectedDefinition->shopIcon():0,56,80);
        view.caption(state.sell?Caption::SellQuantity:Caption::BuyQuantity,56,104);
        view.caption(Caption::Total,56,128);
        view.number(price,5,184,80);
        view.number(state.quantity,2,192,104);
        view.number(price*state.quantity,7,184,128);
        view.currency(192,80);
        view.currency(192,128);
    }

    std::array<uint8_t,8> actors{};
    for(unsigned i=0;i<actors.size();++i)actors[i]=presentation.actors[i].sprite;
    const unsigned spacing=imageSpacing(actors);
    for(unsigned i=0;i<actors.size();++i){
        const auto& actor=presentation.actors[i];
        if(actor.comparison){
            const Comparison mark=*actor.comparison==ShopComparison::Increase?Comparison::Increase:
                *actor.comparison==ShopComparison::Decrease?Comparison::Decrease:Comparison::Same;
            view.comparison(mark,48+i*spacing,192);
        }
    }
    auto image=view.render();
    const auto foreground=view.foreground();
    for(unsigned i=0;i<actors.size();++i){
        const bool alternate=presentation.actors[i].highlighted&&((presentation.frame&15)>7);
        if(const auto* sprite=imagesForWorld(actors[i]))
            view.portrait(image,*sprite,alternate?"shop_second":"shop_first",
                          48+i*spacing,176-(alternate?4:0),foreground);
    }
    const auto& labels=presentation.labels;
    view.text(image,labels.at("forge"),120,16);
    view.text(image,labels.at("cost"),176,16);
    view.cursor(image,state.forge?104:state.sell?72:40,16,presentation.frame,state.stage==ShopStage::Action);
    if(state.stage==ShopStage::Items)view.cursor(image,40,80+16*int(state.row-first),presentation.frame);
    return image;
}

std::vector<uint32_t> InterfaceView::crafting(const ShopPresentation& presentation)const{
    const auto& state=presentation.state;
    const auto& labels=presentation.labels;
    const auto& first=presentation.firstMaterials;
    const auto& second=presentation.secondMaterials;
    const auto* recipe=presentation.recipe?&*presentation.recipe:nullptr;
    ShopCanvas view(content,*this->assets,shopTiles,true);
    view.frame(40,8,112,120);
    view.frame(160,8,112,120);
    view.frame(40,128,232,64);
    view.frame(40,192,232,32);
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        view.number(presentation.firstQuantities[i],3,136,40+int(i-state.first)*16);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        view.number(presentation.secondQuantities[i],3,264,40+int(i-state.secondFirst)*16);
    if(state.firstMaterial&&state.secondMaterial){
        view.number(recipe?recipe->product.quantity:2,2,200,136);
        if(recipe&&presentation.recipeProduct){
            const auto& prod=*presentation.recipeProduct;
            view.number(unsigned(std::max(0,prod.attack)),2,88,168);
            view.number(unsigned(std::max(0,prod.defense)),3,144,168);
            view.number(unsigned(std::abs(prod.intelligence)),2,200,168);
            view.number(unsigned(std::abs(prod.speed)),2,264,168);
            if(prod.intelligence<0)view.minus(184,168);
            if(prod.speed<0)view.minus(240,168);
            if(state.stage==ShopStage::CraftConfirm)view.number(recipe->gold,5,152,200);
        }
    }

    auto image=view.render();
    const auto text=[&](const Json& glyphs,int x,int y){view.text(image,glyphs,x,y);};
    text(labels.at("material_one"),48,16);
    text(labels.at("material_two"),168,16);
    const auto& names=this->assets->itemNames;
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        view.text(image,names.at(first[i]),48,40+int(i-state.first)*16,state.firstMaterial==first[i]);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        view.text(image,names.at(second[i]),168,40+int(i-state.secondFirst)*16,state.secondMaterial==second[i]);
    if(state.stage==ShopStage::Items)view.cursor(image,32,40+int(state.row-state.first)*16,presentation.frame);
    if(state.stage==ShopStage::CraftSecond)view.cursor(image,152,40+int(state.secondRow-state.secondFirst)*16,presentation.frame);
    if(state.firstMaterial&&state.secondMaterial){
        const unsigned product=recipe?recipe->product.item:12;
        text(labels.at("result"),48,136);
        text(names.at(product),104,136);
        view.multiplier(image,176,136);
        text(this->assets->itemDescriptions.at(product),48,152);
        if(recipe){
            text(labels.at("attack"),48,168);
            text(labels.at("defense"),96,168);
            text(labels.at("intelligence"),160,168);
            text(labels.at("speed"),216,168);
        }
    }
    if(state.stage==ShopStage::CraftNotice)text(labels.at(state.notice),48,200);
    else if(state.stage==ShopStage::CraftConfirm){
        text(labels.at("execute"),64,200);
        text(labels.at("cancel"),184,200);
        view.cursor(image,state.operation?168:48,200,presentation.frame);
    }else text(labels.at("craft_hint"),48,200);
    return image;
}
void InterfaceView::treasure(const TreasurePresentation& presentation,std::vector<uint32_t>& out,
                             const std::vector<uint8_t>& frame,const std::vector<uint8_t>& cursor)const{
    const auto& definitions=*this->assets->definitions;
    const auto& treasure=presentation.state;
    Plane v(content,*this->assets,false,menuTiles);std::copy(frame.begin(),frame.end(),v.tiles.begin()+0x500*32);for(unsigned i=0;i<64;++i)v.palette[i]=mdColorToRgb(presentation.palette[i]);const auto& a=definitions.at("treasure");
    auto panel=[&](const Json& words,unsigned width,unsigned height,unsigned left,unsigned top){
        for(unsigned y=0;y<height*8;++y)for(unsigned x=0;x<width*8;++x){
            const unsigned attr=words.at((y/8)*width+x/8),tile=attr&2047;
            const bool textArea=(tile>=0x540&&tile<0x558)||(tile>=0x5a0&&tile<0x5c0);
            const unsigned p=textArea?((attr>>13)&3)*16+9:v.pixel(attr,x&7,y&7);
            if(p)out[(top+y)*320+left+x]=v.palette[p];
        }
    };
    auto text=[&](const Json& glyphs,unsigned left,unsigned top,unsigned limit){for(unsigned i=0;i<std::min(unsigned(glyphs.size()),limit);++i){v.glyph(glyphs.at(i),0x100,15);for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned p=v.pixel(0x100+(y/8)*2+x/8,x&7,y&7);out[(top+y)*320+left+i*16+x]=v.palette[32+(p?p:9)];}}};
    panel(a.at("popup"),14,4,104,32);const auto& reward=treasure.reward;Json glyphs;
    if(reward.kind==RewardKind::Cash)glyphs=definitions.at("skill_names").at(reward.id);
    else if(reward.kind==RewardKind::Item){
        for(const auto& glyph:this->assets->itemNames.at(reward.id))glyphs.push_back(glyph);
    }else if(reward.kind==RewardKind::Tactic){
        for(const auto& glyph:this->assets->skillNames.at(reward.id))glyphs.push_back(glyph);
    }else{
        for(auto glyph:definitions.at("key_names").at(reward.id))glyphs.push_back(glyph);
    }
    text(glyphs,112,40,6);
    if((treasure.stage==TreasureStage::Recipient)){panel(a.at("selection"),6,10,136,64);for(unsigned i=0;i<4;++i){unsigned id=presentation.recipientSprites[i];if(imagesForWorld(id))text(uiForWorld(id).at("name_glyphs"),144,72+i*16,2);}for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned tile=(x/8)*2+y/8,p=cursor.at(tile*32+(y%8)*4+(x%8)/2);p=x&1?p&15:p>>4;if(p)out[(72+treasure.recipient*16+y)*320+128+((presentation.frame&15)>7?4:0)+x]=v.palette[32+p];}}
}

std::vector<uint32_t> InterfaceView::battle(const OriginalBattle& runtime,const BattleMenuState& menu,bool withCursors)const{
    const auto& definitions=*this->assets->definitions;
    auto out=runtime.render();Plane v(content,*this->assets,false,menuTiles);const auto& a=definitions.at("battle");const auto& state=runtime.state;
    std::copy_n(runtime.view.tileAtlas().begin(),v.tiles.size(),v.tiles.begin());
    for(unsigned i=0;i<64;++i)v.palette[i]=mdColorToRgb(runtime.view.colors()[i]);
    auto font=[&](unsigned id,unsigned tile,unsigned ink){v.glyph(id,tile,ink,11);};
    const auto& ui=runtime.menuPresentation;
    auto ready=runtime.readyAllies();
    const auto includesPanel=[&](OriginalBattlePanel panel){
        return ui.panel==panel||(ui.busy()&&(ui.from==panel||ui.to==panel));
    };
    const bool commands=includesPanel(OriginalBattlePanel::Command);
    const bool listing=includesPanel(OriginalBattlePanel::List);
    Json enemy=a.at("enemy_window"),command=a.at("command_window"),right=a.at("party_window"),compact=a.at("compact_window");
    for(unsigned i=0;i<state.clock.allyCount;++i){const auto& c=state.party[i];const auto& unit=state.units[i];
        for(unsigned j=0;j<2;++j){unsigned tile=a.at("party_tiles").at(i*2+j),ink=!ready.empty()&&menu.actor==i?2:9;const auto* presentation=assets->characterResources->forCharacter(c.id);
            if(!presentation)throw std::runtime_error("Missing battle character resource");
            v.glyph(presentation->at("ui").at("name_glyphs").at(j),tile,ink,presentation->at("ui").at("battle_name_background"));}

        unsigned d=28+i*44;right[d]=0x21d;right[d+1]=0x21e;right[d+5]=0x21a;right[d+6]=0x21c;right[d+10]=0x21b;right[d+11]=0x21c;compact[14+i*18]=0x21a;compact[23+i*18]=0x21b;
        auto number=[&](uint64_t value,uint64_t threshold,const Json& offsets,unsigned at,bool level){
            const unsigned base=!value?0x205:value<=threshold?0x210:0x206;
            const int dest=int16_t(offsets.at(at).get<unsigned>())/2,simple=int16_t(offsets.at(at+1).get<unsigned>())/2;
            const unsigned width=level?2:3;
            const auto decimal=std::to_string(value);
            if(decimal.size()>width){
                const auto start=v.packedNumber(decimal,width,1,[&](unsigned digit,unsigned){return base+digit;});
                for(unsigned j=0;j<width;++j){right.at(dest+j)=start+j;if(!level)compact.at(simple+j)=start+j;}
                return;
            }
            for(unsigned j=0;j<width;++j){
                const auto digit=unsigned(value%10);value/=10;
                right.at(dest+width-1-j)=base+digit;
                if(!level)compact.at(simple+width-1-j)=base+digit;
            }
        };
        number(unit.hp,combat_arithmetic::percent(c.maxHp,30),a.at("number_offsets"),i*2,false);
        number(unit.mp,combat_arithmetic::percent(c.maxMp,30),a.at("number_offsets"),8+i*2,false);
        number(c.level,0,a.at("level_offsets"),i*2,true);
        for(unsigned style=0;style<2;++style){unsigned value=style?c.recoveryMeter:state.clock.meters[i];Json bar=a.at(value>=33?(style?"charge_full":"meter_full"):"meter_empty");if(value&&value<33){for(unsigned j=0;j<value/8;++j)bar[1+j]=style?0x231:0x227;if(value&7)bar[1+value/8]=(style?0x229:0x21f)+(value&7);}int dest=int16_t(a.at("meter_offsets").at(i*2+style).get<unsigned>())/2;for(unsigned j=0;j<6;++j)right.at(dest+j)=bar[j];}
    }
    if(commands){
        const auto options=runtime.availableCommands(menu.actor);
        for(unsigned i=0;i<battleCommandGrid.size();++i){
            const bool enabled=options.allows(battleCommandGrid[i]);
            for(unsigned j=0;j<2;++j)font(a.at("command_fonts").at(i*5+j*2),a.at("command_fonts").at(i*5+j*2+1),enabled?2:7);
        }
    }
    struct EnemyBarRow { unsigned row=0,slot=4; std::vector<unsigned> glyphs; };
    std::vector<EnemyBarRow> enemyBarRows;
    for(unsigned r=1;r<9;++r)for(unsigned c=0;c<9;++c)enemy.at(r*9+c)=0x103;
    {unsigned packed=0;for(unsigned i=4;i<4u+state.clock.enemyCount;++i){unsigned id=state.units[i].enemyId;if(!id||!state.units[i].active||state.units[i].outOfFight())continue;
            std::vector<unsigned> glyphs;
            for(unsigned j=0;j<3;++j){unsigned glyph=a.at("enemy_names").at(id*3+j);if(!glyph||glyph==0x13000u||glyph==0x10020u)continue;glyphs.push_back(glyph);}
            enemyBarRows.push_back({packed,i,std::move(glyphs)});
            ++packed;}}
    v.map(enemy,9,9,0,18);v.map(a.at("divider"),1,9,9,18);v.map(right,22,9,10,18);
    const auto enemyPlane=v.front;v.map(command,9,9,0,18);const auto commandPlane=v.front;
    auto listPlain=commandPlane,listPlane=commandPlane;
    if(listing){
        const auto& ids=menu.listIds;
        const auto& costs=menu.listValues;
        const auto& display=ui.displayedList;
        v.map(compact,9,9,0,18);v.map(a.at("list_window"),22,9,10,18);listPlain=v.front;
        if(ui.listTextReady){
            Json textMap=a.at("list_map");
            if(ui.ring)for(auto& entry:textMap){unsigned attr=entry.get<unsigned>(),tile=attr&2047;
                if(tile>=0x184&&tile<0x1e4){unsigned relative=tile-0x184;tile=0x184+((relative/16+ui.ring*2)%6)*16+relative%16;}
                else if(tile>=0x1e4&&tile<0x1fc){unsigned relative=tile-0x1e4;tile=0x1e4+((relative/4+ui.ring*2)%6)*4+relative%4;}
                entry=(attr&~2047u)|tile;
            }
            v.map(textMap,21,8,11,19);
        }
        listPlane=v.front;
        std::fill(v.tiles.begin()+0x184*32,v.tiles.begin()+0x1fc*32,0xbb);const auto& digits=a.at("list_digits").get_ref<const std::string&>();
        for(unsigned logical=0;logical<6;++logical){unsigned row=(logical+ui.ring*2)%6;int entry=display.rows[logical];if(entry<0||unsigned(entry)>=ids.size())continue;unsigned id=ids[unsigned(entry)];const auto& glyphs=(menu.command==BattleCommandKind::Item?this->assets->itemNames:this->assets->skillNames).at(id);for(unsigned j=0;j<4;++j)font(glyphs.at(j),0x184+row*16+j*4,2);unsigned value=costs[unsigned(entry)];if(value)for(unsigned j=0;j<2;++j){unsigned digit=j?value%10:value/10;for(unsigned k=0;k<64;++k)v.tiles[(0x1e4+row*4+j*2)*32+k]=uint8_t(std::stoul(digits.substr(digit*128+k*2,2),nullptr,16));}}
    }
    auto panel=[&](OriginalBattlePanel kind,bool plain)->const std::array<uint16_t,1024>&{return kind==OriginalBattlePanel::Enemy?enemyPlane:kind==OriginalBattlePanel::Command?commandPlane:plain?listPlain:listPlane;};
    if(ui.stage==OriginalBattleMenuPresentation::Stage::Window){v.front=panel(ui.from,true);ui.window.compose(v.front,panel(ui.from,true),panel(ui.to,true));}
    else v.front=panel(ui.panel,false);
    for(unsigned y=144;y<216;++y)for(unsigned x=0;x<256;++x){unsigned p=v.pixel(v.front[(y/8)*32+x/8],x&7,y&7);out[y*320+x+32]=v.palette[p];}
    if(!ui.busy()&&ui.panel==OriginalBattlePanel::Enemy&&!enemyBarRows.empty()){
        static constexpr uint8_t miniFont3[13][5]={
            {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
            {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
            {5,5,6,5,5},{5,7,5,5,5},{0,0,0,0,0}
        };
        static constexpr uint8_t miniFont4[13][5]={
            {15,9,9,9,15},{2,6,2,2,7},{15,1,15,8,15},{15,1,15,1,15},{9,9,15,1,1},
            {15,8,15,1,15},{15,8,15,9,15},{15,1,2,4,4},{15,9,15,9,15},{15,9,15,1,15},
            {9,10,12,10,9},{9,15,15,9,9},{0,0,0,0,0}
        };
        auto drawMiniHp=[&](uint64_t hp,int left,int right,int top,uint32_t ink){
            std::string label=std::to_string(hp);
            if(label.size()>6){
                if(hp>=1000000ull)label=std::to_string(hp/1000000ull)+"M";
                else label=std::to_string(hp/1000ull)+"K";
            }
            const int n=int(label.size());
            const int avail=right-left;
            const bool wide=n<=4;
            const int glyphW=wide?4:3;
            int gap=1;
            if(n>1){
                const int maxGap=wide?4:2;
                gap=std::clamp((avail-n*glyphW)/(n-1),1,maxGap);
            }
            const int totalW=n*glyphW+(n-1)*gap;
            int x=left+(avail-totalW)/2;
            for(char ch:label){
                const int idx=(ch>='0'&&ch<='9')?(ch-'0'):(ch=='K'?10:(ch=='M'?11:12));
                for(int r=0;r<5;++r){
                    const uint8_t bits=wide?miniFont4[idx][r]:miniFont3[idx][r];
                    for(int c=0;c<glyphW;++c){
                        if(!(bits&(1u<<(glyphW-1-c))))continue;
                        const int dx=x+c,dy=top+r;
                        if(dx+1<256&&dy+1<224)out[unsigned(dy+1)*320+unsigned(dx+1)+32]=0x081018;
                        if(dx>=0&&dx<256&&dy>=0&&dy<224)out[unsigned(dy)*320+unsigned(dx)+32]=ink;
                    }
                }
                x+=glyphW+gap;
            }
        };
        const int barLeft=49,barRight=73;
        const int innerW=barRight-barLeft-2;
        const uint32_t cBorder=v.palette[2],cBg=v.palette[11];
        const uint32_t cEnemyEdge=0xd84830,cEnemyCore=0xffb868,cEnemyFullTop=0xfff0a0,cEnemyFullBot=0xff5838;
        for(const auto& row:enemyBarRows){
            const int y0=152+int(row.row)*16;
            const int nameW=int(row.glyphs.size())*16;
            const int nameX=1+(48-nameW)/2;
            for(size_t g=0;g<row.glyphs.size();++g){
                const auto& rows=content.dialogueGlyph(row.glyphs[g]);
                const int gx=nameX+int(g)*16;
                for(int py=0;py<16;++py){
                    const unsigned bits=rows[size_t(py)];
                    for(int px=0;px<16;++px){
                        if(bits&(1u<<(15-px))){
                            const int dx=gx+px,dy=y0+py;
                            if(dx>=0&&dx<256&&dy>=0&&dy<224)out[unsigned(dy)*320+unsigned(dx)+32]=cBorder;
                        }
                    }
                }
            }
            const auto& unit=state.units[row.slot];
            const uint64_t maxHp=unit.maxHp?unit.maxHp:runtime.rules.enemy(unit.enemyId).hp;
            const uint32_t hpInk=(maxHp&&unit.hp<=combat_arithmetic::percent(maxHp,30))?0xffd060:cBorder;
            drawMiniHp(unit.hp,barLeft,barRight,y0+1,hpInk);
            const int barTop=y0+8;
            const unsigned value=state.clock.meters[row.slot];
            const bool full=value>=33;
            const int fillW=full?innerW:int((value*unsigned(innerW))/33u);
            for(int py=0;py<7;++py){
                const int dy=barTop+py;
                for(int dx=barLeft;dx<barRight;++dx){
                    const bool leftCap=dx==barLeft,rightCap=dx==barRight-1;
                    if((leftCap||rightCap)&&(py==0||py==6))continue;
                    uint32_t col=cBg;
                    if(py==0||py==6||leftCap||rightCap){
                        col=(leftCap||rightCap)&&(py==1||py==5)?cEnemyEdge:cBorder;
                    }else{
                        const int ix=dx-barLeft-1;
                        if(ix<fillW){
                            if(full){
                                if(py==2||py==4)col=cEnemyFullBot;
                                else if(py==3)col=cEnemyFullTop;
                            }else{
                                if(py==2||py==4)col=cEnemyEdge;
                                else if(py==3)col=cEnemyCore;
                            }
                        }
                    }
                    out[unsigned(dy)*320+unsigned(dx)+32]=col;
                }
            }
        }
    }
    if(!withCursors)return out;
    auto cursor=[&](unsigned tile,int x,int y,bool flip=false){v.sprite(out,runtime.view.tileAtlas(),tile*32,x,y,16,16,0,true,flip);};
    // Target selection retains a static copy of the command/list cursor
    // (10402A/1042BC/1046B8), while the active cursor has its own clock.
    const bool commandCursor=(!ui.busy()&&ui.panel==OriginalBattlePanel::Command&&menu.stage!=BattleMenuStage::Ready)||
        (ui.busy()&&ui.to==OriginalBattlePanel::List&&!ui.completing())||
        (ui.completing()&&ui.to==OriginalBattlePanel::Command&&ui.from!=OriginalBattlePanel::List)||
        ui.stage==OriginalBattleMenuPresentation::Stage::CommandInitialize;
    const bool listCursor=(!ui.busy()&&ui.panel==OriginalBattlePanel::List&&menu.stage>=BattleMenuStage::List)||(ui.completing()&&ui.to==OriginalBattlePanel::List);
    const bool pendingTarget=menu.stage==BattleMenuStage::Target&&!runtime.targetMenuInitialized;
    if(commandCursor){unsigned index=battleCommandGridIndex(menu.command);const bool animate=menu.stage==BattleMenuStage::Command||pendingTarget||(ui.busy()&&ui.to==OriginalBattlePanel::List);cursor(0x7c8,a.at("command_xy").at(index*2).get<int>()-128,a.at("command_xy").at(index*2+1).get<int>()-128-(animate&&runtime.menuCursor.alternate?2:0));}
    if(listCursor){
        const int selected=menu.list.cursor;
        cursor(0x7c4,76+(selected&1)*88-((menu.stage==BattleMenuStage::List||pendingTarget)&&runtime.menuCursor.alternate?2:0),152+(selected/2)*24);
    }
    if(!ready.empty()&&!ui.busy()&&menu.stage==BattleMenuStage::Target&&runtime.targetMenuInitialized){unsigned slot=menu.target;if(slot<8){auto position=runtime.view.targetCursorPosition(state,slot);const bool alternate=state.units[slot].ally?runtime.menuCursor.alternate:runtime.enemyCursor.alternate;cursor(0x7c4,position[0]-128-(alternate?2:0),position[1]-128,!state.units[slot].ally);}}
    if(ui.arrows.down)v.sprite(out,runtime.view.tileAtlas(),(0x7c0+(ui.arrows.downAlternate?2:0))*32,232,213,16,8,0,true);
    if(ui.arrows.up)v.sprite(out,runtime.view.tileAtlas(),(0x7c0+(ui.arrows.upAlternate?2:0))*32,232,145,16,8,0,true,false,true);
    if(ui.readyMarker.visible&&ui.readyMarker.actor<state.clock.allyCount){unsigned slot=ui.readyMarker.actor;v.sprite(out,runtime.view.tileAtlas(),(0x7cc+(ui.readyMarker.alternate?2:0))*32,int(state.x[slot])-120,int(state.y[slot])-135,16,8,0,true);}
    return out;
}
}
