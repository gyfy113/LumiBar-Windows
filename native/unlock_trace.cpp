// Bounded, user-session-only trace. Never acquire pixels outside the primary taskbar.
#include "lumi_desktop.h"
#include "lumi_shell_session.h"
#include <wtsapi32.h>
#include <gdiplus.h>
#include <mmsystem.h>
#include <vector>
#include <string>
#include <cstdio>
#include <algorithm>
using namespace lumi::shell;
static HWND window;
static bool locked,started;
static std::wstring dir;
static ULONGLONG start,unlockTime;
static unsigned attempts,remaining=1;
static std::wstring root;
static bool prepare(){
    dir=root+L"\\trace-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(remaining);
    return CreateDirectoryW(dir.c_str(),nullptr)!=0;
}
struct Frame {
    DWORD elapsedUs, duration, fills, foreground, refresh, error;
    int w,h;
    std::vector<DWORD> pixels;
};
static std::vector<Frame> frameset;
static size_t bytes;
static void logEvent(const char* event){
    SYSTEMTIME t; GetLocalTime(&t);
    if(auto f=_wfopen((dir+L"\\events.txt").c_str(),L"a")){
        fprintf(f,"%04d-%02d-%02d %02d:%02d:%02d.%03d %s tick=%llu frames=%zu attempts=%u\n",
            t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,event,GetTickCount64(),frameset.size(),attempts);
        fclose(f);
    }
}
static bool bounds(RECT& r){
    HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    DWORD a=0,b=0;
    GetWindowThreadProcessId(bar,&a);
    GetWindowThreadProcessId(GetShellWindow(),&b);
    if(!a||a!=b||!IsWindowVisible(bar)||!GetWindowRect(bar,&r))return false;
    int w=GetSystemMetrics(SM_CXSCREEN),h=GetSystemMetrics(SM_CYSCREEN);
    return r.left==0&&r.right==w&&r.bottom==h&&r.top>=0&&h-r.top>=16&&h-r.top<=256&&w<=16384;
}
static double now(){
    LARGE_INTEGER q,f; QueryPerformanceCounter(&q);QueryPerformanceFrequency(&f);
    return q.QuadPart*1000.0/f.QuadPart;
}
static double origin;
static void sample(){
    ++attempts;
    RECT r;
    if(!unlocked()||!bounds(r))return;
    int w=r.right-r.left,h=r.bottom-r.top;
    size_t n=size_t(w)*h;
    if(bytes+n*4>160*1024*1024)return;
    HDC dc=GetDC(nullptr);
    if(!dc)return;
    HDC mem=CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    void* p=nullptr;
    HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&p,nullptr,0);
    HGDIOBJ old=mem&&bmp?SelectObject(mem,bmp):nullptr;
    auto t=now();
    if(old&&BitBlt(mem,0,0,w,h,dc,0,r.top,SRCCOPY|CAPTUREBLT)&&GdiFlush()){
        auto end=now();
        RECT after;
        if(unlocked()&&bounds(after)&&EqualRect(&after,&r)){
            HWND owner=FindWindowW(ownerClass,nullptr);
            auto pixels=static_cast<DWORD*>(p);
            frameset.push_back({DWORD((t-origin)*1000),DWORD((end-t)*1000),
                get(owner,back),get(owner,white),get(owner,L"LumiBar.Refresh"),get(owner,fault),
                w,h,std::vector<DWORD>(pixels,pixels+n)});
            bytes+=n*4;
        }
    }
    if(old)SelectObject(mem,old);
    if(bmp)DeleteObject(bmp);
    if(mem)DeleteDC(mem);
    ReleaseDC(nullptr,dc);
}
static bool save(){
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)return false;
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    FILE* f=_wfopen((dir+L"\\frames.csv").c_str(),L"wb");
    bool ok=f&&!frameset.empty();
    if(f){
        fprintf(f,"elapsed_us,capture_us,png,width,height,mean_luma,changed_pixels,left,top,right,bottom,fills,white,refresh,error\n");
        Frame* prev=nullptr;
        unsigned index=0;
        for(auto& x:frameset){
            int l=x.w,t=x.h,r=-1,b=-1,count=0;
            long long sum=0;
            bool same=prev&&prev->w==x.w&&prev->h==x.h;
            for(int i=0;i<x.w*x.h;i++){
                DWORD v=x.pixels[i]&0xffffff;
                sum+=77*(v>>16)+150*((v>>8)&255)+29*(v&255);
                if(same&&v==(prev->pixels[i]&0xffffff))continue;
                count++;
                l=(std::min)(l,i%x.w);r=(std::max)(r,i%x.w);
                t=(std::min)(t,i/x.w);b=(std::max)(b,i/x.w);
            }
            if(count){
                auto path=dir+L"\\"+std::to_wstring(++index)+L".png";
                Gdiplus::Bitmap image(x.w,x.h,x.w*4,PixelFormat32bppRGB,(BYTE*)x.pixels.data());
                if(image.Save(path.c_str(),&png,nullptr)!=Gdiplus::Ok)ok=false;
            }else l=t=-1;
            fprintf(f,"%lu,%lu,%u.png,%d,%d,%.3f,%d,%d,%d,%d,%d,%lu,%lu,%lu,%08lx\n",x.elapsedUs,x.duration,index,x.w,x.h,
                double(sum)/(256*x.w*x.h),count,l,t,r,b,x.fills,x.foreground,x.refresh,x.error);
            prev=&x;
        }
        if(fclose(f))ok=false;
    }
    Gdiplus::GdiplusShutdown(token);
    return ok;
}
static void finish(){
    KillTimer(window,1);
    if(started)timeEndPeriod(1);
    logEvent("sampling-ended");
    bool ok=save();
    logEvent(ok?"complete":"incomplete");
    started=false;unlockTime=0;frameset.clear();bytes=0;attempts=0;
    if(!--remaining){PostQuitMessage(ok?0:3);return;}
    if(!prepare()){PostQuitMessage(6);return;}
    logEvent("armed-next");
}
static void beginTrace(){
    if(started)return;
    started=true;
    start=GetTickCount64();
    origin=now();
    timeBeginPeriod(1);
    sample();
    logEvent("capture-start");
    if(!SetTimer(window,1,10,nullptr))finish();
}
static void CALLBACK desktop(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD){
    if(locked&&!started&&unlocked())beginTrace();
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_WTSSESSION_CHANGE){
        if(w==WTS_SESSION_LOCK){
            locked=true;logEvent("lock");
            if(unlockTime)finish();
        }else if(w==WTS_SESSION_UNLOCK){
            locked=false;unlockTime=GetTickCount64();
            beginTrace();logEvent("unlock");
        }
        return 0;
    }
    if(m==WM_TIMER&&w==1&&started){
        auto tick=GetTickCount64();
        if(!unlockTime&&tick-start>2500){
            KillTimer(h,1);timeEndPeriod(1);started=false;frameset.clear();bytes=0;attempts=0;
            logEvent("discarded-no-unlock");return 0;
        }
        sample();
        if(unlockTime&&(tick-unlockTime>=1500||bytes>=155*1024*1024))finish();
        return 0;
    }
    if(m==WM_TIMER&&w==2){logEvent("expired");PostQuitMessage(0);return 0;}
    if(m==WM_CLOSE){logEvent("cancelled");PostQuitMessage(0);return 0;}
    return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t path[MAX_PATH]{};
    DWORD len=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!len||len>=MAX_PATH)return 1;
    dir=std::wstring(path);dir.resize(dir.find_last_of(L'\\'));
    if(!lstrcmpW(args,L"--test")){
        dir+=L"\\test-"+std::to_wstring(GetTickCount64());
        if(!CreateDirectoryW(dir.c_str(),nullptr))return 6;
        frameset.push_back({0,0,2,9,0,0,64,32,std::vector<DWORD>(64*32,0xabcdef)});
        frameset.push_back(frameset.front());
        frameset.push_back(frameset.front());frameset.back().pixels[66]=0;
        return save()?0:3;
    }
    const auto cls=L"LumiBar.UnlockTrace.Once";
    if(!lstrcmpW(args,L"--stop"))return PostMessageW(FindWindowW(cls,nullptr),WM_CLOSE,0,0)?0:1;
    if(!lstrcmpW(args,L"--three"))remaining=3;
    else if(*args)return 2;
    if(FindWindowW(cls,nullptr))return 2;
    root=dir;
    if(!prepare())return 6;
    WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=cls;
    if(!RegisterClassW(&wc))return 3;
    window=CreateWindowW(cls,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);
    if(!window||!WTSRegisterSessionNotification(window,NOTIFY_FOR_THIS_SESSION))return 4;
    auto hook=SetWinEventHook(EVENT_SYSTEM_DESKTOPSWITCH,EVENT_SYSTEM_DESKTOPSWITCH,nullptr,desktop,0,0,WINEVENT_OUTOFCONTEXT);
    if(!SetTimer(window,2,86400000,nullptr))return 5;
    RECT r;
    logEvent(bounds(r)?"bar-verified":"waiting-for-bottom-bar");
    logEvent(hook?"armed":"armed-WTS-only");
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);
    if(hook)UnhookWinEvent(hook);
    WTSUnRegisterSessionNotification(window);
    return int(msg.wParam);
}
