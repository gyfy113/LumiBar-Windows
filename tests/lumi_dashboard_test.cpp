// Compile against the Windows objects except dashboard.o, with the console CRT.
#include "../src/dashboard.cpp"
#include <cassert>
#include <cstdio>
using namespace dashboard;
static void capture(HWND w,const char* file) {
    RECT r{}; GetClientRect(w,&r);
    BITMAPINFO bi{};
    auto& h=bi.bmiHeader;
    h.biSize=sizeof(h);h.biWidth=r.right;h.biHeight=-r.bottom;
    h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
    void *pixels=nullptr;
    auto dc=CreateCompatibleDC(nullptr);
    auto bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
    assert(bmp&&pixels);
    auto old=SelectObject(dc,bmp);
    RenderDashboard(w,dc);
    GdiFlush();
    BITMAPFILEHEADER f{};f.bfType=0x4d42;f.bfOffBits=sizeof(f)+sizeof(h);
    f.bfSize=f.bfOffBits+r.right*r.bottom*4;
    FILE *fp=fopen(file,"wb");assert(fp);
    fwrite(&f,sizeof(f),1,fp);fwrite(&h,sizeof(h),1,fp);
    fwrite(pixels,4,r.right*r.bottom,fp);fclose(fp);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
}
int main(){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    i18n::Init();
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"LumiBarDashboardTest";wc.lpfnWndProc=DashboardProc;
    assert(RegisterClassW(&wc));
    HWND w=CreateWindowW(wc.lpszClassName,L"",WS_POPUP,0,0,800,600,nullptr,nullptr,wc.hInstance,nullptr);
    assert(w);g_dashWnd=w;manualSize=true;
    auto now=time(nullptr);
    const wchar_t* names[]={L"ROG Harpe Ace",L"Redmi Buds 6 青春版",L"IROK MG68 MAX",L"iKF-V11 MAX",L"炽壳 魔术师"};
    DeviceKind kinds[]={DeviceKind::Mouse,DeviceKind::Headset,DeviceKind::Keyboard,DeviceKind::Headset,DeviceKind::Gamepad};
    int pct[]={84,70,46,27,12};
    for(int i=0;i<5;++i) {
        DeviceStatus d;
        d.name=names[i];d.key=L"sample"+std::to_wstring(i);d.kind=kinds[i];d.percent=pct[i];
        d.charging=!i;d.via=!i?L"USB cable":i==1?L"Bluetooth":L"2.4 GHz receiver";
        if(i==1)d.batteries={{L"Left",70},{L"Right",77},{L"Case",-1}};
        g_devices.push_back(d);
    }
    battery_intelligence::Initialize(true);
    for(const auto& demo:battery_intelligence::GetAllChargingHistory())
        battery_intelligence::ClearChargingHistory(demo.deviceKey);
    battery_intelligence::RecordChargingSession({L"sample1",names[1],now-85000,now-81400,26,100,60,true});
    battery_intelligence::RecordChargingSession({L"sample2",names[2],now-94000,now-91600,11,46,40,false});
    auto start=g_devices[0];start.percent=41;
    battery_intelligence::ObserveDevice(start,now-1800);
    battery_intelligence::ObserveDevice(g_devices[0],now);
    auto samples=g_devices;
    battery_history::Store history;
    for(int j=16;j>=0;--j)for(int i=0;i<5;++i){
        const auto& d=samples[i];
        assert(history.Record({d.key,now-j*3600,d.percent+(i?(j*3/2):(-j*4)),d.charging}));
    }
    UpdateDevices(samples,history);
    assert(g_devices[1].batteries.size()==2);
    for(auto& d:g_devices)assert(g_store.For(d.key,now-86400,now).size()==17);
    for(int width:{1180,1161,1160,896,895,810,720,641,640,420}) {
        Navigate(0);
        SetWindowPos(w,nullptr,0,0,Ui(w,width),OverviewHeight(w,2),SWP_NOACTIVATE|SWP_NOZORDER);
        RECT client{};GetClientRect(w,&client);
        int cols=Columns(w,client.right);
        if(width==1180)capture(w,"build/native-wide.bmp");
        if(width==810)capture(w,"build/native-medium.bmp");
        if(width==420)capture(w,"build/native-narrow.bmp");
        for(int i=0;i<5;i++) {
            auto r=OverviewCard(w,i,Ui(w,60));
            assert(r.right+Rail(w)<=client.right&&r.right-r.left>=Ui(w,290));
            scrollY=std::max(0,int(r.bottom-client.bottom));
            OnClick(w,r.left+Rail(w)+10,r.top+10-scrollY);
            assert(g_selectedTab==1&&g_selectedDeviceIndex==i);
            auto period=HistoryButton(w,2);
            OnClick(w,period.left+Rail(w)+2,period.top+2);assert(historyDays==30);
            historyDays=7;
            if(width==1180&&i==1) {
                historyDays=1;
                capture(w,"build/native-detail.bmp");
                historyDays=7;
            }
            auto tab=Tab(w,0);
            OnClick(w,tab.left+3,tab.top+3);assert(g_selectedTab==0);
        }
        printf("%d: %d columns, click checks passed\n",width,cols);
    }
    SetWindowPos(w,nullptr,0,0,Ui(w,1180),Ui(w,610),SWP_NOACTIVATE|SWP_NOZORDER);
    for(int i:{2,3,4}){
        auto t=Tab(w,i);OnClick(w,t.left+5,t.top+5);assert(g_selectedTab==i);
        capture(w,i==2?"build/native-comparison.bmp":i==3?"build/native-history.bmp":"build/native-settings.bmp");
    }
    g_group=int(Group::Devices);
    g_rows.clear();
    for(int i=0;i<5;++i){
        Setting e{samples[i].name,UINT(1+i),true,true,false,i!=3,L"默认 20%"};
        e.device=samples[i];e.earlier=i>0&&i!=3;e.later=i<3;e.pinned=i==0;
        if(i==1)e.value=L"提醒 15%";
        if(i==2)e.device.asleep=true;
        if(i==4)e.device.connected=false;
        g_rows.push_back(e);
    }
    assert(!Available(g_rows[0],Quick::Earlier)&&!Available(g_rows[3],Quick::Later));
    for(int width:{1180,958,957,896,895,790,789,720,719,598,597,440,404}){
        SetWindowPos(w,nullptr,0,0,Ui(w,width),Ui(w,width==440?500:610),SWP_NOACTIVATE|SWP_NOZORDER);
        auto first=Row(w,0);
        assert(DeviceOption(w,true).right<DeviceOption(w,false).left);
        assert(DeviceOption(w,true).bottom<first.top);
        assert(Row(w,PageSize(w)-1).bottom<Pager(w,false).top);
        LONG edge=first.left;
        for(auto a:actions){
            auto b=DeviceButton(w,first,a);
            assert(b.left>=edge&&b.right<first.right&&b.top>first.top&&b.bottom<first.bottom);
            assert(DeviceHit(w,first,{(b.left+b.right)/2,(b.top+b.bottom)/2})==a);
            edge=b.right;
        }
        assert(DeviceHit(w,first,{first.left+2,first.top+2})==Quick::More);
        g_offset=0;
        if(width==1180)capture(w,"build/native-manage.bmp");
        if(width==440){assert(PageSize(w)==3);capture(w,"build/native-manage-narrow.bmp");}
        Scroll(w,100);
        assert(g_offset==std::max(0,5-PageSize(w)));
        Scroll(w,-100);
        assert(g_offset==0);
    }
    puts("Device settings: 13 widths, actions, boundaries and pagination OK");
    Navigate(3);
    SetWindowPos(w,nullptr,0,0,Ui(w,440),Ui(w,470),SWP_NOACTIVATE|SWP_NOZORDER);
    capture(w,"build/native-history-narrow.bmp");
    SetWindowPos(w,nullptr,0,0,Ui(w,1180),Ui(w,610),SWP_NOACTIVATE|SWP_NOZORDER);
    samples[1].batteries.back().percent=58;
    samples[4].levelText=L"Medium";
    samples[2].asleep=true;
    UpdateDevices(samples,history);
    assert(g_devices[1].batteries.size()==3 && !Live(g_devices[2]));
    assert(Reading(g_devices[4]).find(L'%')==std::wstring::npos);
    assert(std::wstring(DeviceState(g_devices[2]))==L"休眠");
    assert(!Low(g_devices[4]) && std::wstring(DeviceState(g_devices[4]))==L"在线");
    auto state=samples[0];
    state.percent=100;
    assert(std::wstring(DeviceState(state))==L"已充满");
    state.asleep=true;state.connected=false;
    assert(std::wstring(DeviceState(state))==L"离线");
    state.asleep=false;state.connected=true;state.charging=false;state.percent=0;
    assert(std::wstring(DeviceState(state))==L"电量低");
    state.percent=-1;
    assert(std::wstring(DeviceState(state))==L"暂无读数");
    puts("Chinese dashboard: offline, asleep, coarse, full, zero and unknown OK");
    auto& pad=samples[4];
    int last=-1;std::wstring level;
    pad.percent=100;pad.levelText=L"4/4";pad.charging=true;pad.full=false;pad.asleep=false;pad.previousPercent=-1;pad.previousLevel.clear();
    assert(std::wstring(DeviceState(pad))==L"充电中" && Reading(pad)==L"4/4");
    assert(personal::remember(pad,last,level) && last==100 && level==L"4/4");
    pad.percent=-1;pad.levelText.clear();pad.asleep=true;pad.full=true;pad.charging=true;
    assert(!personal::remember(pad,last,level));
    assert(last==100&&level==L"4/4");
    assert(!personal::showFull(pad)&&!personal::showCharging(pad));
    pad=personal::forDashboard(pad,last,level);
    assert(pad.percent==-1&&pad.previousPercent==100&&pad.previousLevel==L"4/4"&&!pad.full&&!pad.charging);
    assert(Reading(pad)==L"4/4" && Reading(pad).find(L'%')==std::wstring::npos);
    {
        auto cmp=battery_intelligence::CompareConsumption({pad},history,now,DeviceKind::Other);
        assert(cmp.size()==1 && cmp[0].rateText==L"仅有档位" && cmp[0].runtimeText==L"—");
    }
    auto& mouse=samples[0];
    mouse.key=L"rog:1A94:ms";mouse.percent=100;mouse.charging=true;
    assert(personal::directReading(mouse)&&personal::showFull(mouse)&&!personal::showCharging(mouse));
    mouse.percent=89;mouse.via=L"USB cable";
    assert(personal::showCharging(mouse)&&!personal::showFull(mouse));
    mouse.charging=false;mouse.via=L"ROG Omni Receiver";
    assert(!personal::showCharging(mouse)&&!personal::showFull(mouse));
    samples[2].percent=-1;samples[2]=personal::forDashboard(samples[2],46,L"");
    Navigate(0);UpdateDevices(samples,history);
    capture(w,"build/native-sleep.bmp");
    puts("USB, full, unplug, sleep, preserved level and last reading: OK");
    DestroyWindow(w);
}
