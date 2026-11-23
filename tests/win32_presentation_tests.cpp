#include "../src/platform/win32_client_surface.hpp"
#include <iostream>
#include <memory>
#include "tt/world/session.hpp"

namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Dib {
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HGDIOBJ previous=nullptr;
    uint32_t* pixels=nullptr;
    Dib(int width,int height){
        dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
        require(dc&&bitmap,"Cannot allocate test DIB");previous=SelectObject(dc,bitmap);
    }
    ~Dib(){SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);}
};
}

int main(int argc,char** argv){try{
    require(argc==2,"usage: presentation_tests content");
    Dib target(1400,1000),canvas(1280,860);
    std::vector<uint32_t> native(320*224);
    for(int y=0;y<224;++y)for(int x=0;x<320;++x)native[y*320+x]=0x010000u|unsigned(y<<8)|unsigned(x%255+1);
    Win32ClientSurface surface;
    unsigned pixelChecks=0;
    const int sizes[][2]={{320,224},{640,448},{1280,896}};
    for(const auto& size:sizes){
        int width=size[0],height=size[1],scale=std::max(1,std::min(width/320,height/224));
        int left=(width-320*scale)/2,top=(height-224*scale)/2;
        surface.present(target.dc,width,height,canvas.dc,1280,860,&native);GdiFlush();
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            uint32_t expected=0;
            if(x>=left&&x<left+320*scale&&y>=top&&y<top+224*scale)
                expected=native[(y-top)/scale*320+(x-left)/scale];
            require((target.pixels[y*1400+x]&0xffffff)==expected,"Native pixels, centering or black borders changed");++pixelChecks;
        }
    }
    // The whole client area is drawn at independent horizontal and vertical scales.
    const int stretched[][2]={{1280,860},{1305,881},{641,800},{200,100}};
    const std::vector<uint32_t> solid(320*224,0x010203);
    for(const auto& [width,height]:stretched){
        surface.present(target.dc,width,height,canvas.dc,1280,860,&solid);GdiFlush();
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            require((target.pixels[y*1400+x]&0xffffff)==0x010203u,"Frame did not fill the client area");
            ++pixelChecks;
        }
        int x=width/2,y=height/2;
        require(clientToGame(x,y,width,height)&&x>=159&&x<=160&&y>=111&&y<=112,"Center click mapped incorrectly");
        x=0;y=0;
        require(clientToGame(x,y,width,height)&&x==0&&y==0,"Top left click mapped incorrectly");
        x=width;y=0;
        require(!clientToGame(x,y,width,height),"Click outside the client area was accepted");
    }
    // A centered menu plane fills the same client area without its source padding.
    surface.present(target.dc,512,448,canvas.dc,1280,860,&native,256);GdiFlush();
    for(int y=0;y<448;++y)for(int x=0;x<512;++x){
        require((target.pixels[y*1400+x]&0xffffff)==native[(y/2)*320+x/2+32],"Menu plane did not fill the client area");
        ++pixelChecks;
    }
    // A clipped repaint must only replace the invalid region, with the same
    // completed frame as a full repaint, including its letterbox pixels.
    GdiFlush();std::fill(target.pixels,target.pixels+1400*1000,0xabcdef);
    IntersectClipRect(target.dc,20,30,140,150);
    surface.present(target.dc,640,448,canvas.dc,1280,860,&native);GdiFlush();
    for(int y=0;y<448;++y)for(int x=0;x<640;++x){
        uint32_t expected=x>=20&&x<140&&y>=30&&y<150?native[y/2*320+x/2]:0xabcdef;
        require((target.pixels[y*1400+x]&0xffffff)==expected,"Partial repaint corrupted another region");++pixelChecks;
    }
    SelectClipRgn(target.dc,nullptr);
    std::fill(canvas.pixels,canvas.pixels+1280*860,0x2468ac);
    surface.present(target.dc,1300,880,canvas.dc,1280,860,nullptr);GdiFlush();
    require((target.pixels[10*1400+10]&0xffffff)==0x2468ac&&(target.pixels[0]&0xffffff)==0x2468ac,"Development canvas did not fill the client area");
    // Reallocation and repeated presents must not leak GDI objects.
    DWORD handles=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for(unsigned i=0;i<200;++i)surface.present(target.dc,640+int(i%2),448,canvas.dc,1280,860,&native);
    GdiFlush();require(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==handles,"Back buffer resize leaked GDI objects");
    surface.present(target.dc,0,0,canvas.dc,1280,860,&native);
    tt::Content content(tt::fs::u8path(argv[1]));tt::WorldSession world(content);world.newGame();unsigned frames=0;
    auto verify=[&]{
        const auto before=world.observe();const auto pixels=world.render();
        for(unsigned i=0;i<5;++i)require(world.render()==pixels&&world.observe()==before,"Repaint changed game state");
        surface.present(target.dc,640,448,canvas.dc,1280,860,&pixels);GdiFlush();
        for(unsigned y=0;y<448;++y)for(unsigned x=0;x<640;++x){require((target.pixels[y*1400+x]&0xffffff)==pixels[(y/2)*320+x/2],"Game frame lost pixels at presentation");++pixelChecks;}
        ++frames;
    };
    for(unsigned i=0;i<2400;++i){world.step(i%17==0?tt::InputAction::Confirm:tt::InputActions{});if(i%40==0)verify();}
    require(world.freeToMove(),"Opening never reached field control");world.step(tt::InputActions{});world.step(tt::InputAction::Menu);verify();world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);world.step(tt::InputActions{});world.step(tt::InputAction::Confirm);verify();
    std::cout<<pixelChecks<<" GDI pixel checks, "<<frames<<" game frames; clipped repaint, full-window scaling and GDI resource reuse passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
