#include "tt/render/world_view.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace tt {
namespace {
unsigned word(const std::vector<uint8_t>& data,size_t at){return unsigned(data.at(at))*256+data.at(at+1);}
std::string hex(unsigned id){std::ostringstream out;out<<std::uppercase<<std::hex<<std::setw(2)<<std::setfill('0')<<id;return out.str();}
uint32_t rgb(unsigned c){auto expand=[](unsigned v){return (v<<5)|(v<<2)|(v>>1);};return expand((c>>1)&7)<<16|expand((c>>5)&7)<<8|expand((c>>9)&7);}
}
WorldView::WorldView(const Content& content):resources(content.characterResources()),npcLayouts(resources->json("npcs/layouts.json")){
    if(npcLayouts->at("schema")!=2 || !npcLayouts->at("profiles").is_object() || npcLayouts->at("profiles").empty()
       || !npcLayouts->at("profiles").contains(npcLayouts->at("default").get<std::string>()))throw std::runtime_error("Invalid NPC layouts");
    for(const auto& profile:npcLayouts->at("profiles").items()){
        const auto& poses=profile.value();
        if(poses.size()!=17)throw std::runtime_error("Invalid NPC layout poses");
        for(const auto& row:poses){
            row.at("x").get<int>();row.at("y").get<int>();
            if(!row.at("flip_x").is_boolean()||!row.at("flip_y").is_boolean()||!row.at("priority").is_boolean()
               ||row.at("palette").get<unsigned>()>3)throw std::runtime_error("Invalid NPC layout geometry");
        }
    }
}
std::array<uint16_t,64> WorldView::palette(const Scene& scene){
    if(scene.palette.size()!=128)throw std::runtime_error("Invalid world palette");
    std::array<uint16_t,64> result{};
    for(size_t i=0;i<64;++i)result[i]=uint16_t(word(scene.palette,i*2));
    return result;
}
std::vector<uint32_t> WorldView::render(const Scene& source,const SceneActors& actors,const WorldViewOptions& options){
    auto pixels=renderBackground(source,options);drawActors(pixels,source,actors,options);return pixels;
}
std::vector<uint32_t> WorldView::renderBackground(const Scene& source,const WorldViewOptions& options){
    if(!options.wave.empty() && options.wave.size()!=224)throw std::runtime_error("World wave requires 224 rows");
    Scene scene=source;
    for(size_t i=0;i<64;++i){scene.palette.at(i*2)=uint8_t(options.palette[i]>>8);scene.palette.at(i*2+1)=uint8_t(options.palette[i]);}
    auto pixels=scene.render(options.cameraX,options.cameraY,320,224);
    if(!options.wave.empty())for(int y=0;y<224;++y){
        auto row=scene.render(options.cameraX-options.wave[size_t(y)],options.cameraY+y,320,1);
        std::copy(row.begin(),row.end(),pixels.begin()+y*320);
    }
    return pixels;
}
void WorldView::drawActors(std::vector<uint32_t>& pixels,const Scene& scene,const SceneActors& actors,const WorldViewOptions& options,
                           std::vector<int>* actorDepth){
    if(pixels.size()!=320*224 || (!options.wave.empty() && options.wave.size()!=224))throw std::runtime_error("Invalid world composition surface");
    if(actorDepth && actorDepth->size()!=320*224)throw std::runtime_error("Invalid actor depth buffer");
    auto priority=[&](int x,int y){
        int wx=x+options.cameraX,wy=y+options.cameraY;
        if(!options.wave.empty())wx-=options.wave[size_t(y)];
        if(wx<0 || wy<0 || wx>=scene.width*32 || wy>=scene.height*32)return false;
        const unsigned block=scene.layout.at(size_t(wy/32)*scene.width+wx/32),part=(wy%32/8)*4+wx%32/8;
        const unsigned attr=word(scene.blocks,block*32+part*2);
        if(!(attr&0x8000))return false;
        unsigned px=wx&7,py=wy&7;
        if(attr&0x800)px=7-px;
        if(attr&0x1000)py=7-py;
        const unsigned value=scene.tiles.at(((attr&2047)-512)*32+py*4+px/2);
        return ((px&1)?value&15:value>>4)!=0;
    };
    // Earlier declarations win sprite overlap.
    const auto& declared=actors.snapshot().actors;
    for(auto it=declared.rbegin();it!=declared.rend();++it){
        const auto& actor=*it;
        if(actor.visibility==SceneActorVisibility::Hidden
           || (actor.visibility==SceneActorVisibility::Blink && !(options.frame&1)))continue;
        const Json* presentation=actor.reference.kind==SceneActorKind::Character?resources->forCharacter(actor.reference.id):nullptr;
        if(actor.reference.kind==SceneActorKind::Character && !presentation)throw std::runtime_error("Missing world character presentation: "+actor.name);
        const auto pose=actor.position.pose;
        const auto file=presentation?presentation->at("world").at("file").get<std::string>():"npcs/"+hex(actor.reference.id)+"/world.json";
        auto found=characterImages.find(file);
        if(found==characterImages.end())found=characterImages.emplace(file,SpriteBank(*resources,file)).first;
        const auto& images=found->second;
        const auto profile=actor.layout.empty()?npcLayouts->at("default").get<std::string>():actor.layout;
        const Json* layout=presentation?nullptr:&npcLayouts->at("profiles").at(profile).at(pose);
        std::vector<uint32_t> colors;
        const unsigned paletteStart=layout?layout->at("palette").get<unsigned>()*16:0;
        const unsigned paletteCount=layout?16:64;
        for(unsigned index=0;index<paletteCount;++index)colors.push_back(rgb(options.palette.at(paletteStart+index)));
        for(const auto& part:images.frame(std::to_string(pose)).at("parts")){
            const int left=int(actor.position.x)-options.cameraX+part.at("x").get<int>()+(layout?layout->at("x").get<int>():0);
            const int top=int(actor.position.y)-options.cameraY+part.at("y").get<int>()+(layout?layout->at("y").get<int>():0);
            const auto width=part.at("width").get<unsigned>(),height=part.at("height").get<unsigned>();
            const bool front=layout?layout->at("priority").get<bool>():part.at("priority").get<bool>();
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                const int px=left+int(x),py=top+int(y);
                const unsigned sx=layout&&layout->at("flip_x").get<bool>()?width-1-x:x;
                const unsigned sy=layout&&layout->at("flip_y").get<bool>()?height-1-y:y;
                const auto alpha=images.rgba(part,sx,sy)>>24;
                if(px<0||py<0||px>=320||py>=224||!alpha||(priority(px,py)&&!front))continue;
                auto& target=pixels[size_t(py)*320+px];
                target=SpriteBank::blend(target,images.color(part,sx,sy,colors,presentation?options.characterPaletteShift:0),alpha);
                if(actorDepth)(*actorDepth)[size_t(py)*320+px]=actor.position.y;
            }
        }
    }
}
}
