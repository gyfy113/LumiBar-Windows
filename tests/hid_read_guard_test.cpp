// Real Win32 handles with simulated HID reports. No hardware access.
#include "../src/hid_read_guard.h"
#include <cassert>
#include <cstdio>
#include <thread>
using namespace hid_guard;
static std::atomic<unsigned> calls{0};
static BOOLEAN NTAPI sample(HANDLE h,PVOID buf,ULONG len){
    ++calls;
    assert(len==2&&static_cast<BYTE*>(buf)[0]==7);
    if(WaitForSingleObject(h,4000)!=WAIT_OBJECT_0)return FALSE;
    static_cast<BYTE*>(buf)[1]=83;
    return TRUE;
}
static BOOLEAN NTAPI pipeRead(HANDLE h,PVOID buf,ULONG len){
    DWORD count=0;
    return ReadFile(h,buf,len,&count,nullptr)!=FALSE;
}
static void drain(Monitor& m,unsigned count){
    for(int i=0;i<200&&late.load()<count;++i){
        m.blocked(L"unrelated");
        Sleep(5);
    }
    assert(late.load()==count);
}
int main(){
    HANDLE stop=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE slow=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE fast=CreateEventW(nullptr,TRUE,TRUE,nullptr);
    assert(stop&&slow&&fast);
    std::vector<BYTE> bytes={7,0};
    {
        Monitor monitor(stop,100,500);
        Scope scope(monitor);
        const auto start=GetTickCount64();
        assert(!hid_guard::read(L"bad",slow,bytes,sample));
        assert(GetTickCount64()-start<1000&&timeouts==1&&bytes[1]==0);
        for(int i=0;i<100;++i)assert(!hid_guard::read(L"bad",slow,bytes,sample));
        assert(skipped==100&&calls==1);
        assert(hid_guard::read(L"good",fast,bytes,sample)&&bytes[1]==83);
        bytes[1]=17;
        SetEvent(slow);
        drain(monitor,1);
        assert(bytes[1]==17&&blocked(L"bad"));
        Sleep(510);
        assert(!blocked(L"bad")&&hid_guard::read(L"bad",fast,bytes,sample));
        assert(bytes[1]==83);
    }
    assert(!current);
    {
        Monitor monitor(stop,80,0);
        Scope scope(monitor);
        ResetEvent(slow);
        for(unsigned i=0;i<maxOutstanding;++i)
            assert(!hid_guard::read(std::to_wstring(i),slow,bytes,sample));
        const auto before=calls.load();
        assert(!hid_guard::read(L"extra",fast,bytes,sample)&&calls==before);
        assert(blocked(L"0")); // even after cooldown the earlier request is still blocked
        SetEvent(slow);
        drain(monitor,1+maxOutstanding);
        assert(hid_guard::read(L"extra",fast,bytes,sample));
    }
    {
        Monitor monitor(stop,150,0);
        Scope scope(monitor);
        HANDLE r=nullptr,w=nullptr;
        assert(CreatePipe(&r,&w,nullptr,0));
        assert(!hid_guard::read(L"pipe",r,bytes,pipeRead));
        CloseHandle(r);
        // Keep the writer open: only synchronous I/O cancellation can finish this read.
        drain(monitor,2+maxOutstanding);
        CloseHandle(w);
    }
    {
        Monitor monitor(stop,3000,0);
        Scope scope(monitor);
        ResetEvent(slow);
        std::thread signal([&]{Sleep(100);SetEvent(stop);});
        const auto began=GetTickCount64();
        assert(!hid_guard::read(L"exit",slow,bytes,sample));
        assert(GetTickCount64()-began<1000&&timeouts==2+maxOutstanding);
        signal.join();
        SetEvent(slow);ResetEvent(stop);
        drain(monitor,3+maxOutstanding);
    }
    {
        Monitor monitor(stop);
        Scope scope(monitor);
        DWORD first=0,last=0;
        assert(GetProcessHandleCount(GetCurrentProcess(),&first));
        auto began=GetTickCount64();
        for(int i=0;i<250;++i)assert(hid_guard::read(L"healthy",fast,bytes,sample));
        assert(GetProcessHandleCount(GetCurrentProcess(),&last));
        assert(last<=first+1);
        printf("250 reads: %llu ms, handles %lu -> %lu\n",GetTickCount64()-began,first,last);
    }
    CloseHandle(stop);CloseHandle(slow);CloseHandle(fast);
    puts("HID read guard: timeout, isolation, late result, cooldown, cap, pipe cancellation, stop OK");
}
