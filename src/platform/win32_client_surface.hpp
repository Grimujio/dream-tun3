#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

// Compose the entire client area off screen. Only the final BitBlt touches the
// window DC, so repainting never exposes an intermediate black game viewport.
class Win32ClientSurface {
    HDC memory=nullptr;
    HBITMAP bitmap=nullptr;
    HGDIOBJ previous=nullptr;
    int width=0,height=0;
public:
    Win32ClientSurface()=default;
    Win32ClientSurface(const Win32ClientSurface&)=delete;
    Win32ClientSurface& operator=(const Win32ClientSurface&)=delete;
    ~Win32ClientSurface(){reset();}
    void reset(){
        if(memory){SelectObject(memory,previous);DeleteObject(bitmap);DeleteDC(memory);}
        memory=nullptr;bitmap=nullptr;previous=nullptr;width=height=0;
    }
    void present(HDC destination,int clientWidth,int clientHeight,HDC canvas,
                 int canvasWidth,int canvasHeight,const std::vector<uint32_t>* nativePixels){
        if(clientWidth<=0||clientHeight<=0)return;
        if(!memory||width!=clientWidth||height!=clientHeight){
            HDC nextMemory=CreateCompatibleDC(destination);
            HBITMAP nextBitmap=CreateCompatibleBitmap(destination,clientWidth,clientHeight);
            if(!nextMemory||!nextBitmap){
                if(nextBitmap)DeleteObject(nextBitmap);
                if(nextMemory)DeleteDC(nextMemory);
                throw std::runtime_error("Cannot allocate window back buffer");
            }
            HGDIOBJ nextPrevious=SelectObject(nextMemory,nextBitmap);
            if(!nextPrevious||nextPrevious==HGDI_ERROR){
                DeleteObject(nextBitmap);DeleteDC(nextMemory);
                throw std::runtime_error("Cannot select window back buffer");
            }
            reset();memory=nextMemory;bitmap=nextBitmap;previous=nextPrevious;
            width=clientWidth;height=clientHeight;
        }
        RECT bounds{0,0,width,height};
        FillRect(memory,&bounds,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetStretchBltMode(memory,COLORONCOLOR);
        if(nativePixels&&!nativePixels->empty()){
            if(nativePixels->size()!=320*224)throw std::runtime_error("Invalid native frame dimensions");
            int scale=std::max(1,std::min(width/320,height/224));
            BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=320;info.bmiHeader.biHeight=-224;
            info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            if(StretchDIBits(memory,(width-320*scale)/2,(height-224*scale)/2,
                320*scale,224*scale,0,0,320,224,nativePixels->data(),&info,DIB_RGB_COLORS,SRCCOPY)==GDI_ERROR)
                throw std::runtime_error("Cannot compose native frame");
        }else{
            int scale=std::max(1,std::min(width/canvasWidth,height/canvasHeight));
            if(!StretchBlt(memory,(width-canvasWidth*scale)/2,(height-canvasHeight*scale)/2,
                canvasWidth*scale,canvasHeight*scale,canvas,0,0,canvasWidth,canvasHeight,SRCCOPY))
                throw std::runtime_error("Cannot compose development frame");
        }
        if(!BitBlt(destination,0,0,width,height,memory,0,0,SRCCOPY))
            throw std::runtime_error("Cannot present completed frame");
    }
};
