#pragma once
#include "lumi_taskbar_style.h"
#include <windows.h>
#include <roapi.h>
// MinGW 16 defines both boolean and BYTE as unsigned char.
#ifdef __MINGW32__
#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#endif
#include <winstring.h>
#include <windows.ui.xaml.h>
#include <wrl/client.h>
#include <cwchar>

// Minimal WinRT ABI prefixes for interfaces not included in MinGW headers.
// IIDs and member order are from Windows.UI.Xaml.winmd.
namespace lumi::xaml {
using Microsoft::WRL::ComPtr;
using namespace ABI::Windows::UI::Xaml;
using style::Change;
struct Reader : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Load(HSTRING,IInspectable**)=0;
};
struct ShapeProperties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Fill(IDependencyProperty**)=0;
};
struct TextProperties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE FontSize(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE FontFamily(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE FontWeight(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE FontStyle(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE FontStretch(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE CharacterSpacing(IDependencyProperty**)=0;
    virtual HRESULT STDMETHODCALLTYPE Foreground(IDependencyProperty**)=0;
};
template<typename T>
HRESULT factory(const wchar_t* name,const wchar_t* iid,ComPtr<T>& out) {
    IID guid{};
    HRESULT hr=IIDFromString(iid,&guid);
    if(FAILED(hr))return hr;
    HSTRING_HEADER h{};HSTRING id{};
    hr=WindowsCreateStringReference(name,static_cast<UINT32>(wcslen(name)),&h,&id);
    if(FAILED(hr))return hr;
    return RoGetActivationFactory(id,guid,reinterpret_cast<void**>(out.ReleaseAndGetAddressOf()));
}
inline HRESULT parse(const wchar_t* value,ComPtr<IInspectable>& result){
    ComPtr<Reader> reader;
    HRESULT hr=factory(L"Windows.UI.Xaml.Markup.XamlReader",L"{9891c6bd-534f-4955-b85a-8a8dc0dca602}",reader);
    if(FAILED(hr))return hr;
    HSTRING_HEADER h{};HSTRING xml{};
    hr=WindowsCreateStringReference(value,static_cast<UINT32>(wcslen(value)),&h,&xml);
    if(FAILED(hr))return hr;
    return reader->Load(xml,result.ReleaseAndGetAddressOf());
}
inline HRESULT property(Change action,ComPtr<IDependencyProperty>& prop){
    if(action==Change::TransparentFill||action==Change::WhiteIndicator){
        ComPtr<ShapeProperties> f;
        auto hr=factory(L"Windows.UI.Xaml.Shapes.Shape",L"{1d7b4c55-9df3-48dc-9194-9d306faa6089}",f);
        return FAILED(hr)?hr:f->Fill(prop.ReleaseAndGetAddressOf());
    }
    if(action!=Change::WhiteText)return E_INVALIDARG;
    ComPtr<TextProperties> f;
    auto hr=factory(L"Windows.UI.Xaml.Controls.TextBlock",L"{193ec042-a847-4552-b4e8-db36655b840a}",f);
    return FAILED(hr)?hr:f->Foreground(prop.ReleaseAndGetAddressOf());
}
inline bool same(IInspectable* a,IInspectable* b){
    if(a==b)return true;
    if(!a||!b)return false;
    ComPtr<IUnknown> left,right;
    return SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&left))) &&
           SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(&right))) && left.Get()==right.Get();
}
// IFrameworkElement ABI prefix from Windows.UI.Xaml.winmd. Lengths are
// device-independent. Windows normally uses 6 DIPs inactive and 16 active.
struct IndicatorLayout : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Triggers(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Resources(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Resources(IInspectable*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(IInspectable**)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Tag(IInspectable*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Language(HSTRING*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Language(HSTRING)=0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualWidth(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_ActualHeight(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Width(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Width(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Height(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Height(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_MinWidth(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_MinWidth(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxWidth(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxWidth(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_MinHeight(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_MinHeight(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxHeight(double*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_MaxHeight(double)=0;
    virtual HRESULT STDMETHODCALLTYPE get_HorizontalAlignment(int*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_HorizontalAlignment(int)=0;
    virtual HRESULT STDMETHODCALLTYPE get_VerticalAlignment(int*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_VerticalAlignment(int)=0;
    struct Thickness {double left,top,right,bottom;};
    virtual HRESULT STDMETHODCALLTYPE get_Margin(Thickness*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Margin(Thickness)=0;
    virtual HRESULT STDMETHODCALLTYPE get_Name(HSTRING*)=0;
};
inline HRESULT layoutOf(IInspectable* shape,ComPtr<IndicatorLayout>& layout){
    IID id{};
    auto hr=IIDFromString(L"{a391d09b-4a99-4b7c-9d8d-6fa5d01f6fbf}",&id);
    return FAILED(hr)?hr:shape->QueryInterface(id,reinterpret_cast<void**>(layout.ReleaseAndGetAddressOf()));
}
// IVisualTreeHelperStatics prefix from Windows.UI.Xaml.winmd.
struct VisualTree : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE point()=0; // unused overloads
    virtual HRESULT STDMETHODCALLTYPE rect()=0;
    virtual HRESULT STDMETHODCALLTYPE pointAll()=0;
    virtual HRESULT STDMETHODCALLTYPE rectAll()=0;
    virtual HRESULT STDMETHODCALLTYPE GetChild(IDependencyObject*,int,IDependencyObject**)=0;
    virtual HRESULT STDMETHODCALLTYPE GetChildrenCount(IDependencyObject*,int*)=0;
};
struct StringRef {
    HSTRING value=nullptr;
    ~StringRef(){WindowsDeleteString(value);}
    style::View view()const{return value?WindowsGetStringRawBuffer(value,nullptr):L"";}
};
// Reconcile one frame on its UI thread after template churn.
// Diagnostics Add events can arrive without a cached parent.
template<class Visitor>
void recoverTargets(VisualTree* tree,IDependencyObject* root,style::Node parent,Visitor& visit,int depth=0){
    int count=0;
    if(depth>=48||FAILED(tree->GetChildrenCount(root,&count)))return;
    for(int i=0;i<count;++i){
        ComPtr<IDependencyObject> item;
        if(FAILED(tree->GetChild(root,i,&item))||!item)continue;
        StringRef type,name;
        ComPtr<IndicatorLayout> layout;
        if(FAILED(item->GetRuntimeClassName(&type.value)))continue;
        if(SUCCEEDED(layoutOf(item.Get(),layout)))layout->get_Name(&name.value);
        auto kind=style::canonical(type.view(),name.view());
        auto node=style::child(parent,kind,name.view());
        if(node.excluded||node.root!=parent.root)continue;
        const bool bar=parent.root==style::Root::Taskbar;
        auto action=style::match(parent,kind,name.view(),{bar,!bar,false});
        if(action!=Change::Leave)visit(item.Get());
        else recoverTargets(tree,item.Get(),node,visit,depth+1);
    }
}
enum class Mark { Off, Short, Long };
inline Mark indicatorState(IInspectable* shape){
    ComPtr<IndicatorLayout> layout;
    double width=0;
    if(FAILED(layoutOf(shape,layout))||FAILED(layout->get_Width(&width)))return Mark::Off;
    if(!(width>0)&&FAILED(layout->get_ActualWidth(&width)))return Mark::Off;
    if(width>0&&width<=8)return Mark::Short;
    return width>8&&width<=20?Mark::Long:Mark::Off;
}
inline bool accentRgb(DWORD& rgb){
    DWORD abgr=0,size=sizeof(abgr);
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
        L"AccentColorMenu",RRF_RT_REG_DWORD,nullptr,&abgr,&size)!=ERROR_SUCCESS)return false;
    rgb=((abgr&255)<<16)|(abgr&0xff00)|((abgr>>16)&255);
    return true;
}
inline HRESULT markBrush(Mark state,ComPtr<IInspectable>& out){
    if(state==Mark::Off)return S_FALSE;
    DWORD rgb=0xffffff;
    if(state==Mark::Long&&!accentRgb(rgb))return S_FALSE;
    wchar_t xml[160]{};
    swprintf(xml,160,L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='#FF%06lX'/>",rgb);
    return parse(xml,out);
}
// Native inactive strokes use a neutral dark fill. Keep transparent, accent,
// attention and progress brushes under the control of Windows.
struct IndicatorColor {BYTE a,r,g,b;};
struct IndicatorSolid : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Color(IndicatorColor*)=0;
    virtual HRESULT STDMETHODCALLTYPE put_Color(IndicatorColor)=0;
};
inline bool inactiveFill(IInspectable* fill){
    if(!fill)return false;
    IID id{};
    ComPtr<IndicatorSolid> solid;
    IndicatorColor color{};
    return SUCCEEDED(IIDFromString(L"{9d850850-66f3-48df-9a8f-824bd5e070af}",&id)) &&
           SUCCEEDED(fill->QueryInterface(id,reinterpret_cast<void**>(solid.GetAddressOf()))) &&
           SUCCEEDED(solid->get_Color(&color)) && color.a>0 &&
           color.r==color.g && color.g==color.b && color.r<160;
}
// UI-thread only. Never replace a binding or undo a later change by another owner.
class BrushOverride {
    ComPtr<IDependencyObject> element;
    ComPtr<IDependencyProperty> prop;
    ComPtr<IInspectable> prior,brush;
    bool inherited=false, indicator=false, text=false;
    ComPtr<IndicatorSolid> solid;
    Mark mark=Mark::Off;
public:
    BrushOverride()=default;
    BrushOverride(const BrushOverride&)=delete;
    BrushOverride& operator=(const BrushOverride&)=delete;
    ~BrushOverride(){restore();}
    bool owns(IInspectable* object)const{return same(element.Get(),object);}
    bool unchanged() {
        ComPtr<IInspectable> current;
        if(indicator&&element){
            // A Windows transition can temporarily animate the effective fill.
            // Transfer only our own local brush, without writing stale gray
            // between inactive and active states.
            if(FAILED(element->ReadLocalValue(prop.Get(),&current))||!same(current.Get(),brush.Get()))return false;
            auto next=indicatorState(element.Get());
            if(mark==next)return true;
            ComPtr<IInspectable> replacement;
            if(markBrush(next,replacement)!=S_OK||FAILED(element->SetValue(prop.Get(),replacement.Get())))return false;
            brush=replacement;
            mark=next;
            return true;
        }
        if(!element||FAILED(element->GetValue(prop.Get(),&current))||!same(current.Get(),brush.Get()))return false;

        // A state transition may recolor the same SolidColorBrush in place.
        IndicatorColor color{};
        return solid&&SUCCEEDED(solid->get_Color(&color))&&
               (text?(color.a==255&&color.r==255&&color.g==255&&color.b==255):color.a==0);
    }
    HRESULT restore(){
        if(!element)return S_FALSE;
        ComPtr<IInspectable> current;
        auto hr=element->ReadLocalValue(prop.Get(),&current);
        if(FAILED(hr))return hr;
        if(same(current.Get(),brush.Get())){
            hr=inherited?element->ClearValue(prop.Get()):element->SetValue(prop.Get(),prior.Get());
            if(FAILED(hr))return hr;
        } else hr=S_FALSE;
        element.Reset();solid.Reset();prop.Reset();prior.Reset();brush.Reset();
        return hr;
    }
    HRESULT apply(IInspectable* object,Change action){
        if(!object||action==Change::Leave)return S_FALSE;
        if(element)return E_UNEXPECTED;
        ComPtr<IDependencyObject> target;
        auto hr=object->QueryInterface(IID_PPV_ARGS(&target));
        if(FAILED(hr))return hr;
        hr=property(action,prop);
        if(FAILED(hr))return hr;
        hr=target->ReadLocalValue(prop.Get(),prior.ReleaseAndGetAddressOf());
        if(FAILED(hr))return hr;
        ComPtr<IDependencyPropertyStatics> dp;
        hr=factory(L"Windows.UI.Xaml.DependencyProperty",L"{49e5f28f-8259-4d5c-aae0-83d56dbb68d9}",dp);
        if(FAILED(hr))return hr;
        ComPtr<IInspectable> unset;
        hr=dp->get_UnsetValue(&unset);
        if(FAILED(hr))return hr;
        inherited=same(prior.Get(),unset.Get());
        if(!inherited && prior){
            ComPtr<IInspectable> effective;
            hr=target->GetValue(prop.Get(),&effective);
            if(FAILED(hr)||!same(effective.Get(),prior.Get()))return S_FALSE;
        }
        indicator=action==Change::WhiteIndicator;
        if(indicator){
            mark=indicatorState(object);
            if(mark==Mark::Off)return S_FALSE;
            ComPtr<IInspectable> fill;
            if(FAILED(target->GetValue(prop.Get(),&fill))||!inactiveFill(fill.Get()))return S_FALSE;
        }
        if(indicator){
            hr=markBrush(mark,brush);
            if(hr!=S_OK)return hr;
        }else hr=parse(action!=Change::TransparentFill?
            L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='#FFFFFFFF'/>":
            L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='#00000000'/>",brush);
        if(FAILED(hr))return hr;
        text=action==Change::WhiteText;
        if(!indicator){
            IID id{};
            hr=IIDFromString(L"{9d850850-66f3-48df-9a8f-824bd5e070af}",&id);
            if(FAILED(hr))return hr;
            hr=brush->QueryInterface(id,reinterpret_cast<void**>(solid.ReleaseAndGetAddressOf()));
            if(FAILED(hr))return hr;
        }
        hr=target->SetValue(prop.Get(),brush.Get());
        if(SUCCEEDED(hr))element=target;
        return hr;
    }
};
}
