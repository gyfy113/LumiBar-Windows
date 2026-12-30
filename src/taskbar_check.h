#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include <cwchar>
#include "../native/lumi_shell_session.h"

// One-shot, read-only snapshot. Do not start polling, modify a theme, or
// construct a widget when inspecting the user's current shell.
namespace taskbar_check {
inline const char* Flag(LPCWSTR value) {
    DWORD v=0,size=sizeof(v);
    auto result=RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        value,RRF_RT_REG_DWORD,nullptr,&v,&size);
    if(result!=ERROR_SUCCESS||v>1)return "null";
    return v?"true":"false";
}
inline const char* TranslucentTB() {
    DWORD session=0;
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&session))return "null";
    HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(list==INVALID_HANDLE_VALUE)return "null";
    PROCESSENTRY32W entry{sizeof(entry)};
    const char* found="false";
    for(BOOL ok=Process32FirstW(list,&entry);;ok=Process32NextW(list,&entry)){
        if(!ok){if(GetLastError()!=ERROR_NO_MORE_FILES)found="null";break;}
        if(lstrcmpiW(entry.szExeFile,L"TranslucentTB.exe"))continue;
        DWORD id=0;
        if(!ProcessIdToSessionId(entry.th32ProcessID,&id))found="null";
        else if(id==session){found="true";break;}
    }
    CloseHandle(list);
    return found;
}
// Inspect only the current shell, only for an explicit one-shot diagnostic.
// A loaded image is not evidence of an active controller.
inline int LoadedCopies(){
    DWORD pid=0,shell=0;
    GetWindowThreadProcessId(GetShellWindow(),&shell);
    GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid);
    if(!pid||pid!=shell)return -1;
    HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);
    if(list==INVALID_HANDLE_VALUE)return -1;
    MODULEENTRY32W e{sizeof(e)};
    int count=0;
    for(BOOL ok=Module32FirstW(list,&e);ok;ok=Module32NextW(list,&e))
        if(!lstrcmpiW(e.szModule,L"LumiBar.Taskbar.dll"))++count;
    if(GetLastError()!=ERROR_NO_MORE_FILES)count=-1;
    CloseHandle(list);
    return count;
}
struct Snapshot{
    int copies=-1;
    bool owner=false,fresh=false,running=false,paused=false;
    DWORD fills=0,white=0,indicators=0,fault=0,advise=0;
    bool nativeForeground=false;
    bool applied()const{return owner&&fresh&&running&&fills&&(nativeForeground||white);}
    const char* status()const{
        if(!owner)return paused?"paused":"inactive";
        if(!fresh)return "stale";
        if(applied())return fault||FAILED(HRESULT(advise))?"partial":"active";
        return fault||FAILED(HRESULT(advise))?"failed":"pending";
    }
    std::wstring describe()const{
        std::wstring result=!owner?(paused?L"已暂停，等待任务栏重建":L"样式控制器未运行"):
            !fresh?L"控制器正在退出或已停止响应":
            applied()&&nativeForeground?L"\u900f\u660e\u80cc\u666f + \u7cfb\u7edf\u524d\u666f":
            applied()?L"透明和白字均已应用":L"尚未确认透明和白字同时生效";
        if(owner&&fresh){
            result+=L"\n\n透明背景 "+std::to_wstring(fills)+L" 项    白色前景 "+std::to_wstring(white)+L" 项";
            result+=L"\n运行指示线 "+std::to_wstring(indicators)+L" 项";
            if(fault||FAILED(HRESULT(advise))){
                wchar_t hex[48]{};
                std::swprintf(hex,48,L"\n样式诊断返回 0x%08lX",fault?fault:advise);
                result+=hex;
                if(applied())result+=L"，后续控件可能未同步。";
            }
        }
        result+=L"\n\n资源管理器已加载的样式组件  ";
        result+=copies<0?L"未知":std::to_wstring(copies);
        if(copies>1)result+=L"\n升级后旧组件可能保留在内存中，数量不代表正在运行的控制器数。";
        return result;
    }
};
inline Snapshot Inspect(){
    Snapshot s;
    s.copies=LoadedCopies();
    using namespace lumi::shell;
    HWND main=FindWindowW(L"LumiBarWnd",nullptr);
    s.paused=main&&get(main,L"LumiBar.StylePaused");
    HWND h=FindWindowW(ownerClass,nullptr);
    if(!h)return s;
    s.owner=true;
    s.running=get(h,active)!=0;
    s.nativeForeground=get(h,options)==1;
    s.fills=get(h,back);s.white=get(h,white);
    s.indicators=get(h,L"LumiBar.Indicators");
    s.fault=get(h,fault);s.advise=get(h,L"LumiBar.Advise");
    s.fresh=enabled(h)&&FindWindowW(ownerClass,nullptr)==h;
    return s;
}
inline std::string StyleJson(const Snapshot& s){
    std::string out="{\"state\":\"";
    out+=s.status();
    out+="\",\"loadedCopies\":";
    out+=s.copies<0?"null":std::to_string(s.copies);
    out+=",\"applied\":";out+=s.applied()?"true":"false";
    out+=",\"fills\":"+std::to_string(s.fills)+",\"white\":"+std::to_string(s.white);
    out+=",\"indicators\":"+std::to_string(s.indicators);
    out+=",\"fault\":"+std::to_string(s.fault)+",\"advise\":"+std::to_string(s.advise)+"}";
    return out;
}
inline int Report(){
    HIGHCONTRASTW hc{sizeof(hc)};
    const char* contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)?
        ((hc.dwFlags&HCF_HIGHCONTRASTON)?"true":"false"):"null";
    std::string report="{\"systemLight\":";
    report+=Flag(L"SystemUsesLightTheme");
    report+=",\"appsLight\":"; report+=Flag(L"AppsUseLightTheme");
    report+=",\"highContrast\":"; report+=contrast;
    report+=",\"translucentTB\":"; report+=TranslucentTB();
    report+=",\"style\":"+StyleJson(Inspect());
    report+=",\"taskbars\":[";
    bool first=true;
    for(auto cls:{L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd"}){
        for(HWND h=nullptr;(h=FindWindowExW(nullptr,h,cls,nullptr));){
            if(!first)report+=",";
            first=false;
            report+="{\"primary\":";report+=lstrcmpW(cls,L"Shell_TrayWnd")?"false":"true";
            report+=",\"xamlBridge\":";
            report+=FindWindowExW(h,nullptr,L"Windows.UI.Composition.DesktopWindowContentBridge",nullptr)?"true":"false";
            report+=",\"dpi\":"+std::to_string(GetDpiForWindow(h))+"}";
        }
    }
    report+="]}\n";
    HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
    if(!out||out==INVALID_HANDLE_VALUE){
        if(!AttachConsole(ATTACH_PARENT_PROCESS))return 1;
        out=GetStdHandle(STD_OUTPUT_HANDLE);
    }
    DWORD written=0;
    return WriteFile(out,report.data(),static_cast<DWORD>(report.size()),&written,nullptr)
        &&written==report.size()?0:1;
}
}
