// Per-session Windows taskbar style controller. The diagnostic site is fixed
// to the current user's Windows shell. There is no general target/path option.
#include "lumi_shell_session.h"
#include "lumi_desktop.h"
#include "../src/taskbar_check.h"
#include <xamlom.h>
#include <cstdio>
#include <string>
using namespace lumi::shell;
static bool safe(){
    HIGHCONTRASTW hc{sizeof(hc)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&!(hc.dwFlags&HCF_HIGHCONTRASTON);
}
static DWORD styleOptions(){
    return lstrcmpA(taskbar_check::Flag(L"SystemUsesLightTheme"),"false")==0?1:3;
}
static LRESULT CALLBACK ownerProc(HWND h,UINT message,WPARAM w,LPARAM l){
    if(message==WM_SETTINGCHANGE&&get(h,options))put(h,options,styleOptions());
    return DefWindowProcW(h,message,w,l);
}
static HRESULT connect(){
    HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    DWORD taskPid=0,shellPid=0;
    GetWindowThreadProcessId(bar,&taskPid);
    GetWindowThreadProcessId(GetShellWindow(),&shellPid);
    if(!taskPid||taskPid!=shellPid||!FindWindowExW(bar,nullptr,L"Windows.UI.Composition.DesktopWindowContentBridge",nullptr))return E_NOTIMPL;
    wchar_t file[MAX_PATH]{};
    auto len=GetModuleFileNameW(nullptr,file,MAX_PATH);
    if(!len||len>=MAX_PATH)return E_FAIL;
    std::wstring dll(file);
    dll.resize(dll.find_last_of(L'\\')+1);dll+=L"LumiBar.Taskbar.dll";
    if(GetFileAttributesW(dll.c_str())==INVALID_FILE_ATTRIBUTES)return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    HMODULE xaml=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!xaml)return HRESULT_FROM_WIN32(GetLastError());
    auto init=reinterpret_cast<decltype(&InitializeXamlDiagnosticsEx)>(GetProcAddress(xaml,"InitializeXamlDiagnosticsEx"));
    if(!init)return E_NOTIMPL;
    HRESULT hr=E_FAIL;
    for(int i=1;i<=64;++i){
        auto endpoint=L"VisualDiagConnection"+std::to_wstring(i);
        hr=init(endpoint.c_str(),taskPid,L"",dll.c_str(),serviceId,nullptr);
        if(hr!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND))break;
    }
    return hr;
}
// Only log state changes. No process list, device identifiers or screen content.
static void record(const char* state,HWND h,DWORD code){
    wchar_t dir[MAX_PATH]{};
    auto len=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    if(!len||len>=MAX_PATH)return;
    std::wstring file=std::wstring(dir)+L"\\LumiBar\\taskbar.log";
    WIN32_FILE_ATTRIBUTE_DATA info{};
    bool rotate=GetFileAttributesExW(file.c_str(),GetFileExInfoStandard,&info)&&
                (info.nFileSizeHigh||info.nFileSizeLow>256*1024);
    auto f=_wfopen(file.c_str(),rotate?L"wb":L"ab");
    if(!f)return;
    SYSTEMTIME t{};GetLocalTime(&t);
    fprintf(f,"%04d-%02d-%02d %02d:%02d:%02d.%03d %s code=%08lx fills=%lu white=%lu refresh=%lu fault=%08lx restored=%lu\n",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,state,code,get(h,back),get(h,white),
        get(h,L"LumiBar.Refresh"),get(h,fault),get(h,L"LumiBar.Restored"));
    fclose(f);
}
static DWORD windowPid(HWND w){
    DWORD pid=0;if(w)GetWindowThreadProcessId(w,&pid);return pid;
}
int main(int argc,char** argv){
    bool resident=argc==3&&std::string(argv[1])=="--resident";
    if(argc!=1&&!resident)return 3;
    HWND parent=FindWindowW(L"LumiBarWnd",nullptr);
    DWORD pid=resident?strtoul(argv[2],nullptr,10):0;
    ControllerLease lease{parent,pid};
    if(resident&&(!pid||parentPid(parent)!=pid))return 3;
    if(!unlocked())return 9;
    if(!safe()||std::string(taskbar_check::TranslucentTB())!="false"||FindWindowW(ownerClass,nullptr))return 2;
    HWND bar=FindWindowW(L"Shell_TrayWnd",nullptr);
    auto shell=windowPid(bar);
    if(!shell)return 8;
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=ownerProc;wc.lpszClassName=ownerClass;
    if(!RegisterClassW(&wc))return 3;
    HWND h=CreateWindowW(ownerClass,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h)return 4;
    put(h,options,styleOptions());put(h,heartbeat,awakeMs());
    auto hr=connect();
    record("connect",h,hr);
    int result=FAILED(hr)?5:0;
    bool ready=false;
    ULONGLONG began=GetTickCount64(),nextCheck=0,missing=0;
    while(!result&&IsWindow(h)){
        auto now=GetTickCount64();
        const auto previous=lease.pid;
        if(resident&&!lease.wanted(h,now,ready))break;
        if(previous!=lease.pid)record("handoff-complete",h,0);
        if(!resident&&now-began>=10000)break;
        if(!IsWindow(bar)||windowPid(bar)!=shell||FindWindowW(L"Shell_TrayWnd",nullptr)!=bar){result=8;break;}
        if(now>=nextCheck){
            if(!safe()||std::string(taskbar_check::TranslucentTB())!="false"){result=2;break;}
            put(h,options,styleOptions());
            nextCheck=now+(ready?15000:5000);
        }
        put(h,heartbeat,awakeMs());
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
        if(get(h,active)&&get(h,back)&&(!(get(h,options)&2)||get(h,white))){
            if(!ready)record("active",h,get(h,L"LumiBar.Advise"));
            ready=true;missing=0;
        }else{
            if(!missing)missing=now;
            if(now-missing>6000){result=5;break;}
        }
        Sleep(ready && !lease.deadline ? 1000 : 250);
    }
    put(h,options,0);
    for(int i=0;i<40&&get(h,active);++i)Sleep(100);
    if(!result&&(!ready||get(h,active)||get(h,fault)))result=5;
    record("stop",h,result);
    DestroyWindow(h);
    return result;
}
