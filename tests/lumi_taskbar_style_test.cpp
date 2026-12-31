#include "../src/taskbar_check.h"
#include "../native/lumi_bar_retry.h"
#include "../native/lumi_taskbar_style.h"
#include <cassert>
#include <cstdio>
using namespace lumi::style;
static void recovery(){
    lumi::shell::BarRetry state;
    assert(!state.ready(0));
    assert(!state.observe(10,20,100));
    assert(state.ready(100));
    state.exited(5,1000,900);
    assert(!state.ready(5999) && state.ready(6000));
    state.exited(5,7000,1000);
    assert(!state.ready(36999) && state.ready(37000));
    state.exited(5,38000,1000);
    assert(state.paused());
    // A missing shell, repeated notifications and unlocks must not restart the helper.
    for(unsigned t=38000;t<500000;t+=150){
        assert(!state.observe(0,0,t));
        assert(!state.observe(10,20,t));
        assert(!state.ready(t));
    }
    // Same handle reused by a new process, then new window in the same process.
    assert(state.observe(10,21,500000));
    assert(!state.paused() && !state.ready(502499) && state.ready(502500));
    state.exited(5,503000,500);
    assert(state.observe(11,21,503100));
    assert(state.failures==0 && !state.ready(505599) && state.ready(505600));
    state.exited(9,506000,400);
    assert(state.ready(506000));
    state.exited(2,507000,1000);
    assert(!state.ready(521999) && state.ready(522000));
    state.exited(8,523000,1000);
    assert(state.failures==0 && state.ready(525500));
    state.exited(5,526000,500);
    state.exited(5,532000,1000);
    state.exited(5,630000,68000);
    assert(state.failures==1 && state.ready(635000));
    state={};
    assert(!state.ready(700000));
    for(unsigned t=700000;t<750000;t+=150){
        state.observe(0,0,t);
        assert(!state.ready(t) && !state.failures);
    }
    state.observe(12,22,750000);
    state.trayReady(750000);
    for(unsigned t=750000;t<765000;t+=2500){
        state.trayReady(t);
        assert(state.ready(t));
        state.exited(5,t,0);
        assert(!state.failures && !state.ready(t+2499));
    }
    state.exited(5,765000,0);
    assert(state.failures==1);
    puts("Recovery: failure limit, backoff, unlock, conflicts, new PID/HWND and stable run passed");
}
static void diagnostics(){
    taskbar_check::Snapshot s;
    auto state=[&](const char* name){assert(std::string(s.status())==name);};
    state("inactive");
    assert(taskbar_check::StyleJson(s).find("null")!=std::string::npos);
    s.copies=2;
    state("inactive");
    s.paused=true;state("paused");
    s.paused=false;s.owner=true;state("stale");
    s.fresh=true;state("pending");
    s.fault=0x8000FFFF;state("failed");
    assert(s.describe().find(L"0x8000FFFF")!=std::wstring::npos);
    s.fault=0;s.running=true;s.white=8;state("pending");
    s.fills=2;state("active");
    s.white=0;s.nativeForeground=true;state("active");
    s.nativeForeground=false;state("pending");s.white=8;
    assert(s.applied()&&s.describe().find(L"旧组件")!=std::wstring::npos);
    s.advise=0x8000FFFF;state("partial");
    assert(s.applied());
    s.fresh=false;state("stale");
    assert(!s.applied());
    puts("Style diagnostics: loaded copies, heartbeat, pending, active, partial, failure and pause OK");
}
int main(){
    diagnostics();
    recovery();
    constexpr auto text=L"Windows.UI.Xaml.Controls.TextBlock";
    constexpr auto rect=L"Windows.UI.Xaml.Shapes.Rectangle";
    const Node bar=child({},L"Taskbar.TaskbarFrame",L"");
    const Node bg=child(child(bar,L"Taskbar.TaskbarBackground",L""),L"Grid",L"");
    const Node tray=child({},L"SystemTray.SystemTrayFrame",L"");
    const Node icon=child(tray,L"SystemTray.AdaptiveTextBlock",L"Base");
    for(int mask=0;mask<8;++mask) {
        Options o{bool(mask&1),bool(mask&2),bool(mask&4)};
        auto white=o.white&&!o.highContrast?Change::WhiteText:Change::Leave;
        auto clear=o.transparent&&!o.highContrast?Change::TransparentFill:Change::Leave;
        auto secondary=child({},canonical(L"TaskbarFrame",L""),L"");
        auto control=child(secondary,canonical(L"TaskbarBackground",L"BackgroundControl"),L"BackgroundControl");
        for(auto name:{L"BackgroundFill",L"BackgroundStroke"}){
            assert(match(bg,rect,name,o)==clear);
            assert(match(child(control,L"Grid",L""),canonical(L"Rectangle",name),name,o)==clear);
            assert(match(secondary,rect,name,o)==Change::Leave);
            assert(match(child(control,L"Popup",L""),rect,name,o)==Change::Leave);
            assert(match(child(tray,L"Taskbar.TaskbarBackground",L""),rect,name,o)==Change::Leave);
        }
        for(auto name:{L"TimeInnerTextBlock",L"DateInnerTextBlock",L"BatteryTextBlock"})
            assert(match(tray,text,name,o)==white);
        auto indicator=o.white&&!o.highContrast?Change::WhiteIndicator:Change::Leave;
        assert(match(bar,rect,L"RunningIndicator",o)==indicator);
        assert(match(tray,rect,L"RunningIndicator",o)==Change::Leave);
        assert(match(bg,rect,L"RunningIndicator",o)==Change::Leave);
        assert(match(bar,rect,L"ProgressIndicator",o)==Change::Leave);
        assert(match(bar,text,L"LabelControl",o)==white);
        assert(match(icon,text,L"InnerTextBlock",o)==white);
        auto ime=child(tray,L"SystemTray.InputIndicatorButton",L"");
        for(auto host:{icon,ime,child(tray,L"AdaptiveTextBlock",L"LanguageInnerTextBlock"),
                       child(tray,L"SystemTray.LanguageTextIconContent",L"")}){
            assert(match(child(host,L"Grid",L""),text,L"InnerTextBlock",o)==white);
            for(auto layer:{L"Underlay",L"AccentOverlay"})
                assert(match(child(host,L"SystemTray.AdaptiveTextBlock",layer),text,L"InnerTextBlock",o)==Change::Leave);
            assert(match(child(host,L"Popup",L""),text,L"InnerTextBlock",o)==Change::Leave);
        }
        assert(match(tray,text,L"LanguageInnerTextBlock",o)==white);
        assert(match(bar,text,L"LanguageInnerTextBlock",o)==Change::Leave);
        assert(match(tray,text,L"InnerTextBlock",o)==Change::Leave);
        assert(match(tray,L"Image",L"Base",o)==Change::Leave);
        assert(match({},text,L"LabelControl",o)==Change::Leave);
        for(auto n:{child(tray,L"Popup",L""),child(bar,L"MenuFlyoutPresenter",L""),
                    child(bg,L"Taskbar.TaskbarBackground",L"HoverFlyoutBackgroundControl"),
                    child(tray,L"Grid",L"NotifyIconOverflow"),child(bar,L"ToolTip",L"")}) {
            assert(match(n,text,L"TimeInnerTextBlock",o)==Change::Leave);
            assert(match(n,rect,L"RunningIndicator",o)==Change::Leave);
            assert(match(n,rect,L"BackgroundFill",o)==Change::Leave);
        }
    }
    puts("Taskbar style policy: 8 combinations passed");
}
