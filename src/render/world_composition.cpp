#include "tt/world/session.hpp"
#include <algorithm>
#include <limits>
namespace tt {
namespace {
int be16(const std::vector<uint8_t>& b,size_t at){return b.at(at)*256+b.at(at+1);}
int signedWord(unsigned value){return value<32768?int(value):int(value)-65536;}
uint32_t rgb(unsigned c){auto expand=[](unsigned v){return(v<<5)|(v<<2)|(v>>1);};return expand((c>>1)&7)<<16|expand((c>>5)&7)<<8|expand((c>>9)&7);}
}
std::vector<uint32_t> WorldSession::render(){
    if(viewingWorldMap())return worldMapPixels;
    if(flow==Flow::Defeat)return std::vector<uint32_t>(320*224,0);
    if(flow==Flow::Credits||flow==Flow::Ending)return credits.render();
    if(flow==Flow::Narration)return narration.render(content);
    if(interactions.current().kind==WorldInteractionKind::Menu)return interfaceView.menu(menuPresentation());
    if(interactions.current().kind==WorldInteractionKind::Shop)return interfaceView.shop(shopPresentation());
    if(battling())return interfaceView.battle(combat.runtime(),battleInput.state());
    WorldViewOptions options;options.cameraX=camera.x();options.cameraY=camera.y();options.frame=frame;
    options.characterPaletteShift=characterPaletteShift;options.palette=livePalette;
    const auto waveLines=fieldWave.displacements(field.definitions.at("field_sine_quarter"));
    if(fieldWave.active())for(unsigned y=0;y<224;++y)options.wave.push_back(waveLines[y]);
    auto pixels=view.renderBackground(scene,options);
    if(flash.visible()){std::fill(pixels.begin(),pixels.end(),0xffffff);return pixels;}
    uint32_t colors[64];for(size_t i=0;i<64;++i)colors[i]=rgb(livePalette[i]);
    auto put=[&](int x,int y,unsigned bank,unsigned color){if(x>=0&&y>=0&&x<320&&y<224)pixels[size_t(y)*320+x]=colors[(bank&3)*16+(color&15)];};
    auto priority=[&](int x,int y){int wx=x+camera.x(),wy=y+camera.y();if(fieldWave.active()&&y>=0&&y<224)wx-=waveLines[size_t(y)];if(wx<0||wy<0||wx>=scene.width*32||wy>=scene.height*32)return false;unsigned block=scene.layout.at(size_t(wy/32)*scene.width+wx/32),part=(wy%32/8)*4+wx%32/8;unsigned attr=unsigned(be16(scene.blocks,block*32+part*2));if(!(attr&0x8000))return false;unsigned tile=(attr&2047)-512,px=wx&7,py=wy&7;if(attr&0x800)px=7-px;if(attr&0x1000)py=7-py;unsigned value=scene.tiles.at(tile*32+py*4+px/2);return ((px&1)?value&15:value>>4)!=0;};
    if(overlay){const auto& overlayArt=overlay->art();const int rows=int(overlay->rows());for(int y=0;y<rows*8;++y)for(int x=0;x<32;++x){int px=overlay->x()-camera.x()+x,py=overlay->y()-camera.y()+y;if(px<0||py<0||px>=320||py>=224)continue;unsigned attr=unsigned(be16(overlayArt,224+((y/8)*4+x/8)*2)),tile=attr&2047;if(tile<0x500||tile>=0x507)continue;unsigned sx=x&7,sy=y&7;if(attr&0x800)sx=7-sx;if(attr&0x1000)sy=7-sy;unsigned value=overlayArt.at((tile-0x500)*32+sy*4+sx/2);value=sx&1?value&15:value>>4;if(value&&(!priority(px,py)||(attr&0x8000)))put(px,py,(attr>>13)&3,value);}}
    const auto fixed=decorations.commands(mapId,camera.x(),camera.y(),visibleSceneObjects);
    auto drawScenery=[&](const std::array<int,3>& command){
        const auto& parts=decorations.definitions.at("frames").at(std::to_string(command[2]));
        for(auto part=parts.rbegin();part!=parts.rend();++part){
            unsigned attr=part->at("attribute"),width=part->at("width"),height=part->at("height");
            int left=command[0]-128+part->at("x").get<int>(),top=command[1]-128+part->at("y").get<int>();
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
                int px=left+int(x),py=top+int(y);if(px<0||py<0||px>=320||py>=224)continue;
                unsigned sx=attr&0x800?width-1-x:x,sy=attr&0x1000?height-1-y:y,tile=(attr&2047)+(sx/8)*(height/8)+sy/8;
                unsigned value=decorations.pixel(mapId,tile,sx,sy);if(value&&(!priority(px,py)||(attr&0x8000)))put(px,py,(attr>>13)&3,value);
            }
        }
    };
    for(auto command=fixed.rbegin();command!=fixed.rend();++command)drawScenery(*command);
    const auto screen=decorations.screenCommands(uint16_t(frame),screenOverlay);
    for(auto command=screen.rbegin();command!=screen.rend();++command)drawScenery(*command);
    const auto sequence=sceneSequence.commands();
    for(auto command=sequence.rbegin();command!=sequence.rend();++command)drawScenery(*command);
    const auto treasures=inventory.worldTreasures(mapId);
    const bool hasTreasures=std::any_of(treasures.begin(),treasures.end(),[](const auto& t){return t.hasPosition;});
    auto drawTreasures=[&](const std::vector<int>* actorDepth){
        // The ROM's field treasure sprites 0x32/0x33 use 32x32 tiles from VRAM
        // 0x7c0/0x7d0, palette 2, with their top edge four pixels above the cell.
        for(const auto& treasure:treasures){
            if(!treasure.hasPosition)continue;
            const unsigned frame=treasure.collected?1:0;
            const int left=int(treasure.x)-camera.x(),top=int(treasure.y)-camera.y()-4;
            if(left>=320||top>=224||left+32<=0||top+32<=0)continue;
            for(int x=0;x<32;++x)for(int y=0;y<32;++y){
                const int px=left+x,py=top+y;
                if(px<0||py<0||px>=320||py>=224)continue;
                if(actorDepth){
                    const int depth=(*actorDepth)[size_t(py)*320+px];
                    if(depth==std::numeric_limits<int>::min()||int(treasure.y)<=depth)continue;
                }
                const unsigned tile=frame*16+(x/8)*4+y/8;
                const unsigned packed=fieldContainerArt.at(tile*32+(y%8)*4+(x%8)/2);
                const unsigned color=(x&1)?packed&15:packed>>4;
                if(color&&!priority(px,py))put(px,py,2,color);
            }
        }
    };
    if(hasTreasures)drawTreasures(nullptr);
    std::vector<int> actorDepth;
    if(hasTreasures)actorDepth.assign(320*224,std::numeric_limits<int>::min());
    view.drawActors(pixels,scene,actorsForPresentation(),options,hasTreasures?&actorDepth:nullptr);
    const auto fieldCommands=field.drawCommands(uint16_t(camera.x()),uint16_t(camera.y()));
    for(auto it=fieldCommands.rbegin();it!=fieldCommands.rend();++it){
        int identity=(*it)[2];if(identity<0x75||identity>0x98)throw std::runtime_error("Field sprite identity outside imported templates");
        const auto& spec=field.definitions.at("templates").at(identity-0x75);unsigned attr=spec.at("attribute"),width=spec.at("width"),height=spec.at("height");int left=(*it)[0]-128+spec.at("x").get<int>(),top=(*it)[1]-128+spec.at("y").get<int>();
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int px=left+int(x),py=top+int(y);if(px<0||py<0||px>=320||py>=224)continue;unsigned sx=(attr&0x800)?width-1-x:x,sy=(attr&0x1000)?height-1-y:y,tile=(attr&2047)+(sx/8)*(height/8)+sy/8;unsigned value=field.tiles.at(tile*32+(sy%8)*4+(sx%8)/2);value=sx&1?value&15:value>>4;if(value&&(!priority(px,py)||(attr&0x8000)))put(px,py,(attr>>13)&3,value);}
    }
    if(hasTreasures)drawTreasures(&actorDepth);
    const auto reactionCommands=reaction.commands();
    for(auto it=reactionCommands.rbegin();it!=reactionCommands.rend();++it){unsigned attr,width,height;int ox,oy;if((*it)[2]<7){size_t at=1156+size_t((*it)[2])*10;attr=unsigned(be16(reactionArt,at+6));width=(((reactionArt.at(at+4)>>2)&3)+1)*8;height=((reactionArt.at(at+4)&3)+1)*8;ox=signedWord(be16(reactionArt,at+8));oy=signedWord(be16(reactionArt,at+2));}else{const auto& spec=events.at("reaction_prefix_templates").at((*it)[2]-7);attr=spec.at("attribute");width=spec.at("width");height=spec.at("height");ox=spec.at("x");oy=spec.at("y");}int left=(*it)[0]+ox,top=(*it)[1]+oy;for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){int px=left+int(x),py=top+int(y);if(px<0||py<0||px>=320||py>=224)continue;unsigned sx=(attr&0x800)?width-1-x:x,sy=(attr&0x1000)?height-1-y:y,tile=(attr&2047)+(sx/8)*(height/8)+sy/8;if(tile<0x500||tile>=0x524)continue;unsigned value=reactionArt.at(4+(tile-0x500)*32+(sy%8)*4+(sx%8)/2);value=sx&1?value&15:value>>4;if(value&&(!priority(px,py)||(attr&0x8000)))put(px,py,(attr>>13)&3,value);}}
    const auto fallingCommands=falling.commands();
    for(auto command=fallingCommands.rbegin();command!=fallingCommands.rend();++command)drawScenery(*command);
    if(talking()){int top=(dialogue.placement&1)?1:19,height=7;if(dialogue.opening){int stage=(dialogue.opening-1)/2;if(stage>3)stage=3;top+=3-stage;height=1+stage*2;}if(dialogue.closing&&!dialogue.waiting){int stage=dialogue.closeFrame/2;if(stage>2)stage=2;top+=stage+1;height=5-stage*2;}
        for(int y=0;y<=height;++y)for(int x=0;x<=33;++x){bool edge=x==0||x==33;unsigned tile=(y==0||y==height)?(edge?0:1):(edge?2:3);for(unsigned py=0;py<8;++py)for(unsigned px=0;px<8;++px){unsigned sx=x==33?7-px:px,sy=y==height?7-py:py,value=frameArt.at(tile*32+sy*4+sx/2);value=sx&1?value&15:value>>4;if(value)put((x+3)*8+int(px),(top+y)*8+int(py),2,value);}}
        if(!dialogue.opening&&!(dialogue.closing&&!dialogue.waiting))for(size_t i=0;i<48;++i){int glyph=dialogue.glyphs[i];if(glyph<0)continue;const auto& rows=content.dialogueGlyphRows(unsigned(glyph));int row=(int(i/16)+3-dialogue.origin)%3;
            for(int y=0;y<16;++y){unsigned bits=unsigned(std::stoul(rows.at(y).get<std::string>(),nullptr,16));for(int x=0;x<16;++x)put(32+int(i%16)*16+x,(top+1)*8+row*16+y,2,(bits&(1u<<(15-x)))?dialogue.ink[i]:9);}
        }
        if(dialogue.choice){int cx=(frame&15)>7?36:32,cy=176+selector*16;if(dialogue.placement&1)cy-=144;for(unsigned y=0;y<16;++y)for(unsigned x=0;x<16;++x){unsigned tile=(x/8)*2+y/8,value=choiceArt.at(tile*32+(y%8)*4+(x%8)/2);value=x&1?value&15:value>>4;if(value)put(cx+int(x),cy+int(y),2,value);}}
    }
    if(interactions.current().kind==WorldInteractionKind::Treasure || interactions.current().kind==WorldInteractionKind::TacticRecipient)
        interfaceView.treasure(treasurePresentation(),pixels,frameArt,choiceArt);
    return pixels;
}
}
