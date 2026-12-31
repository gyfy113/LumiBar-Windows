// Windows XAML Diagnostics visual tree client for the local Windows taskbar.
// Only change the listed visual properties on the UI thread that owns them.
#include "lumi_shell_session.h"
#include "lumi_xaml_brush.h"
#include <ocidl.h>
#include <xamlom.h>
#include <atomic>
#include <memory>
#include <map>
#include <vector>
#include <process.h>
using namespace lumi::shell;
using namespace lumi::style;
using Microsoft::WRL::ComPtr;
namespace {
std::atomic<int> objects{0};
std::atomic<int> pending{0};
struct Changed {
    std::map<InstanceHandle,Node> nodes;
    std::map<InstanceHandle,std::unique_ptr<lumi::xaml::BrushOverride>> brushes;
    HWND owner=nullptr;
    UINT_PTR timer=0;
    struct Target{
        ComPtr<IInspectable> object;
        Change action;
        bool recovered=false;
    };
    std::map<InstanceHandle,Target> targets;
    // Reuse contiguous storage across refreshes. XAML callbacks can remove
    // controls during apply(), so keep each COM reference until this pass ends.
    std::vector<std::pair<InstanceHandle,Target>> snapshot;
    ComPtr<IXamlDiagnostics> diagnostics;
    struct Frames {
        std::map<InstanceHandle,ComPtr<ABI::Windows::UI::Xaml::IDependencyObject>> roots;
        bool dirty=false;
    } bars,trays;
    ULONGLONG nextScan=0;
    DWORD refreshes=0;
    bool refreshing=false;
    void reconcile(Frames& frames,Root scope,Change action){
        if(!frames.dirty)return;
        ComPtr<lumi::xaml::VisualTree> tree;
        if(FAILED(lumi::xaml::factory(L"Windows.UI.Xaml.Media.VisualTreeHelper",
            L"{e75758c4-d25d-4b1d-971f-596f17f12baa}",tree)))return;
        frames.dirty=false;
        auto roots=frames.roots;
        std::map<InstanceHandle,Target> found;
        auto recover=[&](IInspectable* item){
            InstanceHandle key=0;
            if(SUCCEEDED(diagnostics->GetHandleFromIInspectable(item,&key))&&key)
                found.try_emplace(key,Target{item,action,true});
        };
        for(auto& root:roots)
            lumi::xaml::recoverTargets(tree.Get(),root.second.Get(),Node{scope},recover);
        // A whole template may disappear without a Remove for each descendant.
        for(auto it=targets.begin();it!=targets.end();){
            if(it->second.recovered&&it->second.action==action&&!found.count(it->first))it=targets.erase(it);
            else ++it;
        }
        for(auto& [key,item]:found){
            auto it=targets.find(key);
            if(it==targets.end()||it->second.recovered)targets.insert_or_assign(key,item);
        }
    }
};
thread_local Changed* local=nullptr;
void CALLBACK cleanup(HWND,UINT,UINT_PTR id,DWORD){
    if(!local||id!=local->timer||local->refreshing)return;
    if(enabled(local->owner)){
        local->refreshing=true;
        try {
            const auto flags=get(local->owner,options);
            if(((flags&1&&local->bars.dirty)||(flags&2&&local->trays.dirty))&&GetTickCount64()>=local->nextScan){
                local->nextScan=GetTickCount64()+1000;
                if(flags&1)local->reconcile(local->bars,Root::Taskbar,Change::TransparentFill);
                if(flags&2)local->reconcile(local->trays,Root::Tray,Change::WhiteText);
            }
            auto& copy=local->snapshot;
            copy.reserve(local->targets.size());
            for(const auto& item:local->targets)copy.emplace_back(item.first,item.second);
            DWORD fills=0,texts=0,indicators=0;
            for(auto& [key,target]:copy){
                auto live=local->targets.find(key);
                if(live==local->targets.end()||live->second.object.Get()!=target.object.Get())continue;
                if(!(flags&(target.action==Change::TransparentFill?1:2))){
                    local->brushes.erase(key);
                    continue;
                }
                auto it=local->brushes.find(key);
                if(it!=local->brushes.end()&&(!it->second->owns(target.object.Get())||!it->second->unchanged())){
                    local->brushes.erase(it);
                    if(target.action!=Change::WhiteIndicator)++local->refreshes;
                }
                if(!local->brushes.count(key)){
                    auto brush=std::make_unique<lumi::xaml::BrushOverride>();
                    HRESULT hr=brush->apply(target.object.Get(),target.action);
                    if(hr==S_FALSE&&target.action==Change::WhiteIndicator)continue;
                    if(hr!=S_OK){put(local->owner,fault,hr);continue;}
                    auto current=local->targets.find(key);
                    if(current==local->targets.end()||current->second.object.Get()!=target.object.Get())continue;
                    local->brushes.emplace(key,std::move(brush));
                }
                if(target.action==Change::TransparentFill)++fills;
                else if(target.action==Change::WhiteIndicator)++indicators;
                else ++texts;
            }
            // Remove can run synchronously inside a dependency property write.
            for(auto it=local->brushes.begin();it!=local->brushes.end();){
                if(!local->targets.count(it->first))it=local->brushes.erase(it);
                else ++it;
            }
            put(local->owner,L"LumiBar.Indicators",indicators);
            put(local->owner,back,fills);put(local->owner,white,texts);
            put(local->owner,L"LumiBar.Refresh",local->refreshes);
        }catch(...){put(local->owner,fault,E_FAIL);}
        local->snapshot.clear();
        local->refreshing=false;
        return;
    }
    KillTimer(nullptr,id);
    auto old=local;local=nullptr;
    DWORD restored=0;
    for(auto& item:old->brushes){
        auto hr=item.second->restore();
        if(FAILED(hr))put(old->owner,fault,hr);
        else ++restored;
    }
    put(old->owner,L"LumiBar.Restored",restored);
    delete old;
    --pending;
}
struct Service final:IObjectWithSite,IVisualTreeServiceCallback2 {
    std::atomic<ULONG> refs{1};
    ComPtr<IXamlDiagnostics> diagnostics;
    ComPtr<IVisualTreeService3> tree;
    HWND owner=nullptr;
    std::atomic<bool> stop{false};
    std::atomic<DWORD> roots{0},matches{0},events{0},candidates{0};
    Service(){++objects;}
    ~Service(){--objects;}
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out)override{
        if(!out)return E_POINTER;
        *out=nullptr;
        if(id==IID_IUnknown||id==IID_IObjectWithSite)*out=static_cast<IObjectWithSite*>(this);
        else if(id==__uuidof(IVisualTreeServiceCallback))*out=static_cast<IVisualTreeServiceCallback*>(this);
        else if(id==__uuidof(IVisualTreeServiceCallback2))*out=static_cast<IVisualTreeServiceCallback2*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,VisualElementState,LPCWSTR) override{return S_OK;}
    HRESULT STDMETHODCALLTYPE GetSite(REFIID id,void** out)override{
        return diagnostics?diagnostics->QueryInterface(id,out):E_FAIL;
    }
    static unsigned __stdcall watch(void* ctx){
        auto self=static_cast<Service*>(ctx);
        auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        HRESULT hr=self->tree->AdviseVisualTreeChange(self);
        put(self->owner,L"LumiBar.Advise",hr);
        // Some builds deliver the initial tree before reporting an advisory error.
        // Keep ownership of this snapshot until the rollback timer has fired.
        if(SUCCEEDED(hr)||self->matches){
            put(self->owner,active,1);
            while(!self->stop&&enabled(self->owner)){
                put(self->owner,L"LumiBar.Events",self->events);
                put(self->owner,L"LumiBar.Candidates",self->candidates);
                Sleep(150);
            }
            self->stop=true;
            auto end=self->tree->UnadviseVisualTreeChange(self);
            put(self->owner,L"LumiBar.Unadvise",end);
            while(pending>0)Sleep(100);
        }else put(self->owner,fault,hr);
        put(self->owner,active,0);
        self->Release();
        if(SUCCEEDED(init))CoUninitialize();
        return 0;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site)override{
        if(!site){stop=true;return S_OK;}
        if(tree)return E_UNEXPECTED;
        owner=FindWindowW(ownerClass,nullptr);
        if(!enabled(owner))return E_ABORT;
        auto hr=site->QueryInterface(IID_PPV_ARGS(&diagnostics));
        if(FAILED(hr))return hr;
        hr=site->QueryInterface(IID_PPV_ARGS(&tree));
        if(FAILED(hr))return hr;
        AddRef();
        auto thread=reinterpret_cast<HANDLE>(_beginthreadex(nullptr,0,watch,this,0,nullptr));
        if(!thread){Release();return E_FAIL;}
        CloseHandle(thread);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation rel,VisualElement el,VisualMutationType what)override{
        struct Owned {
            VisualElement& e;
            ~Owned(){SysFreeString(e.SrcInfo.FileName);SysFreeString(e.SrcInfo.Hash);
                     SysFreeString(e.Name);SysFreeString(e.Type);}
        } strings{el};
        try{
            ++events;
            if(what==Remove){
                if(local){
                    auto n=local->nodes.find(el.Handle);
                    if(n!=local->nodes.end()&&n->second.root==Root::Tray)local->trays.dirty=true;
                    if(local->bars.roots.erase(el.Handle)||(n!=local->nodes.end()&&n->second.background))
                        local->bars.dirty=true;
                    local->trays.roots.erase(el.Handle);
                    local->nodes.erase(el.Handle);
                    local->targets.erase(el.Handle);
                    if(!local->refreshing)local->brushes.erase(el.Handle);
                }
                return S_OK;
            }
            if(stop||!el.Type)return S_OK;
            View type(el.Type),name(el.Name?el.Name:L"");
            if(name==L"TimeInnerTextBlock"||name==L"BackgroundFill"||name==L"TaskbarFrame")++candidates;
            type=canonical(type,name);
            bool root=type==L"Taskbar.TaskbarFrame"||type==L"SystemTray.SystemTrayFrame";
            if(!local&&!root)return S_OK;
            if(!local){
                if(!enabled(owner))return S_OK;
                auto state=std::make_unique<Changed>();
                state->owner=owner;
                state->timer=SetTimer(nullptr,0,200,cleanup);
                if(!state->timer)return S_OK;
                local=state.release();++pending;
            }
            if(root){
                auto& group=type==L"Taskbar.TaskbarFrame"?local->bars:local->trays;
                ComPtr<IInspectable> frame;
                ComPtr<ABI::Windows::UI::Xaml::IDependencyObject> element;
                if(SUCCEEDED(diagnostics->GetIInspectableFromHandle(el.Handle,&frame))&&frame&&SUCCEEDED(frame.As(&element))){
                    local->diagnostics=diagnostics;
                    group.roots[el.Handle]=element;
                    group.dirty=true;
                }
            }
            // Mark before the parent lookup. A new island can deliver descendants first.
            if(type==L"Taskbar.TaskbarBackground"||name==L"BackgroundFill"||name==L"BackgroundStroke")
                local->bars.dirty=true;
            if(name==L"InnerTextBlock"||name==L"LanguageInnerTextBlock"||
               type==L"SystemTray.TextIconContent"||type==L"SystemTray.InputIndicatorButton")local->trays.dirty=true;
#ifdef LUMIBAR_ISLAND_TEST
            // Simulate a missing child notification during template replacement.
            if(name==L"LanguageInnerTextBlock"||name==L"BackgroundControl")return S_OK;
#endif
            auto found=local->nodes.find(rel.Parent);
            if(!root&&found==local->nodes.end())return S_OK;
            Node parent=found==local->nodes.end()?Node{}:found->second;
            if(root)put(owner,frames,++roots);
            auto node=child(parent,type,name);
            local->nodes[el.Handle]=node;
            if(node.root==Root::Tray&&!node.excluded)local->trays.dirty=true;
            if(!enabled(owner))return S_OK;
            // Keep candidates across theme changes. The UI timer owns apply/restore.
            auto change=match(parent,type,name,{true,true,false});
            if(change==Change::Leave)return S_OK;
            put(owner,targets,++matches);
            ComPtr<IInspectable> obj;
            HRESULT hr=diagnostics->GetIInspectableFromHandle(el.Handle,&obj);
            if(SUCCEEDED(hr))local->targets[el.Handle]={obj,change};
            if(hr!=S_OK)put(owner,fault,hr);
        }catch(...){put(owner,fault,E_FAIL);}
        return S_OK;
    }
};
struct Factory final:IClassFactory {
    std::atomic<ULONG> refs{1};
    Factory(){++objects;}
    ~Factory(){--objects;}
    ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
    ULONG STDMETHODCALLTYPE Release()override{auto n=--refs;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid,void** p)override{
        if(!p)return E_POINTER;
        *p=nullptr;
        if(riid!=IID_IUnknown&&riid!=IID_IClassFactory)return E_NOINTERFACE;
        *p=static_cast<IClassFactory*>(this);AddRef();return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** p)override{
        if(outer)return CLASS_E_NOAGGREGATION;
        auto client=new(std::nothrow) Service;
        if(!client)return E_OUTOFMEMORY;
        auto hr=client->QueryInterface(iid,p);client->Release();return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock)override{objects+=lock?1:-1;return S_OK;}
};
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID clsid,REFIID iid,void** out){
    if(clsid!=serviceId)return CLASS_E_CLASSNOTAVAILABLE;
    auto f=new(std::nothrow) Factory;
    if(!f)return E_OUTOFMEMORY;
    auto hr=f->QueryInterface(iid,out);f->Release();return hr;
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(){return objects||pending?S_FALSE:S_OK;}
