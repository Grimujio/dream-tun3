#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <stdexcept>

// WM_TIMER is clamped to >=10 ms and is a low-priority message. A 60 Hz
// accumulator driven by it still presents alternating short/long intervals.
// Wake the message loop at 1 ms; FramePacer alone decides simulation ticks.
class Win32FrameTimer {
    HANDLE timer=nullptr;
    bool resolution=false;
public:
    Win32FrameTimer(){
        resolution=timeBeginPeriod(1)==TIMERR_NOERROR;
        timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
        if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
        LARGE_INTEGER due{};due.QuadPart=-10000;
        if(!timer||!SetWaitableTimer(timer,&due,1,nullptr,nullptr,FALSE)){
            if(timer)CloseHandle(timer);
            if(resolution)timeEndPeriod(1);
            throw std::runtime_error("Cannot start the game frame timer");
        }
    }
    ~Win32FrameTimer(){CancelWaitableTimer(timer);CloseHandle(timer);if(resolution)timeEndPeriod(1);}
    Win32FrameTimer(const Win32FrameTimer&)=delete;
    Win32FrameTimer& operator=(const Win32FrameTimer&)=delete;
    HANDLE handle()const{return timer;}
};
