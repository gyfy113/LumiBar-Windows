#pragma once
#include <windows.h>
namespace lumi::shell {
constexpr CLSID serviceId={0x75cfa1f9,0x561b,0x4c97,{0xb2,0xa8,0x16,0x42,0x4f,0x13,0x42,0xf9}};
#ifdef LUMIBAR_ISLAND_TEST
constexpr wchar_t ownerClass[]=L"LumiBar.IsolatedTest.Window.v1";
#else
constexpr wchar_t ownerClass[]=L"LumiBar.NativeTaskbar.Session.v1";
#endif
constexpr wchar_t options[]=L"LumiBar.Options";
constexpr wchar_t heartbeat[]=L"LumiBar.Heartbeat";
constexpr wchar_t active[]=L"LumiBar.Active";
constexpr wchar_t back[]=L"LumiBar.Fills";
constexpr wchar_t white[]=L"LumiBar.Foreground";
constexpr wchar_t fault[]=L"LumiBar.Error";
constexpr wchar_t frames[]=L"LumiBar.Frames";
constexpr wchar_t targets[]=L"LumiBar.Targets";
inline void put(HWND h,LPCWSTR k,DWORD v){if(h)SetPropW(h,k,reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(v)));}
inline DWORD get(HWND h,LPCWSTR k){return DWORD(reinterpret_cast<UINT_PTR>(GetPropW(h,k)));}
// A sleeping PC must not be mistaken for a dead taskbar controller.
inline DWORD awakeMs(){
    ULONGLONG ticks=0;
    return QueryUnbiasedInterruptTime(&ticks)?DWORD(ticks/10000):GetTickCount();
}
inline bool enabled(HWND h){
    if(!h||!IsWindow(h)||!get(h,options))return false;
    const DWORD seen=get(h,heartbeat);
    return DWORD(awakeMs()-seen)<5000;
}

// A compatible version switch keeps the XAML connection on its original
// controller. Only the version manager signals this short-lived event.
#ifdef LUMIBAR_ISLAND_TEST
constexpr wchar_t switchEvent[]=L"Local\\LumiBar.Test.Switch.v1";
constexpr wchar_t parentClass[]=L"LumiBar.Test.Parent.v1";
#else
constexpr wchar_t switchEvent[]=L"Local\\LumiBar.Switch.v1";
constexpr wchar_t parentClass[]=L"LumiBarWnd";
#endif
constexpr wchar_t waiting[]=L"LumiBar.WaitingForUpgrade";
constexpr wchar_t keep[]=L"LumiBar.KeepStyle";
inline bool switching(){
    HANDLE e=OpenEventW(SYNCHRONIZE,FALSE,switchEvent);
    if(!e)return false;
    bool on=WaitForSingleObject(e,0)==WAIT_OBJECT_0;
    CloseHandle(e);
    return on;
}
inline DWORD parentPid(HWND w){
    DWORD pid=0;
    if(w&&get(w,keep))GetWindowThreadProcessId(w,&pid);
    return pid;
}
struct ControllerLease {
    HWND parent;
    DWORD pid;
    ULONGLONG deadline=0;
    bool wanted(HWND owner,ULONGLONG now,bool ready){
        if(!deadline&&pid&&parentPid(parent)==pid)return true;
        if(!ready||!switching())return false;
        if(!deadline){
            deadline=now+30000;
            put(owner,waiting,1);
        }
        if(now>=deadline)return false;
        HWND next=FindWindowW(parentClass,nullptr);
        DWORD nextPid=parentPid(next);
        if(nextPid&&(next!=parent||nextPid!=pid)){
            parent=next;pid=nextPid;deadline=0;
            RemovePropW(owner,waiting);
        }
        return true;
    }
};
inline HANDLE adopt(HWND parent,HWND owner){
    if(!get(owner,waiting)||!enabled(owner)||!get(owner,active)||
       !get(owner,back)||!get(owner,white)||!switching())return nullptr;
    DWORD pid=0;
    if(!GetWindowThreadProcessId(owner,&pid)||!pid)return nullptr;
    HANDLE child=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!child)return nullptr;
    if(!SetPropW(parent,keep,reinterpret_cast<HANDLE>(1))){
        CloseHandle(child);return nullptr;
    }
    return child;
}
}
