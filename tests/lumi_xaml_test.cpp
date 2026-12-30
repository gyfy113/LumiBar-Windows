#include "../native/lumi_xaml_brush.h"
#include <cstdio>
#include <cassert>
using namespace lumi::xaml;
struct BrushColor {BYTE a,r,g,b;};
struct SolidBrush : IInspectable {virtual HRESULT STDMETHODCALLTYPE get_Color(BrushColor*)=0;};
struct Manager : IInspectable { virtual HRESULT STDMETHODCALLTYPE InitializeForCurrentThread(IInspectable**)=0; };
#define OK(x) do { HRESULT code=(x); if(code!=S_OK){printf("%s = %08lx\n",#x,(unsigned long)code);return 2;} }while(0)
int run(){
    ComPtr<Manager> f;
    OK(factory(L"Windows.UI.Xaml.Hosting.WindowsXamlManager",L"{28258a12-7d82-505b-b210-712b04a58882}",f));
    ComPtr<IInspectable> manager;
    OK(f->InitializeForCurrentThread(&manager));
    for(auto action:{Change::WhiteText,Change::TransparentFill}){
        for(bool local:{false,true}){
            ComPtr<IInspectable> object;
            const wchar_t* line=action==Change::WhiteText?
                (local?L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Foreground='Black' Text='12:34'/>":L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Text='12:34'/>"):
                (local?L"<Rectangle xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Fill='Black'/>":L"<Rectangle xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>");
            OK(parse(line,object));
            ComPtr<IDependencyObject> e;
            OK(object.As(&e));
            ComPtr<IDependencyProperty> dp;
            OK(property(action,dp));
            ComPtr<IInspectable> before,after,restored;
            OK(e->ReadLocalValue(dp.Get(),&before));
            BrushOverride override;
            OK(override.apply(object.Get(),action));
            OK(e->ReadLocalValue(dp.Get(),&after));
            assert(!same(before.Get(),after.Get()));
            IID id{};
            OK(IIDFromString(L"{9d850850-66f3-48df-9a8f-824bd5e070af}",&id));
            ComPtr<SolidBrush> solid;
            OK(after->QueryInterface(id,reinterpret_cast<void**>(solid.GetAddressOf())));
            BrushColor color{};
            OK(solid->get_Color(&color));
            assert(action==Change::WhiteText?(color.a==255&&color.r==255&&color.g==255&&color.b==255):color.a==0);
            if(action==Change::WhiteText){
                ComPtr<IndicatorSolid> mutableBrush;
                OK(after->QueryInterface(id,reinterpret_cast<void**>(mutableBrush.GetAddressOf())));
                assert(override.unchanged());
                OK(mutableBrush->put_Color({255,0,0,0}));
                assert(!override.unchanged());
                OK(override.restore());
                OK(override.apply(object.Get(),action));
                assert(override.unchanged());
            }
            OK(override.restore());
            OK(e->ReadLocalValue(dp.Get(),&restored));
            assert(same(before.Get(),restored.Get()));
            OK(override.apply(object.Get(),action));
            OK(e->SetValue(dp.Get(),after.Get()));
            assert(override.restore()==S_FALSE);
            OK(e->ReadLocalValue(dp.Get(),&restored));
            assert(same(after.Get(),restored.Get()));
            printf("%s %s: change, restore and external replacement OK\n",action==Change::WhiteText?"foreground":"fill",local?"local":"inherited");
        }
    }
    ComPtr<IInspectable> line,accent,clear;
    OK(parse(L"<Rectangle xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Fill='#99000000' Width='6' Height='3'/>",line));
    OK(parse(L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='#FF0067C0'/>",accent));
    OK(parse(L"<SolidColorBrush xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Color='Transparent'/>",clear));
    ComPtr<IDependencyObject> shape;
    OK(line.As(&shape));
    ComPtr<IDependencyProperty> fill;
    OK(property(Change::WhiteIndicator,fill));
    ComPtr<IInspectable> before,after;
    OK(shape->GetValue(fill.Get(),&before));
    BrushOverride mark;
    OK(mark.apply(line.Get(),Change::WhiteIndicator));
    OK(shape->GetValue(fill.Get(),&after));
    IID id{};
    OK(IIDFromString(L"{9d850850-66f3-48df-9a8f-824bd5e070af}",&id));
    ComPtr<SolidBrush> white;
    OK(after->QueryInterface(id,reinterpret_cast<void**>(white.GetAddressOf())));
    BrushColor col{};OK(white->get_Color(&col));
    assert(col.a==255&&col.r==255&&col.g==255&&col.b==255);
    OK(mark.restore());
    OK(shape->GetValue(fill.Get(),&after));
    assert(same(before.Get(),after.Get()));
    OK(mark.apply(line.Get(),Change::WhiteIndicator));
    ComPtr<IndicatorLayout> layout;
    OK(layoutOf(shape.Get(),layout));
    OK(layout->put_Width(16));
    DWORD rgb=0;
    if(accentRgb(rgb)){
        for(int pass=0;pass<3;++pass){
            OK(layout->put_Width(16));
            for(int tick=0;tick<20;++tick)assert(mark.unchanged());
            OK(shape->GetValue(fill.Get(),&after));
            OK(after->QueryInterface(id,reinterpret_cast<void**>(white.ReleaseAndGetAddressOf())));
            OK(white->get_Color(&col));
            assert(col.a==255&&col.r==(rgb>>16)&&col.g==((rgb>>8)&255)&&col.b==(rgb&255));
            OK(layout->put_Width(6));
            assert(mark.unchanged());
            OK(shape->GetValue(fill.Get(),&after));
            OK(after->QueryInterface(id,reinterpret_cast<void**>(white.ReleaseAndGetAddressOf())));
            OK(white->get_Color(&col));
            assert(col.a==255&&col.r==255&&col.g==255&&col.b==255);
        }
        printf("3 focus cycles: system accent #%06lx and white OK\n",rgb);
    }
    OK(layout->put_Width(32));
    assert(!mark.unchanged());
    OK(mark.restore());
    assert(mark.apply(line.Get(),Change::WhiteIndicator)==S_FALSE);
    OK(layout->put_Width(6));
    OK(mark.apply(line.Get(),Change::WhiteIndicator));
    OK(shape->SetValue(fill.Get(),accent.Get()));
    assert(!mark.unchanged()&&mark.restore()==S_FALSE);
    assert(mark.apply(line.Get(),Change::WhiteIndicator)==S_FALSE);
    OK(shape->GetValue(fill.Get(),&after));assert(same(accent.Get(),after.Get()));
    OK(shape->SetValue(fill.Get(),clear.Get()));
    assert(mark.apply(line.Get(),Change::WhiteIndicator)==S_FALSE);
    puts("Running indicator: white, 6 to 16 to 6 DIPs, restore, switch to accent, transparent OK");
    return 0;
}
int main(){
    HRESULT hr=RoInitialize(RO_INIT_SINGLETHREADED);
    if(FAILED(hr))return 1;
    int code=run();
    RoUninitialize();
    return code;
}
