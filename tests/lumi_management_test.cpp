// Drive the actual Win32 menu bridge without opening popups or saving user preferences.
#include <windows.h>
#include <cassert>
#include <cstdio>
static UINT choice;
static UINT PopupChoice(HMENU menu,UINT,int,int,HWND,LPTPMPARAMS){
    assert(choice && GetMenuState(menu,choice,MF_BYCOMMAND)!=UINT(-1));
    return choice;
}
static LSTATUS IgnoreWrite(HKEY,LPCWSTR,LPCWSTR,DWORD,LPCVOID,DWORD){return ERROR_SUCCESS;}
#define RegSetKeyValueW IgnoreWrite
#define TrackPopupMenuEx PopupChoice
#include "../src/main.cpp"
#undef TrackPopupMenuEx
#undef RegSetKeyValueW
static void TestEarlyLogon(){
    assert(!NativeBarHostReady(nullptr,0,0));
    HWND bar=CreateWindowW(L"STATIC",L"",WS_POPUP,0,1380,2560,60,nullptr,nullptr,nullptr,nullptr);
    assert(bar && !NativeBarHostReady(bar,1,1));
    WNDCLASSW wc{};
    wc.lpfnWndProc=DefWindowProcW;
    wc.hInstance=GetModuleHandleW(nullptr);
    auto child=[&](LPCWSTR name){
        wc.lpszClassName=name;
        assert(RegisterClassW(&wc));
        HWND h=CreateWindowW(name,L"",WS_CHILD,0,0,0,0,bar,nullptr,wc.hInstance,nullptr);
        assert(h);
        return h;
    };
    HWND tray=child(L"TrayNotifyWnd");
    assert(!NativeBarHostReady(bar,1,1));
    child(L"Windows.UI.Composition.DesktopWindowContentBridge");
    RECT r{};
    assert(GetWindowRect(tray,&r) && IsRectEmpty(&r));
    assert(!NativeBarHostReady(bar,1,0) && !NativeBarHostReady(bar,1,2));
    assert(NativeBarHostReady(bar,1,1));
    DestroyWindow(bar);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    UnregisterClassW(L"TrayNotifyWnd",wc.hInstance);
}
int main(){
    TestEarlyLogon();
    using namespace dashboard;
    g_demo=true;
    g_useWidget=true;
    g_headsetControls=false;
    g_refreshEvt=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    assert(g_refreshEvt);
    for(int i=0;i<5;i++){
        std::wstring key=L"fixture"+std::to_wstring(i);
        auto& s=g_entries[key].st;
        s.key=key;s.name=L"Same name";s.percent=50+i;
        g_order.push_back(key);
    }
    // Stale queued polls must not remove the five current fixtures after resume.
    g_pollEpoch=2;
    WndProc(nullptr,WM_RESULTS,0,reinterpret_cast<LPARAM>(new std::vector<DeviceStatus>()));
    assert(g_entries.size()==5);
    g_suspended=true;
    WndProc(nullptr,WM_RESULTS,2,reinterpret_cast<LPARAM>(new std::vector<DeviceStatus>()));
    assert(g_entries.size()==5);
    g_suspended=false;
    puts("Queued results before and during suspend discarded OK");
    auto rows=[](){return Settings(Group::Devices,nullptr);};
    auto fire=[](int index,Setting row,Quick action){
        row.action=action;
        Settings(Group::Devices,nullptr,index,&row);
    };
    auto initial=rows();
    assert(initial.size()>=5 && initial[0].device.key==L"fixture0");
    assert(initial[0].checked && !initial[0].earlier && initial[0].later);
    fire(0,initial[0],Quick::Later);
    assert(g_order[0]==L"fixture1");
    fire(0,initial[0],Quick::Visibility);
    assert(g_hidden.empty());
    fire(0,rows()[0],Quick::Visibility);
    assert(IsHidden(L"fixture1") && !rows()[0].checked);
    fire(0,rows()[0],Quick::Visibility);
    assert(g_hidden.empty());
    fire(1,rows()[1],Quick::Earlier);
    assert(g_order[0]==L"fixture0");
    choice=ID_DEVICE_FIRST+2*DEV_STRIDE+DEV_ALERT_FIRST+2;
    fire(2,rows()[2],Quick::Alert);
    assert(g_alertOverrides.size()==1 && g_alertOverrides.at(L"fixture2")==15);
    const auto before=Options();
    ToggleOption(true);ToggleOption(false);
    assert(before.smart!=Options().smart && before.hideSleep!=Options().hideSleep);
    CloseHandle(g_refreshEvt);
    puts("Management: order, stale click, hide/show, threshold and global options OK");
}
