#define NOMINMAX
#include "desktop_layout.h"
#include "desktop_layout_model.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <shellscalingapi.h>
#include <exdisp.h>
#include <wrl/client.h>
#include <memory>

namespace desktop {
namespace {
using Microsoft::WRL::ComPtr;
using Monitors=std::map<wstring,Screen>;
BOOL CALLBACK monitor(HMONITOR h,HDC,LPRECT,LPARAM data) {
    MONITORINFOEXW info{};
    info.cbSize=sizeof(info);
    UINT dx=0,dy=0;
    if (!GetMonitorInfoW(h,&info) || FAILED(GetDpiForMonitor(h,MDT_EFFECTIVE_DPI,&dx,&dy))) return FALSE;
    auto m=info.rcMonitor, w=info.rcWork;
    (*reinterpret_cast<Monitors*>(data))[info.szDevice]={
        {},{},bool(info.dwFlags&MONITORINFOF_PRIMARY),int(m.right-m.left),int(m.bottom-m.top),
        int(m.left),int(m.top),int(w.right-w.left),int(w.bottom-w.top),int(dx)};
    return TRUE;
}
Topology topology() {
    Monitors monitors;
    if (!EnumDisplayMonitors(nullptr,nullptr,monitor,reinterpret_cast<LPARAM>(&monitors))) return {};
    UINT32 n=0,m=0;
    constexpr auto flags=QDC_ONLY_ACTIVE_PATHS;
    if (GetDisplayConfigBufferSizes(flags,&n,&m)!=ERROR_SUCCESS || !n) return {};
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(n);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
    if (QueryDisplayConfig(flags,&n,paths.data(),&m,modes.data(),nullptr)!=ERROR_SUCCESS) return {};
    std::vector<Screen> screens;
    for (UINT32 i=0;i<n;++i) {
        auto& path=paths[i];
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        source.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(source),path.sourceInfo.adapterId,path.sourceInfo.id};
        target.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof(target),path.targetInfo.adapterId,path.targetInfo.id};
        if (DisplayConfigGetDeviceInfo(&source.header)!=ERROR_SUCCESS ||
            DisplayConfigGetDeviceInfo(&target.header)!=ERROR_SUCCESS) return {};
        auto it=monitors.find(source.viewGdiDeviceName);
        if (it==monitors.end()) return {};
        Screen s=it->second;
        s.name=target.monitorFriendlyDeviceName;
        if (target.flags.edidIdsValid && target.edidManufactureId) {
            wchar_t edid[16];
            swprintf(edid,16,L"%04X:%04X",target.edidManufactureId,target.edidProductCodeId);
            s.identity=wstring(edid)+L":"+s.name;
        } else {
            wstring device=target.monitorDevicePath;
            auto guid=device.find(L"#{");
            if (guid!=wstring::npos) device.resize(guid);
            if (device.compare(0,4,L"\\\\?\\")==0) device.erase(0,4);
            if (s.name.empty() && device.empty()) return {};
            s.identity=s.name+L":"+to_wstring(unsigned(target.outputTechnology))+L":"+device;
        }
        if (s.name.empty()) s.name=L"显示器";
        screens.push_back(std::move(s));
    }
    return fingerprint(screens);
}
wstring timestamp() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t value[32];
    swprintf(value,32,L"%04u-%02u-%02u %02u:%02u:%02u",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    return value;
}

struct Apartment {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ~Apartment(){ if (SUCCEEDED(hr)) CoUninitialize(); }
};
struct View {
    Apartment apartment;
    ComPtr<IFolderView> view;
    std::vector<std::unique_ptr<ITEMIDLIST,decltype(&CoTaskMemFree)>> items;
    Snapshot current;
    bool arranged=false;

    bool connect() {
        ComPtr<IShellWindows> windows;
        ComPtr<IDispatch> dispatch;
        ComPtr<IServiceProvider> service;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> shell;
        VARIANT location{},empty{};
        location.vt=VT_I4;
        location.lVal=CSIDL_DESKTOP;
        long hwnd=0;
        return SUCCEEDED(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows))) &&
            windows->FindWindowSW(&location,&empty,SWC_DESKTOP,&hwnd,SWFO_NEEDDISPATCH,&dispatch)==S_OK &&
            dispatch && SUCCEEDED(dispatch.As(&service)) &&
            SUCCEEDED(service->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser))) &&
            SUCCEEDED(browser->QueryActiveShellView(&shell)) && shell && SUCCEEDED(shell.As(&view));
    }
    bool arrangement() {
        HRESULT hr=view->GetAutoArrange();
        if (hr!=S_OK && hr!=S_FALSE) return false;
        arranged=hr==S_OK;
        ComPtr<IFolderView2> v2;
        DWORD flags=0;
        if (SUCCEEDED(view.As(&v2)) && SUCCEEDED(v2->GetCurrentFolderFlags(&flags)))
            arranged=arranged || (flags&FWF_AUTOARRANGE);
        return true;
    }
    bool readable() {
        int count=0;
        if (!connect() || view->ItemCount(SVGIO_ALLVIEW,&count)!=S_OK || count<=0) return false;
        PITEMID_CHILD id=nullptr;
        POINT point{};
        bool ok=view->Item(0,&id)==S_OK && id && view->GetItemPosition(id,&point)==S_OK;
        CoTaskMemFree(id);
        return ok;
    }
    bool capture() {
        ComPtr<IShellFolder> folder;
        int count=0;
        if (!connect() || !arrangement() || FAILED(view->GetFolder(IID_PPV_ARGS(&folder))) ||
            view->ItemCount(SVGIO_ALLVIEW,&count)!=S_OK || count<=0) return false;
        for (int j=0;j<count;++j) {
            PITEMID_CHILD pidl=nullptr;
            if (view->Item(j,&pidl)!=S_OK || !pidl) return false;
            items.emplace_back(pidl,CoTaskMemFree);
            auto name=[&](SHGDNF flags,wstring& out) {
                STRRET result{};
                PWSTR text=nullptr;
                if (FAILED(folder->GetDisplayNameOf(pidl,flags,&result)) ||
                    FAILED(StrRetToStrW(&result,pidl,&text)) || !text) return false;
                out=text;
                CoTaskMemFree(text);
                return true;
            };
            Icon i{};
            POINT pt{};
            if (!name(SHGDN_FORPARSING,i.parsing) || view->GetItemPosition(pidl,&pt)!=S_OK) return false;
            name(SHGDN_NORMAL,i.name);
            i.x=pt.x; i.y=pt.y;
            current.icons.push_back(std::move(i));
        }
        current.time=timestamp();
        int after=0;
        return view->ItemCount(SVGIO_ALLVIEW,&after)==S_OK && count==after;
    }
    std::vector<DWORD> selection() const {
        ComPtr<IFolderView2> v2;
        if (FAILED(view.As(&v2))) return {};
        std::vector<DWORD> states;
        for (const auto& item:items) {
            DWORD flags=0;
            if (FAILED(v2->GetSelectionState(item.get(),&flags))) return {};
            states.push_back(flags & (SVSI_SELECT|SVSI_FOCUSED));
        }
        return states;
    }
    bool apply(const Plan& plan) {
        std::vector<PCUITEMID_CHILD> ids;
        std::vector<POINT> points;
        for (auto& move:plan.moves) {
            ids.push_back(items[move.index].get());
            points.push_back({move.x,move.y});
        }
        // No SVSI_SELECT, SVSI_DESELECTOTHERS or SVSI_FOCUSED.
        return view->SelectAndPositionItems(UINT(ids.size()),ids.data(),points.data(),SVSI_POSITIONITEM)==S_OK;
    }
};

std::string utf8(const wstring& s) {
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string result(n,0);
    if (n) WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),int(s.size()),result.data(),n,nullptr,nullptr);
    return result;
}
bool write(HANDLE file,const std::string& data) {
    DWORD done=0;
    return !data.empty() && WriteFile(file,data.data(),DWORD(data.size()),&done,nullptr) && done==data.size();
}
constexpr DWORD Limit=16*1024*1024;
struct Files {
    wstring dir,path;
    Store db;
    bool load() {
        PWSTR local=nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) return false;
        dir=wstring(local)+L"\\LumiBar";
        CoTaskMemFree(local);
        path=dir+L"\\desktop_layouts.json";
        HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
        if (f==INVALID_HANDLE_VALUE) {
            DWORD error=GetLastError();
            return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
        }
        LARGE_INTEGER size{};
        DWORD read=0;
        if (!GetFileSizeEx(f,&size) || size.QuadPart<=0 || size.QuadPart>Limit) { CloseHandle(f); return false; }
        std::string bytes(size.LowPart,0);
        bool ok=ReadFile(f,bytes.data(),size.LowPart,&read,nullptr) && read==size.LowPart;
        CloseHandle(f);
        if (!ok) return false;
        wstring text(read,0);
        int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),read,text.data(),read);
        text.resize(n);
        return n && Reader(text).read(db);
    }
    bool commit() {
        auto text=encode(db);
        Store checked;
        if (!Reader(text).read(checked)) return false;
        auto data=utf8(text);
        if (data.empty() || data.size()>Limit) return false;
        CreateDirectoryW(dir.c_str(),nullptr);
        auto tmp=path+L".tmp";
        HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (f==INVALID_HANDLE_VALUE) return false;
        bool ok=write(f,data) && FlushFileBuffers(f);
        CloseHandle(f);
        if (ok && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(tmp.c_str());
        return false;
    }
    void log(const wstring& message) {
        if (dir.empty()) return;
        CreateDirectoryW(dir.c_str(),nullptr);
        auto name=dir+L"\\desktop-layout.log";
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (GetFileAttributesExW(name.c_str(),GetFileExInfoStandard,&info) && info.nFileSizeLow>=256*1024)
            MoveFileExW(name.c_str(),(name+L".1").c_str(),MOVEFILE_REPLACE_EXISTING);
        HANDLE f=CreateFileW(name.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,0,nullptr);
        if (f!=INVALID_HANDLE_VALUE) {
            write(f,utf8(timestamp()+L" "+message+L"\r\n"));
            CloseHandle(f);
        }
    }
};

enum Action : UINT { Status, Save, Restore, Undo, Remove, Toggle, Auto };
Gate gate;
wstring last=L"尚未执行恢复";
struct Lock {
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\LumiBar.DesktopLayout");
    DWORD state=mutex?WaitForSingleObject(mutex,0):WAIT_FAILED;
    bool held=state==WAIT_OBJECT_0 || state==WAIT_ABANDONED;
    ~Lock(){ if (held) ReleaseMutex(mutex); if (mutex) CloseHandle(mutex); }
};
struct Session {
    View view;
    Files files;
    Topology screen;
    Profile* profile=nullptr;
    bool loaded=false,ready=false;
    wstring message;
    void inspect() {
        loaded=files.load();
        screen=topology();
        auto it=files.db.profiles.find(screen.key);
        if (it!=files.db.profiles.end()) profile=&it->second;
        ready=!screen.key.empty() && view.capture();
        if (!loaded) message=L"档案读取失败，已保留原文件";
        else if (!ready) message=L"显示配置或桌面尚未就绪";
        else message=last;
    }
    bool finish(const wstring& result,bool ok=false) {
        last=message=result;
        files.log(result);
        return ok;
    }
    bool persist(const wstring& result) {
        if (!files.commit()) return finish(L"档案写入失败，已取消操作");
        return finish(result,true);
    }
    bool run(Action action,const wstring& expected={}) {
        if (!loaded) return finish(message);
        if (action==Toggle) {
            files.db.automatic=!files.db.automatic;
            return persist(files.db.automatic?L"已开启自动恢复":L"已关闭自动恢复");
        }
        if (!ready) return finish(message);
        if ((!expected.empty() && expected!=screen.key) || topology().key!=screen.key)
            return finish(L"屏幕组合已变化，已取消操作");
        if (action==Remove) {
            files.db.profiles.erase(screen.key);
            profile=nullptr;
            return persist(L"已删除此屏幕档案");
        }
        if (action==Save) {
            profile=&files.db.profiles[screen.key];
            profile->label=screen.label;
            profile->save(view.current);
            return persist(L"已保存当前布局");
        }
        auto moves=plan(profile,view.current,view.arranged,action==Undo);
        switch (moves.result) {
            case Result::Arranged: return finish(L"已开启自动排列，跳过恢复");
            case Result::Unknown: return finish(L"此屏幕组合未建档，跳过恢复");
            case Result::NoUndo: return finish(L"没有可撤销的恢复");
            case Result::Unchanged: return finish(L"图标位置一致，无需恢复",true);
            case Result::NoMatch: return finish(L"没有唯一匹配的图标");
            case Result::Ready: break;
        }
        if (action!=Undo) {
            profile->backup(view.current);
            if (!files.commit()) return finish(L"恢复前备份失败，已取消恢复");
        }
        auto before=view.selection();
        if (!view.arrangement() || view.arranged || topology().key!=screen.key ||
            (action==Auto && (gate.active || GetTickCount64()-gate.started>=20000)))
            return finish(L"屏幕或自动排列状态变化，已取消恢复");
        bool positioned=view.apply(moves);
        auto after=view.selection();
        if (!before.empty() && !after.empty())
            files.log(before==after?L"图标选中和焦点状态未变":L"检测到图标选中或焦点状态变化");
        if (!positioned) return finish(L"定位失败，已保留恢复前快照");
        return finish(wstring(action==Undo?L"已撤销恢复":action==Auto?L"已自动恢复":L"已恢复")
                      +L" · "+to_wstring(moves.moves.size())+L" 个图标",true);
    }
    wstring json(bool ok) {
        wstring out=L"{\"ok\":";
        out+=ok?L"true":L"false";
        out+=L",\"profileKey\":"+quote(screen.key)+L",\"label\":"+quote(screen.label)
            +L",\"iconCount\":"+to_wstring(view.current.icons.size())+L",\"autoArrange\":";
        out+=!ready?L"null":view.arranged?L"true":L"false";
        out+=L",\"automatic\":";
        out+=files.db.automatic?L"true":L"false";
        out+=L",\"message\":"+quote(message)+L",\"profiles\":[";
        for (auto& [key,p]:files.db.profiles) {
            if (out.back()!=L'[') out+=L',';
            out+=L"{\"profileKey\":"+quote(key)+L",\"label\":"+quote(p.label)+L",\"saved\":"+quote(p.saved.time)+L"}";
        }
        return out+L"]}\n";
    }
};
} // namespace

int command(const wchar_t* args) {
    Action action;
    if (!wcscmp(args,L"status")) action=Status;
    else if (!wcscmp(args,L"save")) action=Save;
    else if (!wcscmp(args,L"restore")) action=Restore;
    else if (!wcscmp(args,L"undo")) action=Undo;
    else return 2;
    Lock lock;
    Session s;
    s.inspect();
    bool ok=s.loaded && s.ready;
    if (action!=Status) {
        if (lock.held) ok=s.run(action);
        else { ok=false; s.message=L"正在处理其他布局操作"; }
    }
    write(GetStdHandle(STD_OUTPUT_HANDLE),utf8(s.json(ok)));
    return ok?0:1;
}

void trigger(HWND window) {
    Files files;
    if (!files.load() || !files.db.automatic) return;
    bool pending=gate.active;
    gate.start(GetTickCount64());
    if (!pending) SetTimer(window,Timer,500,nullptr);
}
void tick(HWND window) {
    KillTimer(window,Timer);
    if (!gate.active) return;
    // Probe just one item until the final sample. No disk reads or full enumeration while waiting.
    auto screen=topology();
    View probe;
    bool readable=!screen.key.empty() && probe.readable();
    auto state=gate.sample(GetTickCount64(),readable?screen.key:L"");
    if (state==State::Waiting) {
        SetTimer(window,Timer,500,nullptr);
        return;
    }
    Lock lock;
    Session s;
    if (state==State::Timeout) {
        s.files.load();
        s.finish(L"等待桌面稳定超时，跳过恢复");
    } else if (state==State::Restore && lock.held) {
        s.inspect();
        if (s.loaded && s.files.db.automatic && !gate.active) {
            if (GetTickCount64()-gate.started>=20000) s.finish(L"等待桌面稳定超时，跳过恢复");
            else s.run(Auto,gate.key);
        }
    }
    dashboard::RefreshDesktopLayout();
}

std::vector<dashboard::Setting> settings(HWND owner,int index,const dashboard::Setting* expected) {
    if (index>=0 && expected) {
        gate.active=false;
        auto action=Action(expected->id);
        if (action==Remove && MessageBoxW(owner,L"删除此屏幕组合的布局和备份？",L"桌面图标布局保护",
            MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES) return {};
        Lock lock;
        if (!lock.held) { last=L"正在处理其他布局操作"; return {}; }
        Session s;
        s.inspect();
        s.run(action,expected->profileKey);
        return {};
    }
    Session s;
    s.inspect();
    bool enabled=s.loaded && s.ready;
    bool saved=enabled && s.profile;
    bool restore=saved && !s.view.arranged;
    std::vector<dashboard::Setting> rows{
        {s.screen.label.empty()?L"显示配置未知":s.screen.label,Status,false},
        {s.ready?to_wstring(s.view.current.icons.size())+L" 个图标 · 自动排列"+(s.view.arranged?L"已开启":L"已关闭"):L"无法读取桌面",Status,false},
        {!s.loaded?L"档案不可用":s.profile?L"已建档 · "+s.profile->saved.time:L"此屏幕组合未建档",Status,false},
        {s.message,Status,false},
        {L"保存当前布局",Save,enabled},
        {L"立即恢复此屏幕布局",Restore,restore},
        {L"撤销上次恢复",Undo,restore && !s.profile->preRestore.time.empty()},
        {L"删除此屏幕档案",Remove,saved},
        {L"登录或切屏稳定后自动恢复",Toggle,s.loaded,false,true,s.files.db.automatic},
        {L"仅恢复已建档组合，自动排列开启时跳过",Status,false}
    };
    for (auto& row:rows) row.profileKey=s.screen.key;
    return rows;
}
} // namespace desktop
