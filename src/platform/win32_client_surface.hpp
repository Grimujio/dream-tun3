#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <stdexcept>
#include <vector>

inline bool clientToGame(int& x,int& y,int width,int height){
    if(x<0||y<0||x>=width||y>=height)return false;
    x=int(int64_t(x)*320/width);
    y=int(int64_t(y)*224/height);
    return true;
}

// Compose the entire game area off screen. Only the final BitBlt touches the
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
                 int canvasWidth,int canvasHeight,const std::vector<uint32_t>* nativePixels,int sourceWidth=320){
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
        SetStretchBltMode(memory,COLORONCOLOR);
        if(nativePixels&&!nativePixels->empty()){
            if(nativePixels->size()!=320*224)throw std::runtime_error("Invalid native frame dimensions");
            BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=320;info.bmiHeader.biHeight=-224;
            info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            const int sourceLeft=(320-sourceWidth)/2;
            if(static_cast<unsigned long>(StretchDIBits(memory,0,0,width,height,sourceLeft,0,sourceWidth,224,nativePixels->data(),&info,DIB_RGB_COLORS,SRCCOPY))==GDI_ERROR)
                throw std::runtime_error("Cannot compose native frame");
        }else{
            if(!StretchBlt(memory,0,0,width,height,canvas,0,0,canvasWidth,canvasHeight,SRCCOPY))
                throw std::runtime_error("Cannot compose development frame");
        }
        if(!BitBlt(destination,0,0,width,height,memory,0,0,SRCCOPY))
            throw std::runtime_error("Cannot present completed frame");
    }
};
