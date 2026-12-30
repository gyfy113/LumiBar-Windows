// An isolated Windows XAML Island for testing. No Explorer access.
#include "../native/lumi_shell_session.h"
#include "../native/lumi_xaml_brush.h"
#include <windows.ui.xaml.hosting.desktopwindowxamlsource.h>
#include <xamlom.h>
#include <cstdio>
#include <cassert>
#include <thread>
#include <string>
#include <atomic>
using namespace lumi::shell;
using namespace lumi::xaml;
struct Manager : IInspectable { virtual HRESULT STDMETHODCALLTYPE InitializeForCurrentThread(IInspectable**)=0; };
struct Island : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Content(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Content(IInspectable*)=0;
};
#define OK(x) do { HRESULT code=(x); if(code!=S_OK){printf("%s = %08lx\n",#x,(unsigned long)code);return 2;} }while(0)
int main(){
    OK(RoInitialize(RO_INIT_SINGLETHREADED));
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=ownerClass;
    if(FindWindowW(ownerClass,nullptr)||!RegisterClassW(&wc))return 3;
    HWND h=CreateWindowW(ownerClass,L"",WS_POPUP,0,0,500,60,nullptr,nullptr,wc.hInstance,nullptr);
    if(!h)return 4;
    ComPtr<Manager> f;
    OK(factory(L"Windows.UI.Xaml.Hosting.WindowsXamlManager",L"{28258a12-7d82-505b-b210-712b04a58882}",f));
    ComPtr<IInspectable> manager;
    OK(f->InitializeForCurrentThread(&manager));
    ComPtr<IActivationFactory> creator;
    OK(factory(L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource",L"{00000035-0000-0000-C000-000000000046}",creator));
    ComPtr<IInspectable> source;
    OK(creator->ActivateInstance(&source));
    ComPtr<IDesktopWindowXamlSourceNative> native;
    OK(source.As(&native));OK(native->AttachToWindow(h));
    ComPtr<Island> island;
    IID iid{};
    OK(IIDFromString(L"{d585bfe1-00ff-51be-ba1d-a1329956ea0a}",&iid));
    OK(source->QueryInterface(iid,reinterpret_cast<void**>(island.GetAddressOf())));
    ComPtr<IInspectable> content,ui;
    OK(parse(L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Name='TaskbarFrame'><Grid Name='TaskbarBackground'><Rectangle Name='BackgroundFill' Fill='Blue'/></Grid><TextBlock Name='TimeInnerTextBlock' Text='09:10'/><TextBlock Name='DateInnerTextBlock' Text='12/19'/><Rectangle Name='RunningIndicator' Fill='#99000000' Width='6' Height='3'/><Grid Name='SystemTrayFrame'><TextBlock Name='LanguageInnerTextBlock' Foreground='Black' Text='IME'/></Grid><TextBlock Name='Other' Text='ordinary'/></Grid>",content));
    OK(IIDFromString(L"{676d0be9-b65c-41c6-ba40-58cf87f201c1}",&iid));
    OK(content->QueryInterface(iid,reinterpret_cast<void**>(ui.GetAddressOf())));
    OK(island->put_Content(ui.Get()));
    ComPtr<VisualTree> tree;
    OK(factory(L"Windows.UI.Xaml.Media.VisualTreeHelper",L"{e75758c4-d25d-4b1d-971f-596f17f12baa}",tree));
    ComPtr<IDependencyObject> grid,tray,ime;
    OK(content.As(&grid));
    OK(tree->GetChild(grid.Get(),4,&tray));
    OK(tree->GetChild(tray.Get(),0,&ime));
    ComPtr<IDependencyProperty> foreground;
    OK(property(Change::WhiteText,foreground));
    ComPtr<IInspectable> original;
    OK(ime->ReadLocalValue(foreground.Get(),&original));
    auto checkIme=[&](bool styled){
        ComPtr<IInspectable> current;
        assert(ime->GetValue(foreground.Get(),&current)==S_OK);
        assert(same(current.Get(),original.Get())==!styled);
        IID solidId{};
        assert(SUCCEEDED(IIDFromString(L"{9d850850-66f3-48df-9a8f-824bd5e070af}",&solidId)));
        ComPtr<IndicatorSolid> solid;
        assert(SUCCEEDED(current->QueryInterface(solidId,reinterpret_cast<void**>(solid.GetAddressOf()))));
        IndicatorColor c{};
        assert(SUCCEEDED(solid->get_Color(&c)));
        assert(c.a==255&&c.r==(styled?255:0)&&c.g==c.r&&c.b==c.r);
        return solid;
    };
    checkIme(false);
    put(h,options,3);put(h,heartbeat,awakeMs());
    std::atomic<HRESULT> result{E_PENDING};
    std::thread connect([&]{
        auto init=reinterpret_cast<decltype(&InitializeXamlDiagnosticsEx)>(GetProcAddress(GetModuleHandleW(L"Windows.UI.Xaml.dll"),"InitializeXamlDiagnosticsEx"));
        if(!init){result=E_NOTIMPL;return;}
        wchar_t path[MAX_PATH]{};GetModuleFileNameW(nullptr,path,MAX_PATH);
        std::wstring dll(path);dll.resize(dll.find_last_of(L'\\')+1);dll+=L"LumiBar.IslandTest.dll";
        for(int i=1;i<=64;++i){
            auto endpoint=L"VisualDiagConnection"+std::to_wstring(i);
            auto hr=init(endpoint.c_str(),GetCurrentProcessId(),L"",dll.c_str(),serviceId,nullptr);
            if(hr!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND)){result=hr;return;}
        }
        result=E_FAIL;
    });
    for(int i=0;i<350;++i){
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE))DispatchMessageW(&m);
        Sleep(10);
        if(i==55)OK(checkIme(true)->put_Color({255,0,0,0}));
        if(i==90){
            checkIme(true);
            assert(get(h,white)==3);
            put(h,options,1);
        }
        if(i==150){
            checkIme(false);
            assert(get(h,back)==1&&!get(h,white)&&!get(h,L"LumiBar.Indicators"));
            put(h,options,3);
        }
        if(i==180){
            checkIme(true);
            assert(get(h,active)&&get(h,back)&&get(h,white));
            wc.lpszClassName=parentClass;
            assert(RegisterClassW(&wc));
            auto makeParent=[&]{return CreateWindowW(parentClass,L"",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);};
            HWND old=makeParent();
            assert(old);
            put(old,keep,1);
            ControllerLease lease{old,GetCurrentProcessId()};
            assert(lease.wanted(h,100,true));
            RemovePropW(old,keep);
            assert(!lease.wanted(h,101,true)); // normal quit
            HANDLE event=CreateEventW(nullptr,TRUE,TRUE,switchEvent);
            assert(event&&switching());
            assert(!lease.wanted(h,102,false)); // failed controller
            assert(lease.wanted(h,103,true)&&get(h,waiting));
            auto expired=lease;
            assert(!expired.wanted(h,30103,true));
            DestroyWindow(old);
            HWND next=makeParent();
            assert(next);
            HANDLE controller=adopt(next,h);
            assert(controller&&GetProcessId(controller)==GetCurrentProcessId());
            assert(lease.wanted(h,200,true)&&!get(h,waiting)&&lease.parent==next);
            ResetEvent(event);CloseHandle(event);
            assert(lease.wanted(h,201,true)&&!adopt(next,h));
            assert(!get(h,L"LumiBar.Restored"));
            CloseHandle(controller);
            DestroyWindow(next);
            assert(!lease.wanted(h,202,true));
            puts("Live XAML handoff: ordinary exit, timeout, adoption and release OK");
        }
        if(i==210)assert(get(h,active)&&get(h,back)&&get(h,white));
        if(i==240)put(h,options,0);
        if(i==210||i==340)
            printf("hr=%08lx events=%lu candidate=%lu frames=%lu active=%lu targets=%lu fills=%lu texts=%lu error=%08lx\n",result.load(),get(h,L"LumiBar.Events"),get(h,L"LumiBar.Candidates"),get(h,frames),get(h,active),get(h,targets),get(h,back),get(h,white),get(h,fault));
    }
    connect.join();
    checkIme(false);
    puts("Tray IME: missed Add, recolor, dark/light and original brush on exit OK");
    return get(h,L"LumiBar.Indicators")==1&&get(h,back)==1&&get(h,white)==3&&!get(h,active)?0:1;
}
