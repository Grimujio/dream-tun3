#include "tt/render/interface_view.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/session.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
uint32_t color(unsigned c){auto e=[](unsigned v){return(v<<5)|(v<<2)|(v>>1);};return(e((c>>1)&7)<<16)|(e((c>>5)&7)<<8)|e((c>>9)&7);}
void panelText(const Content& content,std::vector<uint32_t>& pixels,const Json& glyphs,int x,int y,uint32_t ink){
    for(const auto& glyph:glyphs){
        const auto id=glyph.get<unsigned>();const bool ascii=id<0x10080;const int width=ascii?8:16;
        if(x+width>280)break;
        const auto& rows=content.dialogueGlyphRows(id);
        for(int row=0;row<16;++row){const auto bits=std::stoul(rows.at(row).get<std::string>(),nullptr,16);
            for(int col=0;col<width;++col)if((bits&(1u<<(15-col-(ascii?4:0))))&&x+col>=0&&y+row>=0&&y+row<224)
                pixels[(y+row)*320+x+col]=ink;
        }
        x+=width;
    }
}
Json panelNumber(const std::string& text){Json glyphs=Json::array();for(unsigned char c:text)glyphs.push_back(0x10000u+c);return glyphs;}
void characterSprite(std::vector<uint32_t>& out,const SpriteBank& images,const std::string& frame,int left,int top,const std::vector<bool>* foreground=nullptr){
    for(const auto& part:images.frame(frame).at("parts"))for(unsigned y=0;y<part.at("height").get<unsigned>();++y)for(unsigned x=0;x<part.at("width").get<unsigned>();++x){
        const int dx=left+part.at("x").get<int>()+int(x),dy=top+part.at("y").get<int>()+int(y);
        if(dx<0||dx>=256||dy<0||dy>=224)continue;
        if(foreground&&foreground->at(dy*256+dx)&&!part.at("priority").get<bool>())continue;
        const auto pixel=images.rgba(part,x,y);
        if(pixel>>24){auto& target=out[dy*320+dx+32];target=SpriteBank::blend(target,pixel,pixel>>24);}
    }
}

struct Plane {
    const Content& content;
    const Json& data;
    const std::map<std::string,std::vector<uint8_t>>& banks;
    std::array<uint8_t,65536> tiles{};
    std::array<uint16_t,1024> front{};
    std::array<uint32_t,64> palette{};
    Plane(const Content& c,const Json& d,const std::map<std::string,std::vector<uint8_t>>& b,bool shop):content(c),data(d),banks(b){
        const auto& colors=data.at(shop?"shop":"menu").at("palette");for(unsigned i=0;i<64;++i)palette[i]=color(colors.at(i));
        load(data.at("shop").at("ui_tiles"),0x140);load(data.at("shop").at("back_tiles"),0x500);
        const auto& labels=data.at(shop?"shop":"menu").at("labels");for(unsigned i=0;i<labels.size()&&labels.at(i).get<unsigned>();++i)glyph(labels.at(i),4+i*4);
    }
    void load(const Json& bank,unsigned tile){const auto& bytes=banks.at(bank.at("file"));if(tile*32+bytes.size()>tiles.size())throw std::runtime_error("Interface bank exceeds tile atlas");std::copy(bytes.begin(),bytes.end(),tiles.begin()+tile*32);}
    void glyph(unsigned id,unsigned tile,unsigned ink=2,unsigned background=0){
        if(tile>2044||id==0)return;
        const auto& rows=content.dialogueGlyphRows(id);
        for(unsigned t=0;t<4;++t)for(unsigned y=0;y<8;++y){unsigned bits=unsigned(std::stoul(rows.at((t/2)*8+y).get<std::string>(),nullptr,16));
            for(unsigned x=0;x<8;x+=2){unsigned shift=15-((t%2)*8+x);tiles[(tile+t)*32+y*4+x/2]=uint8_t(((bits&(1u<<shift))?ink<<4:background<<4)|((bits&(1u<<(shift-1)))?ink:background));}}
    }
    void text(const Json& glyphs,unsigned tile,unsigned limit=4,unsigned ink=2){for(unsigned i=0;i<std::min(limit,unsigned(glyphs.size()));++i)glyph(glyphs.at(i),tile+i*4,ink);}
    void map(const Json& words,unsigned width,unsigned height,int x,int y,unsigned offset=0,unsigned attribute=0){
        if(offset+width*height>words.size())throw std::runtime_error("Interface tile map outside resource");
        for(unsigned row=0;row<height;++row)for(unsigned col=0;col<width;++col)if(x+int(col)>=0&&x+int(col)<32&&y+int(row)>=0&&y+int(row)<32)front[(y+row)*32+x+col]=uint16_t(words.at(offset+row*width+col).get<unsigned>()|attribute);
    }
    void frame(int x,int y,unsigned w,unsigned h){for(unsigned row=0;row<=h;++row)for(unsigned col=0;col<=w;++col){unsigned v=0;if(!row)v=col==0?0x8144:col==w?0x8944:0x8145;else if(row==h)v=col==0?0x9144:col==w?0x9944:0x9145;else if(!col)v=0x8146;else if(col==w)v=0x8946;if(v&&x+int(col)<32&&y+int(row)<32)front[(y+row)*32+x+col]=uint16_t(v);}}
    void clear(int x,int y,unsigned w,unsigned h){for(unsigned row=0;row<h;++row)for(unsigned col=0;col<w;++col)front[(y+row)*32+x+col]=0;}
    void number(unsigned value,unsigned width,int right,int y,unsigned bank=0,bool zeroes=false){const auto& digits=data.at("shop").at("digit_map");for(unsigned i=0;i<width;++i){unsigned digit=value%10;front[y*32+right-i]=uint16_t((value||!i||zeroes)?digits.at(digit*2).get<unsigned>()|bank*0x2000:0);front[(y+1)*32+right-i]=uint16_t((value||!i||zeroes)?digits.at(digit*2+1).get<unsigned>()|bank*0x2000:0);value/=10;}}
    void small(unsigned value,unsigned width,int right,int y,unsigned bank=0){const auto& digits=data.at("menu").at("small_digits");for(unsigned i=0;i<width;++i){front[y*32+right-i]=uint16_t((value||!i)?digits.at(value%10).get<unsigned>()|bank*0x2000:0);value/=10;}}
    unsigned pixel(unsigned attr,unsigned x,unsigned y)const{if(attr&0x800)x=7-x;if(attr&0x1000)y=7-y;unsigned v=tiles[(attr&2047)*32+y*4+x/2];v=x&1?v&15:v>>4;return v?((attr>>13)&3)*16+v:0;}
    std::vector<uint32_t> render()const{std::vector<uint32_t> out(320*224,0);const auto& back=data.at("shop").at("back_map");for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){unsigned v=pixel(front[(y/8)*32+x/8],x&7,y&7);if(!v)v=pixel(back.at((y/8)*32+x/8),x&7,y&7);out[y*320+x+32]=palette[v];}return out;}
    void sprite(std::vector<uint32_t>& out,const std::vector<uint8_t>& bytes,unsigned at,int left,int top,unsigned width,unsigned height,unsigned bank,bool high=false,bool flip=false,bool flipY=false)const{
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int dx=left+int(x),dy=top+int(y);if(dx<0||dx>=256||dy<0||dy>=224)continue;unsigned sx=flip?width-1-x:x,sy=flipY?height-1-y:y,t=(sx/8)*(height/8)+sy/8,v=bytes.at(at+t*32+(sy%8)*4+(sx%8)/2);v=sx&1?v&15:v>>4;if(!v)continue;unsigned attr=front[(dy/8)*32+dx/8];if(!high&&(attr&0x8000)&&pixel(attr,unsigned(dx)&7,unsigned(dy)&7))continue;out[dy*320+dx+32]=palette[bank*16+v];}
    }
    void cursor(std::vector<uint32_t>& out,int x,int y,unsigned frame,bool blink=true)const{const auto& bytes=banks.at(data.at("shop").at("ui_tiles").at("file"));sprite(out,bytes,0,x+(blink&&(frame&15)>7?2:0),y,16,16,0,true);}
    void name(unsigned id,unsigned tile){if(id&&id<data.at("item_names").size())text(data.at("item_names").at(id),tile);}
    void item(unsigned id,unsigned quantity,unsigned tile,int x,int y,bool muted=false){name(id,tile);unsigned type=id<512?data.at("shop").at("types").at(id).get<unsigned>()&15:0;if(id&&type&&type<=12)map(data.at("shop").at("icons"),2,2,x,y,(type-1)*4,muted&&!(type>=10&&type<=11)?0x2000:0);if(quantity)number(quantity,2,x+11,y,muted&&!(type>=10&&type<=11)?1:0,true);}
};
}
InterfaceView::InterfaceView(const Content& c):content(c),definitions(ResourceBundle(c).json("original_interface.json")),characterResources(c.characterResources()){
    const ResourceBundle resources(c);
    for(const auto& group:{"menu","shop"})for(const auto& entry:definitions.at(group).items())if(entry.value().is_object()&&entry.value().contains("file")){
        std::string path=entry.value().at("file");const auto raw=resources.bytes(path);auto& bytes=banks[path];bytes.assign(raw.begin(),raw.end());if(bytes.size()!=entry.value().at("bytes").get<size_t>())throw std::runtime_error("Invalid interface asset "+path);
    }
    std::map<unsigned,Json> fontOwners;
    for(const auto& character:characterResources->characters()){
        const unsigned actor=character.at("world_actor_id");
        const auto& ui=uiForWorld(actor);
        const std::string file=ui.at("file");
        if(!characterImages.count(file))characterImages.emplace(file,SpriteBank(*characterResources,file));
        const auto& glyphs=ui.at("name_glyphs");const auto& tiles=ui.at("glyph_tiles");
        if(glyphs.size()!=2||tiles.size()!=2)throw std::runtime_error("Character name requires two cells");
        for(unsigned i=0;i<2;++i){const unsigned base=tiles.at(i);if(base>2044)throw std::runtime_error("Character name tile outside interface");
            for(unsigned tile=base;tile<base+4;++tile){auto [found,inserted]=fontOwners.emplace(tile,glyphs.at(i));
                if(!inserted&&found->second!=glyphs.at(i))throw std::runtime_error("Overlapping character name glyphs");}}
        Json name=ui.at("name_map");if(name.size()!=8)throw std::runtime_error("Invalid character name layout");
        partyNames[actor]=glyphs;
        menuNames.emplace(actor,std::move(name));
    }
}
const Json& InterfaceView::uiForWorld(unsigned actor) const {
    const auto* presentation=characterResources->forWorldActor(actor);
    if(!presentation)throw std::runtime_error("Unknown character interface actor");
    return presentation->at("ui");
}
const SpriteBank* InterfaceView::imagesForWorld(unsigned actor) const {
    const auto* presentation=characterResources->forWorldActor(actor);
    return presentation?&characterImages.at(presentation->at("ui").at("file").get<std::string>()):nullptr;
}
unsigned InterfaceView::imageSpacing(const std::array<uint8_t,8>& actors,const char* field) const {
    unsigned spacing=32;
    for(unsigned actor:actors)if(imagesForWorld(actor))spacing=std::min(spacing,uiForWorld(actor).at(field).get<unsigned>());
    return spacing;
}
std::vector<uint32_t> InterfaceView::menu(const WorldSession& w)const{
    const auto& menu=w.interactions.menuState();
    Plane v(content,definitions,banks,false);const auto& a=definitions.at("menu");const auto& s=definitions.at("shop");
    for(const auto& presentation:characterResources->presentations()){
        const auto& ui=presentation.at("ui");for(unsigned i=0;i<2;++i)v.glyph(ui.at("name_glyphs").at(i),ui.at("glyph_tiles").at(i));
    }
    struct Portrait {const SpriteBank* images;int x,y;};std::vector<Portrait> portraits;
    auto portrait=[&](unsigned id,int x,int y){if(const auto* images=imagesForWorld(id))portraits.push_back({images,x*8,y*8});};
    auto finish=[&]{auto out=v.render();for(const auto& p:portraits)characterSprite(out,*p.images,"menu",p.x,p.y);return out;};
    auto summary=[&](size_t seat,int x,int y){const auto* character=w.formalCharacter(seat);if(!character)return;const auto& c=*character;v.map(menuNames.at(w.formalSprite(seat)),4,2,x,y);v.map(a.at("status"),7,3,x,y+2);unsigned dim=!c.hp;v.small(c.level,2,x+5,y+2,dim);v.small(c.hp,3,x+5,y+3,dim);v.small(c.maxHp,3,x+9,y+3,dim);v.small(c.mp,3,x+5,y+4,dim);v.small(c.maxMp,3,x+9,y+4,dim);};
    auto root=[&]{v.frame(2,1,5,19);v.frame(2,22,9,3);v.frame(12,1,18,24);v.map(a.at("root_map"),4,18,3,2);v.number(w.gold,7,9,23);v.map(s.at("currency"),1,2,10,23);for(unsigned i=0;i<4;++i){if(!w.formalCharacter(i))break;int y=2+i*6;portrait(w.formalSprite(i),w.formalRear(i)?15:13,y);summary(i,20,y);}};
    int arrowX=8,arrowY=16+int(menu.row)*16;bool showArrow=true;
    unsigned actor=w.formalSprite(menu.actor);const OriginalCharacter* c=w.formalCharacter(menu.actor);
    if((menu.page==MenuPage::Items||menu.page==MenuPage::Tactics)&&menu.stage==MenuStage::Recipient){
        root();v.clear(2,1,10,25);v.frame(2,1,9,3);v.frame(2,5,3,3);unsigned quantity=0;
        if(menu.page==MenuPage::Items){const auto entry=w.inventory.entryAt(menu.row);v.name(entry.item,0x358);quantity=entry.quantity;}
        else if(c){unsigned id=c->tactics[menu.row];if(id&&id<75){v.text(definitions.at("tactic_names").at(id),0x358);quantity=definitions.at("tactics").at("costs").at(id);}}
        v.map(a.at("use_name"),8,2,3,2);v.number(quantity,2,4,6,0,true);auto out=finish();const auto selected=w.inventory.entryAt(menu.row);
        const auto itemEffect=w.inventory.useEffect(selected.item);const auto tacticEffect=c?w.inventory.fieldTactic(c->tactics[menu.row]):nullptr;
        const bool group=menu.page==MenuPage::Items?itemEffect&&itemEffect->allTargets:tacticEffect&&tacticEffect->allTargets;
        if(group){for(unsigned i=0;i<4&&w.formalSprite(i);++i)v.cursor(out,136,16+i*48,w.frame);}else v.cursor(out,136,16+menu.recipient*48,w.frame);return out;
    }
    if(menu.page==MenuPage::Root||menu.page==MenuPage::Formation||menu.choosingActor){root();if(menu.page==MenuPage::Formation||menu.choosingActor){arrowX=136;arrowY=16+int(menu.choosingActor?menu.actor:menu.row)*48;}}
    else if(menu.page==MenuPage::Status&&c){
        v.frame(2,1,5,3);v.frame(13,1,17,24);v.frame(2,7,9,18);v.map(a.at("root_map"),4,2,3,2,24);portrait(actor,14,2);summary(menu.actor,20,2);v.map(a.at("status_map"),12,17,14,8);v.map(a.at("status_left"),8,17,3,8);const auto gear=w.rules.equipmentStats(*c);const unsigned base[]={c->strength,c->defense,c->intelligence,c->speed};const int contributions[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(base[i],3,23,8+i*3);v.number(unsigned(std::abs(contributions[i])),3,29,8+i*3,contributions[i]<0?1:0);if(contributions[i]<0)v.map(a.at("minus"),1,2,27,17);}v.number(c->xp,9,29,20);v.number(c->remainingXp,5,29,23);v.text(definitions.at("skill_names").at(11),0x200);
        unsigned skillTile=0x210;
        const auto& skillGlyphs=definitions.at("battle").at("skill_names");
        for(auto skill:w.rules.specialSkills(*c)){
            if(skillTile>=0x260)break;
            for(unsigned i=0;i<4;++i)v.glyph(skillGlyphs.at(skill*4+i),skillTile+i*4);
            skillTile+=16;
        }
        showArrow=false;
    }else if(menu.page==MenuPage::Items){
        v.frame(1,1,5,3);v.frame(7,1,23,3);v.frame(1,5,29,3);v.frame(1,9,29,17);v.map(a.at("root_map"),4,2,2,2);v.map(a.at("actions"),18,2,10,2);v.map(a.at("description"),28,2,2,6);v.map(a.at("bag_map"),22,16,5,10);
        const auto entries=w.inventory.entries();unsigned first=menu.first;
        for(unsigned i=0;i<16&&first+i<entries.size();++i){const auto& entry=entries[first+i];v.item(entry.item,entry.quantity,0x200+i*16,3+(i&1)*14,10+(i/2)*2,true);}
        if(menu.stage==MenuStage::Overview){arrowX=64+int(menu.action)*56;arrowY=16;}else{unsigned index=menu.row;arrowX=8+int(index&1)*112;arrowY=80+int((index-first)/2)*16;unsigned id=entries.at(index).item;if(menu.stage==MenuStage::Confirm)v.text(definitions.at("prompts").at(0),0x320,14);else if(id&&id<definitions.at("item_descriptions").size())v.text(definitions.at("item_descriptions").at(id),0x320,14);}
    }else if(menu.page==MenuPage::Equipment&&c){
        v.frame(1,1,29,7);v.frame(1,9,29,3);v.frame(1,13,29,13);v.map(a.at("equipment"),20,6,4,2);v.map(a.at("attributes"),10,11,17,14);v.map(a.at("description"),28,2,2,10);for(unsigned i=0;i<6;++i){unsigned id=c->equipment[i],type=id<512?s.at("types").at(id).get<unsigned>()&15:0;v.name(id,0x358+i*16);if(id&&type&&type<=12)v.map(s.at("icons"),2,2,a.at("icon_xy").at(i*2),a.at("icon_xy").at(i*2+1),(type-1)*4);}const auto gear=w.rules.equipmentStats(*c);const int contributions[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(unsigned(std::abs(contributions[i])),3,25,14+i*3,contributions[i]<0?1:0);if(contributions[i]<0)v.map(a.at("minus"),1,2,23,23);}arrowX=a.at("cursor_xy").at(menu.field*2).get<int>()-128;arrowY=a.at("cursor_xy").at(menu.field*2+1).get<int>()-128;
        unsigned id=c->equipment[menu.field];
        if((menu.stage!=MenuStage::Overview)){
            std::vector<std::optional<InventoryEntryView>> rows;
            if(w.inventory.definitions.at("equipment_categories").at(w.inventory.equipmentActor(c->id)-1).at(menu.field)==9&&c->equipment[menu.field])rows.push_back(std::nullopt);
            for(const auto& entry:w.inventory.entries())if(w.inventory.eligible(c->id,menu.field,entry.item))rows.push_back(entry);
            v.map(a.at("candidate_map"),8,12,5,14);for(unsigned i=0;i<6&&menu.first+i<rows.size();++i)if(rows[menu.first+i])v.item(rows[menu.first+i]->item,rows[menu.first+i]->quantity,0x200+i*16,3,14+i*2);
            if(menu.row<rows.size()){const auto entry=rows[menu.row];id=entry?entry->item:0;auto preview=*c;preview.equipment[menu.field]=uint16_t(id);const auto candidate=w.rules.equipmentStats(preview);const int values[]={candidate.attack,candidate.defense,candidate.intelligence,candidate.speed},current[]={gear.attack,gear.defense,gear.intelligence,gear.speed};for(unsigned i=0;i<4;++i){v.number(unsigned(std::abs(values[i])),3,29,14+i*3,values[i]<current[i]?1:values[i]>current[i]?2:0);if(values[i]<0)v.map(a.at("minus"),1,2,27,23);}}
            arrowX=8;arrowY=112+int(menu.row-menu.first)*16;
        }
        if(id&&id<definitions.at("item_descriptions").size())v.text(definitions.at("item_descriptions").at(id),0x320,14);
    }else if(menu.page==MenuPage::Tactics&&c){
        v.frame(1,1,5,7);v.frame(7,1,23,7);v.frame(1,9,29,3);v.frame(1,13,29,13);v.map(definitions.at("tactics").at("actions"),4,6,2,2);portrait(actor,9,3);summary(menu.actor,15,3);v.map(a.at("description"),28,2,2,10);v.map(a.at("bag_map"),22,12,5,14);const auto& skills=c->tactics;unsigned first=menu.first;
        for(unsigned i=0;i<12&&i+first<skills.size();++i){unsigned id=skills[i+first],kind=id<80?definitions.at("tactics").at("types").at(id).get<unsigned>()&3:0,cost=id<76?definitions.at("tactics").at("costs").at(id).get<unsigned>():0;v.text(definitions.at("tactic_names").at(id),0x200+i*16,4,!kind&&cost<=c->mp?2:3);if(id){v.map(definitions.at("tactics").at("icons"),2,2,3+(i&1)*14,14+(i/2)*2,kind*4);v.number(cost,2,14+(i&1)*14,14+(i/2)*2,kind||cost>c->mp?1:0,true);}}
        if(menu.stage==MenuStage::Overview){arrowX=0;arrowY=16+int(menu.action)*16;}else{arrowX=8+int(menu.row&1)*112;arrowY=112+int((menu.row-first)/2)*16;if(menu.stage==MenuStage::Confirm||menu.prompt)v.text(definitions.at("prompts").at(menu.stage==MenuStage::Confirm?0:menu.prompt),0x320,14);else if(menu.row<skills.size()&&skills[menu.row]<75)v.text(definitions.at("tactic_descriptions").at(skills[menu.row]),0x320,14);}
        if(menu.action==1&&(menu.stage!=MenuStage::Overview)){v.clear(8,2,6,6);v.frame(7,1,7,7);unsigned row=0;for(unsigned i=0;i<4;++i){if(w.formalCharacter(i)&&i!=menu.actor){v.map(menuNames.at(w.formalSprite(i)),4,2,8,2+row*2);++row;}}if(menu.stage==MenuStage::Transfer){arrowX=48;arrowY=16+int(menu.recipient)*16;}}
    }else if(menu.page==MenuPage::Keys){v.frame(1,1,29,25);v.map(a.at("key_map"),28,24,2,2);for(const auto& item:w.inventory.keyItems())if(!item.empty()&&item.id<10)v.text(definitions.at("key_names").at(item.id),0x200+item.position*16);showArrow=false;}
    else if(menu.page==MenuPage::Reserve){
        root();for(auto& p:portraits)p.x-=96;auto saved=v.front;v.front={};
        for(unsigned y=0;y<26;++y)for(unsigned x=0;x<=18;++x)v.front[y*32+x]=saved[y*32+x+12];
        for(unsigned i=0;i<4;++i){
            const unsigned id=w.formalSprite(i+4);
            const auto* reserve=w.formalCharacter(i+4);if(!reserve)break;
            portrait(id,20,2+i*6);v.map(menuNames.at(id),4,2,26,2+i*6);
            v.map(a.at("status"),7,3,26,4+i*6);
            v.small(reserve->level,2,30,4+i*6);v.small(reserve->maxHp,3,30,5+i*6);v.small(reserve->maxMp,3,30,6+i*6);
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

    if(isRecordPage(menu.page))for(unsigned slot=0;slot<3;++slot){

        const auto& record=menu.recordPreviews[slot];

        const unsigned spacing=imageSpacing(w.interactions.previewSprites(record),"record_spacing");

        if(!record.valid)continue;

        for(unsigned i=0;i<8;++i){

            const unsigned actor=w.interactions.previewSprites(record)[i];

            if(const auto* images=imagesForWorld(actor))characterSprite(out,*images,"record",16+i*spacing,(7+slot*8)*8);

        }

    }

    if(menu.choosingActor)v.cursor(out,8,16+menu.rootRow*16,w.frame,false);
    if(menu.page==MenuPage::Items&&(menu.stage!=MenuStage::Overview))v.cursor(out,64+menu.action*56,16,w.frame,false);
    if(menu.page==MenuPage::Equipment&&(menu.stage!=MenuStage::Overview))v.cursor(out,a.at("cursor_xy").at(menu.field*2).get<int>()-128,a.at("cursor_xy").at(menu.field*2+1).get<int>()-128,w.frame,false);
    if(menu.page==MenuPage::Tactics&&(menu.stage!=MenuStage::Overview)&&menu.stage!=MenuStage::Recipient){v.cursor(out,0,16+menu.action*16,w.frame,false);if(menu.stage==MenuStage::Transfer)v.cursor(out,8+(menu.row&1)*112,112+((menu.row-menu.first)/2)*16,w.frame,false);}
    if(menu.page==MenuPage::Reserve&&menu.partyFrom!=255&&(w.frame&1))v.cursor(out,48,16+menu.partyFrom*48,w.frame,false);
    if(menu.page==MenuPage::Display)v.cursor(out,8,16+menu.rootRow*16,w.frame,false);
    if(menu.page==MenuPage::Records&&(menu.stage!=MenuStage::Overview))v.cursor(out,menu.action*48,8,w.frame,false);
    if(showArrow)v.cursor(out,arrowX,arrowY,w.frame);
    if(menu.page==MenuPage::Items&&menu.stage==MenuStage::List&&menu.armed!=255&&menu.armed>=menu.first&&menu.armed<menu.first+16&&(w.frame&3)>1)v.cursor(out,12+(menu.armed&1)*112,82+((menu.armed-menu.first)/2)*16,w.frame,false);
    if(menu.page==MenuPage::Tactics&&menu.stage==MenuStage::List&&menu.armed!=255&&menu.armed>=menu.first&&menu.armed<menu.first+12&&(w.frame&3)>1)v.cursor(out,12+(menu.armed&1)*112,114+((menu.armed-menu.first)/2)*16,w.frame,false);
    return out;
}
std::vector<uint32_t> InterfaceView::shop(const WorldSession& w)const{
    const auto& shop=w.interactions.shopState();
    if(shop.forge&&shop.stage!=ShopStage::Action)return crafting(w);
    Plane v(content,definitions,banks,true);const auto& a=definitions.at("shop");v.frame(1,1,15,3);v.frame(17,1,13,3);v.frame(1,5,29,3);v.frame(1,9,21,11);v.frame(23,9,7,11);v.frame(1,21,29,5);v.map(a.at("maps"),6,2,3,2);v.map(a.at("maps"),6,2,24,10,12);v.number(w.gold,7,28,2);v.map(a.at("currency"),1,2,29,2);
        auto rows=w.interactions.shopRows();unsigned first=shop.first,id=w.interactions.shopItem();if((shop.stage!=ShopStage::Action)){for(unsigned i=0;i<5&&first+i<rows.size();++i){unsigned value=shop.sell?w.inventory.entryAt(rows[first+i]).item:rows[first+i];const auto item=value?w.inventory.items().find(value):w.inventory.items().end();v.name(value,0x200+i*16);v.map(a.at("list_map"),8,2,5,10+i*2,i*16);if(item!=w.inventory.items().end()){unsigned type=item->second.type&15;if(type&&type<=12)v.map(a.at("icons"),2,2,3,10+i*2,(type-1)*4);v.number(item->second.price>>(shop.sell?1:0),5,19,10+i*2);v.map(a.at("currency"),1,2,20,10+i*2);}}v.number(id?w.inventory.quantity(id):0,5,29,12);}
    if(shop.stage==ShopStage::Quantity){v.clear(3,10,18,10);v.name(id,0x260);v.map(a.at("quantity_map"),8,2,5,10);unsigned type=id?a.at("types").at(id).get<unsigned>()&15:0;if(type&&type<=12)v.map(a.at("icons"),2,2,3,10,(type-1)*4);v.map(a.at("maps"),8,2,3,13,40+(shop.sell?24:0));v.map(a.at("maps"),4,2,3,16,56);v.number(w.interactions.shopPrice(),5,19,10);v.number(shop.quantity,2,20,13);v.number(w.interactions.shopPrice()*shop.quantity,7,19,16);v.map(a.at("currency"),1,2,20,10);v.map(a.at("currency"),1,2,20,16);}
    unsigned mask=shop.stage==ShopStage::Action||!id?0:id<=48?127:id<=352?a.at("definitions").at(id*12+11).get<unsigned>():0;
    std::array<uint8_t,8> actorIds{};
    for(unsigned i=0;i<8;++i)actorIds[i]=w.formalSprite(i);
    const unsigned spacing=imageSpacing(actorIds);
    auto highlighted=[&](size_t seat){
        const auto characterId=w.roster.snapshot().formation.at(seat);
        if(!characterId)return false;
        const unsigned profile=w.inventory.equipmentActor(characterId);
        return profile<=32 && (mask&(1u<<(profile-1)))!=0;
    };
    auto defense=[&](unsigned item){return a.at("definitions").at(item*12+2).get<unsigned>()*256+a.at("definitions").at(item*12+3).get<unsigned>();};
    if((shop.stage!=ShopStage::Action)&&id>48&&id<=352)for(unsigned i=0;i<8;++i){const auto* character=w.formalCharacter(i);if(!character||!highlighted(i))continue;const auto& gear=character->equipment;int comparison=2;if(id<=176)comparison=id==gear[0]?0:id>gear[0]?1:-1;else if(id<=336){unsigned field=id<=240?1:id<=288?2:3;unsigned old=defense(gear[field]),value=defense(id);comparison=value==old?0:value>old?1:-1;}else if(id==gear[4]||id==gear[5])comparison=0;if(comparison!=2)v.map(a.at("compare"),2,2,2+(i*spacing)/8,24,comparison>0?0:comparison==0?4:8);}
    auto out=v.render();std::vector<bool> foreground(256*224,false);
    for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){const unsigned attr=v.front[(y/8)*32+x/8];foreground[y*256+x]=(attr&0x8000)&&v.pixel(attr,x&7,y&7);}
    for(unsigned i=0;i<8;++i){
        const unsigned actor=w.formalSprite(i);
        const bool alt=highlighted(i)&&((w.frame&15)>7);
        if(const auto* images=imagesForWorld(actor))characterSprite(out,*images,alt?"shop_second":"shop_first",16+i*spacing,176-(alt?2:0),&foreground);
    }
    const auto& labels=w.combat.catalog().labels();
    panelText(content,out,labels.at("forge"),120,16,v.palette[2]);
    panelText(content,out,labels.at("cost"),176,16,v.palette[2]);
    v.cursor(out,shop.forge?72:8+(shop.sell?32:0),16,w.frame,shop.stage==ShopStage::Action);
    if(shop.stage==ShopStage::Items)v.cursor(out,8,80+(shop.row-first)*16,w.frame);
    return out;
}
std::vector<uint32_t> InterfaceView::crafting(const WorldSession& w)const {
    const auto& state=w.interactions.shopState();const auto& economy=w.combat.catalog();const auto& labels=economy.labels();
    const auto first=economy.selectableMaterials(w.inventory,&w.roster);
    const auto second=economy.selectableMaterials(w.inventory,&w.roster,state.firstMaterial);
    const auto* recipe=economy.recipeForPair(state.firstMaterial,state.secondMaterial);
    Plane plane(content,definitions,banks,true);plane.frame(1,1,14,15);plane.frame(16,1,14,15);plane.frame(1,16,29,8);plane.frame(1,24,29,4);
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        plane.number(economy.materialQuantity(first[i],w.inventory,&w.roster),3,13,5+int(i-state.first)*2,1);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        plane.number(economy.materialQuantity(second[i],w.inventory,&w.roster),3,29,5+int(i-state.secondFirst)*2,1);
    if(state.firstMaterial&&state.secondMaterial){
        plane.number(recipe?recipe->product.quantity:2,2,21,17,1);
        if(recipe){
            const auto& stats=definitions.at("shop").at("definitions");
            const unsigned base=recipe->product.item*12;
            auto stat=[&](unsigned offset){return stats.at(base+offset).get<unsigned>();};
            plane.number(stat(0)*256+stat(1),2,7,21,1);
            plane.number(stat(2)*256+stat(3),3,14,21,1);
            const int intelligence=int8_t(stat(4)),speed=int8_t(stat(5));
            plane.number(unsigned(std::abs(intelligence)),2,21,21,1);
            plane.number(unsigned(std::abs(speed)),2,29,21,1);
            if(intelligence<0)plane.map(definitions.at("menu").at("minus"),1,2,19,21);
            if(speed<0)plane.map(definitions.at("menu").at("minus"),1,2,26,21);
            if(state.stage==ShopStage::CraftConfirm)plane.number(recipe->gold,5,15,25,1);
        }
    }
    auto out=plane.render();
    auto text=[&](const Json& glyphs,int x,int y){panelText(content,out,glyphs,x,y,plane.palette[2]);};
    text(labels.at("material_one"),48,16);
    text(labels.at("material_two"),168,16);
    auto entry=[&](unsigned item,int x,int y,bool locked){
        panelText(content,out,definitions.at("item_names").at(item),x,y,locked?0xffdf70:plane.palette[2]);
    };
    for(unsigned i=state.first;i<first.size()&&i<state.first+5;++i)
        entry(first[i],48,40+int(i-state.first)*16,state.firstMaterial==first[i]);
    for(unsigned i=state.secondFirst;i<second.size()&&i<state.secondFirst+5;++i)
        entry(second[i],168,40+int(i-state.secondFirst)*16,state.secondMaterial==second[i]);
    if(state.stage==ShopStage::Items)plane.cursor(out,0,40+int(state.row-state.first)*16,w.frame);
    if(state.stage==ShopStage::CraftSecond)plane.cursor(out,120,40+int(state.secondRow-state.secondFirst)*16,w.frame);
    if(state.firstMaterial&&state.secondMaterial){
        const unsigned product=recipe?recipe->product.item:12;
        text(labels.at("result"),48,136);
        text(definitions.at("item_names").at(product),104,136);
        text(panelNumber("x"),176,136);
        const auto& description=definitions.at("item_descriptions").at(product);
        text(description,48,152);
        if(recipe){
            text(labels.at("attack"),48,168);
            text(labels.at("defense"),96,168);
            text(labels.at("intelligence"),160,168);
            text(labels.at("speed"),216,168);
        }
    }
    if(state.stage==ShopStage::CraftNotice)text(labels.at(state.notice),48,200);
    else if(state.stage==ShopStage::CraftConfirm){text(labels.at("execute"),64,200);text(labels.at("cancel"),184,200);plane.cursor(out,state.operation?136:16,200,w.frame);}
    else text(labels.at("craft_hint"),48,200);
    return out;
}
void InterfaceView::treasure(const WorldSession& w,std::vector<uint32_t>& out,const std::vector<uint8_t>& frame,const std::vector<uint8_t>& cursor)const{
    const auto& treasure=w.interactions.treasureState();
    Plane v(content,definitions,banks,false);std::copy(frame.begin(),frame.end(),v.tiles.begin()+0x500*32);for(unsigned i=0;i<64;++i)v.palette[i]=color(w.livePalette[i]);const auto& a=definitions.at("treasure");
    auto panel=[&](const Json& words,unsigned width,unsigned height,unsigned left,unsigned top){for(unsigned y=0;y<height*8;++y)for(unsigned x=0;x<width*8;++x){unsigned attr=words.at((y/8)*width+x/8),tile=attr&2047,p=tile>=0x5a0&&tile<0x5c0?((attr>>13)&3)*16+9:v.pixel(attr,x&7,y&7);if(p)out[(top+y)*320+left+x]=v.palette[p];}};
    auto text=[&](const Json& glyphs,unsigned left,unsigned top,unsigned limit){for(unsigned i=0;i<std::min(unsigned(glyphs.size()),limit);++i){v.glyph(glyphs.at(i),0x100,15);for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned p=v.pixel(0x100+(y/8)*2+x/8,x&7,y&7);out[(top+y)*320+left+i*16+x]=v.palette[32+(p?p:9)];}}};
    panel(a.at("popup"),14,4,104,32);const auto& reward=treasure.reward;Json glyphs;
    if(reward.kind==RewardKind::Cash)glyphs=definitions.at("skill_names").at(reward.id);
    else{
        const auto& names=definitions.at(reward.kind==RewardKind::Item?"item_names":reward.kind==RewardKind::Tactic?"tactic_names":"key_names");
        for(auto glyph:names.at(reward.id))glyphs.push_back(glyph);
    }
    text(glyphs,112,40,6);
    if((treasure.stage==TreasureStage::Recipient)){panel(a.at("selection"),6,10,136,64);for(unsigned i=0;i<4;++i){unsigned id=w.interactions.treasureSprite(i);if(partyNames.count(id))text(partyNames.at(id),144,72+i*16,2);}for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned tile=(x/8)*2+y/8,p=cursor.at(tile*32+(y%8)*4+(x%8)/2);p=x&1?p&15:p>>4;if(p)out[(72+treasure.recipient*16+y)*320+128+((w.frame&15)>7?4:0)+x]=v.palette[32+p];}}
}

std::vector<uint32_t> InterfaceView::battle(const OriginalBattle& runtime,const BattleMenuState& menu,const OriginalInventory& inventory,bool withCursors)const{
    auto out=runtime.render();Plane v(content,definitions,banks,false);const auto& a=definitions.at("battle");const auto& state=runtime.state;
    std::copy_n(runtime.view.tileAtlas().begin(),v.tiles.size(),v.tiles.begin());
    for(unsigned i=0;i<64;++i)v.palette[i]=color(runtime.view.colors()[i]);
    auto font=[&](unsigned id,unsigned tile,unsigned ink){v.glyph(id,tile,ink,11);};
    const auto& ui=runtime.menuPresentation;
    auto ready=runtime.readyAllies();
    bool commands=ui.managed?(ui.panel==OriginalBattlePanel::Command||(ui.busy()&&(ui.from==OriginalBattlePanel::Command||ui.to==OriginalBattlePanel::Command))):!ready.empty()&&(menu.stage==BattleMenuStage::Command||(menu.stage==BattleMenuStage::Target&&menu.command==0));
    bool listing=ui.managed?(ui.panel==OriginalBattlePanel::List||(ui.busy()&&(ui.from==OriginalBattlePanel::List||ui.to==OriginalBattlePanel::List))):!ready.empty()&&menu.stage>=BattleMenuStage::List&&menu.command!=0;
    Json enemy=a.at("enemy_window"),command=a.at("command_window"),right=a.at("party_window"),compact=a.at("compact_window");
    for(unsigned i=0;i<state.clock.allyCount;++i){const auto& c=state.party[i];const auto& unit=state.units[i];
        for(unsigned j=0;j<2;++j){unsigned tile=a.at("party_tiles").at(i*2+j),ink=!ready.empty()&&menu.actor==i?2:9;const auto* presentation=characterResources->forCharacter(c.id);
            if(!presentation)throw std::runtime_error("Missing battle character resource");
            v.glyph(presentation->at("ui").at("name_glyphs").at(j),tile,ink,presentation->at("ui").at("battle_name_background"));}

        unsigned d=28+i*44;right[d]=0x21d;right[d+1]=0x21e;right[d+5]=0x21a;right[d+6]=0x21c;right[d+10]=0x21b;right[d+11]=0x21c;compact[14+i*18]=0x21a;compact[23+i*18]=0x21b;
        auto number=[&](unsigned value,unsigned threshold,const Json& offsets,unsigned at,bool level){unsigned base=!value?0x205:value<=threshold?0x210:0x206;int dest=int16_t(offsets.at(at).get<unsigned>())/2,simple=int16_t(offsets.at(at+1).get<unsigned>())/2;unsigned digits[3]={base+value/100%10,base+value/10%10,base+value%10};for(unsigned j=level?1:0;j<3;++j){right.at(dest+j-(level?1:0))=digits[j];if(!level)compact.at(simple+j)=digits[j];}};
        number(unit.hp,c.maxHp*30/100,a.at("number_offsets"),i*2,false);number(unit.mp,c.maxMp*30/100,a.at("number_offsets"),8+i*2,false);number(c.level,0,a.at("level_offsets"),i*2,true);
        for(unsigned style=0;style<2;++style){unsigned value=style?c.recoveryMeter:state.clock.meters[i];Json bar=a.at(value>=33?(style?"charge_full":"meter_full"):"meter_empty");if(value&&value<33){for(unsigned j=0;j<value/8;++j)bar[1+j]=style?0x231:0x227;if(value&7)bar[1+value/8]=(style?0x229:0x21f)+(value&7);}int dest=int16_t(a.at("meter_offsets").at(i*2+style).get<unsigned>())/2;for(unsigned j=0;j<6;++j)right.at(dest+j)=bar[j];}
    }
    if(commands){bool tactics=false,items=false;const auto& c=state.party[menu.actor];for(auto id:c.tactics)if(id&&c.mp>=runtime.rules.data.at("skills").at(id).at("battle_mp_cost").get<unsigned>())tactics=true;for(const auto& entry:inventory.entries())if(!entry.empty()&&entry.item<inventory.definitions.at("battle_items").size()&&inventory.definitions.at("battle_items").at(entry.item).at("operation")!="unavailable")items=true;for(unsigned i=0;i<6;++i){bool enabled=i==1?c.recoveryMeter>=33:i==2?(tactics&&!(state.units[menu.actor].flags&16)):i==3?items:i==5?runtime.rules.data.at("smoke_escape_allowed").at(state.kind).get<unsigned>()!=0:true;for(unsigned j=0;j<2;++j)font(a.at("command_fonts").at(i*5+j*2),a.at("command_fonts").at(i*5+j*2+1),enabled?2:7);}}
    {unsigned packed=0;for(unsigned i=4;i<4u+state.clock.enemyCount;++i){unsigned id=state.units[i].enemyId;if(!id||!state.units[i].active||(state.units[i].flags&64))continue;bool previous=false;for(unsigned j=4;j<i;++j)if(state.units[j].enemyId==id&&state.units[j].active&&!(state.units[j].flags&64))previous=true;if(previous)continue;unsigned length=0,count=0;for(unsigned j=4;j<4u+state.clock.enemyCount;++j)if(state.units[j].enemyId==id&&state.units[j].active&&state.units[j].hp&&!(state.units[j].flags&64))++count;
            for(unsigned j=0;j<3;++j){unsigned glyph=a.at("enemy_names").at(id*3+j);if(!glyph)break;font(glyph,a.at("enemy_tiles").at(packed*3+j),2);++length;}if(count>1)enemy.at(packed*18+25-(3-length)*2)=0x206+count;++packed;}}
    v.map(enemy,9,9,0,18);v.map(a.at("divider"),1,9,9,18);v.map(right,22,9,10,18);
    const auto enemyPlane=v.front;v.map(command,9,9,0,18);const auto commandPlane=v.front;
    auto listPlain=commandPlane,listPlane=commandPlane;
    unsigned selected=0,first=0;
    if(listing){std::vector<unsigned> ids=menu.listIds,costs=menu.listValues;auto display=ui.managed?ui.displayedList:menu.list;const auto& c=state.party[menu.actor];
        if(ui.managed)display.cursor=menu.list.cursor;
        if(ids.empty()){if(menu.command==4){for(const auto& entry:inventory.entries())if(!entry.empty()&&entry.item<inventory.definitions.at("battle_items").size()&&inventory.definitions.at("battle_items").at(entry.item).at("operation")!="unavailable"){ids.push_back(entry.item);costs.push_back(entry.quantity);}}
            else if(menu.command==5){ids=runtime.rules.specialSkills(c);costs.resize(ids.size());}else for(auto id:c.tactics)if(id&&c.mp>=runtime.rules.data.at("skills").at(id).at("battle_mp_cost").get<unsigned>()){ids.push_back(id);costs.push_back(runtime.rules.data.at("skills").at(id).at("battle_mp_cost"));}
            display.begin(menu.command==4?menu.itemIndex:menu.skillIndex,unsigned(ids.size()));}
        selected=display.cursor;first=0;
        v.map(compact,9,9,0,18);v.map(a.at("list_window"),22,9,10,18);listPlain=v.front;
        if(!ui.managed||ui.listTextReady){
            Json textMap=a.at("list_map");
            if(ui.managed&&ui.ring)for(auto& entry:textMap){unsigned attr=entry.get<unsigned>(),tile=attr&2047;
                if(tile>=0x184&&tile<0x1e4){unsigned relative=tile-0x184;tile=0x184+((relative/16+ui.ring*2)%6)*16+relative%16;}
                else if(tile>=0x1e4&&tile<0x1fc){unsigned relative=tile-0x1e4;tile=0x1e4+((relative/4+ui.ring*2)%6)*4+relative%4;}
                entry=(attr&~2047u)|tile;
            }
            v.map(textMap,21,8,11,19);
        }
        listPlane=v.front;
        std::fill(v.tiles.begin()+0x184*32,v.tiles.begin()+0x1fc*32,0xbb);const auto& digits=a.at("list_digits").get_ref<const std::string&>();
        for(unsigned logical=0;logical<6;++logical){unsigned row=ui.managed?(logical+ui.ring*2)%6:logical;int entry=display.rows[logical];if(entry<0||unsigned(entry)>=ids.size())continue;unsigned id=ids[unsigned(entry)];const auto& names=a.at(menu.command==4?"item_names":"skill_names");for(unsigned j=0;j<4;++j)font(names.at(id*4+j),0x184+row*16+j*4,2);unsigned value=costs[unsigned(entry)];if(value)for(unsigned j=0;j<2;++j){unsigned digit=j?value%10:value/10;for(unsigned k=0;k<64;++k)v.tiles[(0x1e4+row*4+j*2)*32+k]=uint8_t(std::stoul(digits.substr(digit*128+k*2,2),nullptr,16));}}
    }
    if(ui.managed){
        auto panel=[&](OriginalBattlePanel kind,bool plain)->const std::array<uint16_t,1024>&{return kind==OriginalBattlePanel::Enemy?enemyPlane:kind==OriginalBattlePanel::Command?commandPlane:plain?listPlain:listPlane;};
        if(ui.stage==OriginalBattleMenuPresentation::Stage::Window){v.front=panel(ui.from,true);ui.window.compose(v.front,panel(ui.from,true),panel(ui.to,true));}
        else v.front=panel(ui.panel,false);
    }else v.front=listing?listPlane:commands?commandPlane:enemyPlane;
    for(unsigned y=144;y<216;++y)for(unsigned x=0;x<256;++x){unsigned p=v.pixel(v.front[(y/8)*32+x/8],x&7,y&7);out[y*320+x+32]=v.palette[p];}
    if(!withCursors)return out;
    auto cursor=[&](unsigned tile,int x,int y,bool flip=false){v.sprite(out,runtime.view.tileAtlas(),tile*32,x,y,16,16,0,true,flip);};
    // Target selection retains a static copy of the command/list cursor
    // (10402A/1042BC/1046B8), while the active cursor has its own clock.
    bool commandCursor=commands,listCursor=listing;
    if(ui.managed){
        commandCursor=(!ui.busy()&&ui.panel==OriginalBattlePanel::Command&&menu.stage!=BattleMenuStage::Ready)||
            (ui.busy()&&ui.to==OriginalBattlePanel::List&&!ui.completing())||
            (ui.completing()&&ui.to==OriginalBattlePanel::Command&&ui.from!=OriginalBattlePanel::List)||
            ui.stage==OriginalBattleMenuPresentation::Stage::CommandInitialize;
        listCursor=(!ui.busy()&&ui.panel==OriginalBattlePanel::List&&menu.stage>=BattleMenuStage::List)||(ui.completing()&&ui.to==OriginalBattlePanel::List);
    }
    const bool pendingTarget=ui.managed&&menu.stage==BattleMenuStage::Target&&!runtime.targetMenuInitialized;
    if(commandCursor){constexpr unsigned grid[6]={0,2,4,5,3,1};unsigned index=grid[menu.command%6];const bool animate=menu.stage==BattleMenuStage::Command||pendingTarget||(ui.busy()&&ui.to==OriginalBattlePanel::List);cursor(0x7c8,a.at("command_xy").at(index*2).get<int>()-128,a.at("command_xy").at(index*2+1).get<int>()-128-(animate&&runtime.menuCursor.alternate?2:0));}
    if(listCursor)cursor(0x7c4,76+int((selected-first)&1)*88-((menu.stage==BattleMenuStage::List||pendingTarget)&&runtime.menuCursor.alternate?2:0),152+int((selected-first)/2)*24);
    if(!ready.empty()&&(!ui.managed||!ui.busy())&&menu.stage==BattleMenuStage::Target&&(!ui.managed||runtime.targetMenuInitialized)){unsigned slot=menu.target;if(slot<8){auto position=runtime.view.targetCursorPosition(state,slot);const bool alternate=state.units[slot].ally?runtime.menuCursor.alternate:runtime.enemyCursor.alternate;cursor(0x7c4,position[0]-128-(alternate?2:0),position[1]-128,!state.units[slot].ally);}}
    if(ui.managed){
        if(ui.arrows.down)v.sprite(out,runtime.view.tileAtlas(),(0x7c0+(ui.arrows.downAlternate?2:0))*32,232,213,16,8,0,true);
        if(ui.arrows.up)v.sprite(out,runtime.view.tileAtlas(),(0x7c0+(ui.arrows.upAlternate?2:0))*32,232,145,16,8,0,true,false,true);
        if(ui.readyMarker.visible&&ui.readyMarker.actor<state.clock.allyCount){unsigned slot=ui.readyMarker.actor;v.sprite(out,runtime.view.tileAtlas(),(0x7cc+(ui.readyMarker.alternate?2:0))*32,int(state.x[slot])-120,int(state.y[slot])-135,16,8,0,true);}
    }
    return out;
}
}
