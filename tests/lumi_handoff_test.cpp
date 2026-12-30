// Two hidden, disposable main windows and one isolated controller.
// No live shell window, registry key, user data or real taskbar event is used.
#define LUMIBAR_ISLAND_TEST
#include "../native/lumi_shell_session.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace lumi::shell;

static HWND window(LPCWSTR cls){
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=DefWindowProcW;
    wc.lpszClassName=cls;
    assert(RegisterClassW(&wc));
    HWND h=CreateWindowW(cls,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
    assert(h);
    return h;
}
static PROCESS_INFORMATION launch(const wchar_t* arg){
    wchar_t exe[MAX_PATH]{};
    assert(GetModuleFileNameW(nullptr,exe,MAX_PATH));
    std::wstring line=std::wstring(L"\"")+exe+L"\" "+arg;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION p{};
    assert(CreateProcessW(exe,line.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                          nullptr,nullptr,&si,&p));
    CloseHandle(p.hThread);
    return p;
}
static void finish(PROCESS_INFORMATION p){
    DWORD code=1;
    assert(WaitForSingleObject(p.hProcess,5000)==WAIT_OBJECT_0);
    assert(GetExitCodeProcess(p.hProcess,&code)&&!code);
    CloseHandle(p.hProcess);
}
int main(int argc,char** argv){
    if(argc==2){
        HWND parent=window(parentClass);
        HWND owner=FindWindowW(ownerClass,nullptr);
        assert(owner);
        if(std::string(argv[1])=="old")put(parent,keep,1);
        else{
            HANDLE h=adopt(parent,owner);
            assert(h);
            DWORD expected=0;
            GetWindowThreadProcessId(owner,&expected);
            assert(GetProcessId(h)==expected);
            assert(WaitForSingleObject(h,0)==WAIT_TIMEOUT);
            CloseHandle(h);
        }
        for(int i=0;i<500&&!get(parent,L"Test.Exit");++i)Sleep(10);
        const bool ok=get(parent,L"Test.Exit")!=0;
        DestroyWindow(parent);
        return ok?0:2;
    }
    assert(!FindWindowW(ownerClass,nullptr)&&!FindWindowW(parentClass,nullptr));
    HWND owner=window(ownerClass);
    put(owner,options,3);put(owner,active,1);put(owner,back,2);put(owner,white,9);
    auto waitParent=[&](DWORD pid){
        for(int i=0;i<500;++i){
            put(owner,heartbeat,awakeMs());
            HWND w=FindWindowW(parentClass,nullptr);
            if(parentPid(w)==pid)return w;
            Sleep(10);
        }
        return HWND{};
    };
    auto old=launch(L"old");
    HWND first=waitParent(old.dwProcessId);
    assert(first);
    ControllerLease lease{first,old.dwProcessId};
    HANDLE event=CreateEventW(nullptr,TRUE,TRUE,switchEvent);
    assert(event&&switching());
    put(first,L"Test.Exit",1);finish(old);
    assert(lease.wanted(owner,GetTickCount64(),true)&&get(owner,waiting));
    auto next=launch(L"next");
    HWND second=waitParent(next.dwProcessId);
    assert(second&&lease.wanted(owner,GetTickCount64(),true));
    ResetEvent(event);CloseHandle(event);
    assert(lease.pid==next.dwProcessId&&!get(owner,waiting));
    assert(lease.wanted(owner,GetTickCount64(),true));
    put(second,L"Test.Exit",1);finish(next);
    assert(!lease.wanted(owner,GetTickCount64(),true));
    DestroyWindow(owner);
    puts("Cross-process handoff: old exit, new PID adoption, normal release OK");
}
