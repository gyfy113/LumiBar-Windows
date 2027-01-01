#include "../src/widget.cpp"
#include "../src/card_color.h"
#include <cassert>
#include <cstdio>
#include "../src/personal_ui.h"
#include "../src/personal_devices.h"
#include <set>
static void TestFiveDevices(){
    std::vector<WidgetItem> input(5);
    int levels[]={83,12,55,4,45};
    DeviceKind kinds[]={DeviceKind::Mouse,DeviceKind::Keyboard,DeviceKind::Headset,DeviceKind::Headset,DeviceKind::Gamepad};
    for(int i=0;i<5;++i){
        auto& d=input[i];
        d.deviceId=101+i;
        d.name=i==2||i==3?L"Headset":L"Device";
        d.kind=kinds[i];d.percent=levels[i];d.earbud=i==2;
        d.charging=i==3;
        d.priority=personal::rank(d.percent,false,d.charging,false,i==0);
    }
    g_limit=2;
    ArrangeDevices(input);
    assert(g_items[0].deviceId==102&&g_items[1].deviceId==104&&g_items[2].deviceId==101);
    auto visible=[](const std::wstring& screen){
        int w=0,h=0;
        auto pieces=Layout(Px(1400),Px(48),w,h,screen);
        std::set<UINT> ids;
        for(auto& p:pieces)if(p.item>=0&&p.item<(int)g_items.size()&&!g_items[p.item].clickId)
            ids.insert(g_items[p.item].deviceId);
        return ids;
    };
    std::set<UINT> visited;
    for(int i=0;i<5;++i){
        auto ids=visible(L"");
        assert(ids.size()==2&&ids.count(g_items[0].deviceId)&&ids.count(g_items[1].deviceId));
        visited.insert(g_items[0].deviceId);
        assert(!ScrollDevices(-40,L"")&&!ScrollDevices(-40,L"")&&ScrollDevices(-40,L""));
    }
    assert(visited.size()==5&&g_items[0].deviceId==102);
    assert(ScrollDevices(120,L"")&&g_items[0].deviceId==103);
    assert(g_items[0].earbud&&g_items[1].deviceId==102);
    // An asynchronous refresh changes priority, order and the displayed value.
    auto refreshed=input;
    refreshed[2].percent=10;refreshed[2].priority=10;
    refreshed[4].priority=2;
    std::reverse(refreshed.begin(),refreshed.end());
    ArrangeDevices(refreshed,0);
    assert(g_items[0].deviceId==103&&g_items[0].percent==10);
    assert(g_items[1].deviceId==102);
    for(size_t i=0;i<g_items.size();++i)
        assert(g_items[i].deviceId==refreshed[g_sourceIndex[i]].deviceId);
    // Deliver a real window message to an isolated, invisible target.
    HWND sink=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(sink);
    g_notify=g_wnd=sink;g_clickMsg=WM_APP+3;
    g_itemRects={{0,0,20,40},{20,0,40,40}};
    WidgetProc(sink,WM_LBUTTONUP,0,MAKELPARAM(5,5));
    MSG msg{};
    assert(PeekMessageW(&msg,sink,g_clickMsg,g_clickMsg,PM_REMOVE));
    assert(msg.lParam==103&&msg.wParam==WPARAM(g_sourceIndex[0]+1));
    DestroyWindow(sink);g_notify=g_wnd=nullptr;g_itemRects.clear();
    auto awake=refreshed;
    personal::SleepClock clock;
    clock.observe(true,1000);
    assert(!clock.tick(30999)&&clock.tick(31000));
    awake.erase(std::remove_if(awake.begin(),awake.end(),[](const auto& d){return d.deviceId==103;}),awake.end());
    ArrangeDevices(awake,1);
    assert(g_items.size()==4&&g_items[1].deviceId==102);
    clock.observe(false,32000);assert(!clock.expired);
    ArrangeDevices(refreshed,1);
    assert(g_items.size()==5&&g_items[1].deviceId==102);
    RestoreDeviceOrder();
    assert(!g_manualOrder&&g_items[0].deviceId==105&&g_items[1].deviceId==103);
    // A monitor-specific exclusion never consumes a scroll step. Mic stays put.
    input[1].hiddenOn={L"screen2"};
    WidgetItem mic;mic.clickId=65536;
    input.push_back(mic);
    ArrangeDevices(input);
    visited.clear();
    for(int i=0;i<4;++i){
        assert(g_items[5].clickId==65536&&g_items[0].deviceId==102);
        auto ids=visible(L"screen2");
        assert(ids.size()==2&&!ids.count(102));
        visited.insert(g_items[1].deviceId);
        assert(ScrollDevices(-120,L"screen2"));
    }
    assert(visited.size()==4);
    ArrangeDevices({input[0]});
    assert(!g_manualOrder&&!ScrollDevices(-120,L"")&&visible(L"").size()==1);
    ArrangeDevices({});
    assert(!ScrollDevices(120,L"")&&g_items.empty());
    // Every input permutation, with each of the five devices removed in turn.
    input.pop_back();
    input[1].hiddenOn.clear();
    std::vector<int> seq{0,1,2,3,4};
    int checks=0;
    do{
        for(int drop=0;drop<5;++drop){
            g_manualOrder=false;
            ArrangeDevices(input);
            assert(ScrollDevices(-240,L""));
            const UINT focus=g_items[1].deviceId;
            std::vector<WidgetItem> next;
            for(int k:seq)if(k!=drop)next.push_back(input[k]);
            ArrangeDevices(next,1);
            if(focus!=input[drop].deviceId)assert(g_items[1].deviceId==focus);
            std::set<UINT> keys;
            for(size_t k=0;k<next.size();++k){
                assert(g_items[k].deviceId==next.at(g_sourceIndex[k]).deviceId);
                keys.insert(g_items[k].deviceId);
            }
            assert(keys.size()==4&&!keys.count(input[drop].deviceId));
            ArrangeDevices(input,1);
            RestoreDeviceOrder();
            assert(g_items[0].deviceId==102&&g_items[1].deviceId==104);
            ++checks;
        }
    }while(std::next_permutation(seq.begin(),seq.end()));
    assert(checks==600);
    puts("120 input orders x 5 detach/reattach scenarios OK");
    // Cable and receiver must not consume two slots in the five-device list.
    DeviceStatus kb,usb;
    kb.key=L"rongyuan:3151:5038:kb";kb.name=L"2.4G Wireless Keyboard";kb.percent=12;
    usb.key=L"vgn:3151:502F:rongyuan";usb.name=L"IROK MG68 MAX";usb.percent=14;usb.charging=true;
    std::vector<DeviceStatus> devices{kb,usb};
    for(auto key:{L"mouse",L"earbuds",L"headset",L"pad"}){
        DeviceStatus d;d.key=key;devices.push_back(d);
    }
    PersonalDevices(devices);
    auto merged=DedupeByKey(devices);
    assert(merged.size()==5&&merged[0].charging&&merged[0].percent==14);
    puts("Five-device layout, wheel, ID click, sleep, wake, USB dedupe, mic and per-monitor filtering OK");
}

static void TestTrayChevron() {
    // Early logon: the legacy window remains at the origin with no area.
    const RECT primary{0,1380,2560,1440};
    RECT empty{0,1380,0,1380};
    Span icons{};
    icons.bounds = primary;
    icons.sampled = 100;
    assert(!IncludeTrayIcons(empty, primary, false, icons, 101));
    icons.hasClock = true;
    icons.clockLeft = 2255;
    icons.clockRight = 2560;
    assert(!IncludeTrayIcons(empty, primary, false, icons, 10101));
    assert(IsRectEmpty(&empty));
    assert(IncludeTrayIcons(empty, primary, false, icons, 101));
    assert(empty.left == 2255 && empty.right == 2560 && !IsRectEmpty(&empty));
    empty = {};
    icons.rtl = true;
    icons.clockLeft = 0;
    icons.clockRight = 305;
    assert(IncludeTrayIcons(empty, primary, true, icons, 101) && empty.right == 305);

    const RECT bar{0,1528,2560,1600};
    Span s{};
    s.bounds = bar;
    s.sampled = 100;
    s.hasClock = true;
    s.clockLeft = 2127;
    s.clockRight = 2560;
    // 144 DPI, 46 px widget, 3 px gap. Simulate a one-button lag at login.
    RECT tray{2175,1528,2560,1600};
    assert(IncludeTrayIcons(tray, bar, false, s, 101));
    assert(IncludeTrayIcons(tray, bar, false, s, 99));
    assert(tray.left - 46 - 3 == 2078);
    tray.left = 2128; // steady-state HWND rounds one pixel inward
    assert(IncludeTrayIcons(tray, bar, false, s, 110) && tray.left == 2127);
    tray.left = 2079; // Explorer has already added another icon
    assert(IncludeTrayIcons(tray, bar, false, s, 120) && tray.left == 2079);
    tray.left = 2175;
    assert(!IncludeTrayIcons(tray, bar, false, s, 10101));
    assert(!IncludeTrayIcons(tray, bar, true, s, 120));
    s.bounds.top++;
    assert(!IncludeTrayIcons(tray, bar, false, s, 120));
    s.bounds = bar;
    s.hasClock = false;
    assert(!IncludeTrayIcons(tray, bar, false, s, 120) && tray.left == 2175);
    s.hasClock = s.rtl = true;
    s.clockLeft = 0;
    s.clockRight = 433;
    tray = {0,1528,385,1600};
    assert(IncludeTrayIcons(tray, bar, true, s, 120) && tray.right == 433);
}

static void TestTrayRefresh() {
    // No Explorer access: use a message-only window to verify event filtering and coalescing.
    HWND sink = CreateWindowW(L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    assert(sink);
    g_nativeTray = g_wnd = sink;
    MSG msg{};
    TrayLocationEvent(nullptr, EVENT_OBJECT_LOCATIONCHANGE, sink, OBJID_CLIENT, CHILDID_SELF, 0, 0);
    assert(!g_trayQueued);
    for (int i = 0; i < 3; ++i)
        TrayLocationEvent(nullptr, EVENT_OBJECT_LOCATIONCHANGE, sink, OBJID_WINDOW, CHILDID_SELF, 0, 0);
    assert(g_trayQueued && PeekMessageW(&msg, sink, kTrayMoved, kTrayMoved, PM_REMOVE));
    assert(!PeekMessageW(&msg, sink, kTrayMoved, kTrayMoved, PM_REMOVE));
    g_nativeTray = g_wnd = nullptr;
    WidgetProc(sink, kTrayMoved, 0, 0);
    assert(!g_trayQueued);
    DestroyWindow(sink);

    for (bool rtl : {false, true}) {
        auto tray = [rtl](int shift) {
            return rtl ? RECT{0,0,400-shift,48} : RECT{600+shift,0,1000,48};
        };
        TrayRefresh refresh;
        const RECT old = tray(0);
        assert(!refresh.request(old,old,old,rtl,4,1));
        assert(!refresh.request(tray(4),old,old,rtl,4,2));
        assert(refresh.request(tray(48),old,old,rtl,4,3));
        assert(!refresh.request(tray(60),old,old,rtl,4,502));
        assert(refresh.pending && refresh.request(tray(60),old,old,rtl,4,503));
        assert(!refresh.request(tray(60),old,old,rtl,4,1503)); // persistent offset
        assert(!refresh.request(tray(120),tray(120),old,rtl,4,1504)); // fresh cache
        assert(!refresh.request(tray(96),old,tray(120),rtl,4,1505)); // expansion
    }
}

int main(){
 TestTrayRefresh();
 TestTrayChevron();
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 g_taskbar=FindWindowW(L"Shell_TrayWnd",nullptr);
 g_style=widget::Style::CompactPercent;g_showPercentSign=false;
 TestFiveDevices();
 {
    g_animateCharging=true;
    WidgetItem charging,normal;
    charging.kind=DeviceKind::Mouse;charging.charging=true;charging.percent=81;
    normal.kind=DeviceKind::Keyboard;normal.percent=60;
    int width=0,height=0;
    auto active=[&](const std::wstring& monitor=L""){
        return NeedsAnimation(Layout(Px(1400),Px(48),width,height,monitor));
    };
    g_limit=2;
    g_items={normal,normal,charging};
    assert(!active());
    g_items[0].hiddenOn={L"screen2"};
    assert(active(L"screen2")&&!active());
    g_items={charging,normal};
    assert(active());
    g_style=widget::Style::Ring;
    assert(!active());
    g_style=widget::Style::CompactPercent;
    g_items[0].full=true;
    assert(!active());
    g_items[0].full=false;
    g_animateCharging=false;
    assert(!active());
    HWND sink=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(sink);
    bool running=false;
    SyncAnimation(sink,running,true);assert(running);
    SyncAnimation(sink,running,true);assert(running);
    SyncAnimation(sink,running,false);assert(!running);
    assert(!KillTimer(sink,kChargeTimer));
    DestroyWindow(sink);
    puts("Charging timer: hidden slot, per-monitor, ring, full, disabled and start/stop OK");
 }
 WidgetItem ear,mouse;ear.earbud=true; ear.kind=DeviceKind::Headset; ear.percent=80;
 mouse.kind=DeviceKind::Mouse; mouse.percent=91; mouse.charging=true;
 Mask ref; int offset=0;
 for(int n:{1,2}){
  g_items=n==1?std::vector<WidgetItem>{ear}:std::vector<WidgetItem>{mouse,ear};
  int w=0,h=0;
  auto v=Layout(Px(1400),Px(48),w,h,L"");
  for(auto &p:v)if(p.item==n-1 && p.anchor<0){
   printf("%d devices: %d x %d at y=%d\n",n,p.m.w,p.m.h,p.py);
   if(p.py<Px(24)){
    if(n==1){ref=p.m;offset=p.py;}
    else {assert(ref.a==p.m.a);printf("offset diff %d\n",p.py-offset);}
   }
  }
 }
 using card_color::rgb;
 for(int n=0;n<=100;n++){
   assert(rgb(n,false,false)==(n<16?0xBF2D37:n<31?0xE87519:n<51?0xDAA408:0x0C9371));
   assert(rgb(n,true,false)==0x1C68C8);
 }
 assert(rgb(100,true,true)==0x0C9371);
}
