#include "dashboard.h"
#include "personal_reading.h"
#include "card_color.h"
#include "battery_intelligence.h"
#include "battery_history.h"
#include "brands.h"
#include "alert_rules.h"
#include "device_aliases.h"
#include "i18n.h"

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <vector>
#include <string>

namespace widget { void DeviceTile(HDC,const DeviceStatus&,int,int,int,COLORREF,COLORREF); }
namespace dashboard {
namespace {

const wchar_t kDashboardClass[] = L"LumiBarDashboardWindow";
HWND g_dashWnd = nullptr;

int g_selectedTab = 0; // 0: Overview, 1: Details, 2: Comparison, 3: Charging History
int g_selectedDeviceIndex = 0;
DeviceKind g_filterKind = DeviceKind::Other;

std::vector<DeviceStatus> g_devices;
battery_history::Store g_store;

// Theme palette (matching battery_history.cpp)
struct Palette {
    COLORREF bg, panel, card, border, grid, text, muted, blue, green, red, orange, activeTab, btnBg;
};
constexpr Palette kDark = {
    RGB(14, 18, 28), RGB(22, 30, 46), RGB(28, 38, 58), RGB(48, 64, 88), RGB(40, 52, 72),
    RGB(235, 242, 252), RGB(160, 178, 200), RGB(80, 160, 255), RGB(50, 210, 150),
    RGB(255, 110, 125), RGB(255, 170, 50), RGB(36, 52, 78), RGB(30, 42, 64)
};
constexpr Palette kLight = {
    RGB(245,246,248), RGB(255,255,255), RGB(255,255,255), RGB(232,233,236), RGB(237,240,242),
    RGB(32,38,45), RGB(99,109,119), RGB(0,120,212), RGB(12,147,113),
    RGB(191,45,55), RGB(232,117,25), RGB(245,246,248), RGB(255,255,255)
};

bool g_light = false;
const Palette& P() { return g_light ? kLight : kDark; }

HFONT g_fontRegular = nullptr;
HFONT g_fontBold = nullptr;
HFONT g_fontTitle = nullptr;
HFONT g_fontIcon=nullptr;
bool manualSize=false;
int scrollY=0,maxScroll=0,wheelDelta=0;
HFONT g_fontValue = nullptr;
HFONT g_fontSmall = nullptr;

int Ui(HWND w, int logical) {
    UINT dpi = w ? GetDpiForWindow(w) : 96;
    return MulDiv(logical, dpi ? static_cast<int>(dpi) : 96, 96);
}

void ApplyTheme(HWND w) {
    g_light = true;
    HMODULE lib = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return;
    using AttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    auto fn = reinterpret_cast<AttributeFn>(GetProcAddress(lib, "DwmSetWindowAttribute"));
    if (fn) {
        COLORREF caption=P().panel;
        fn(w,35,&caption,sizeof(caption));
        BOOL dark = !g_light;
        if (FAILED(fn(w, 20, &dark, sizeof(dark)))) fn(w, 19, &dark, sizeof(dark));
    }
    FreeLibrary(lib);
}

HFONT CreateFontScaled(HWND w, int points, int weight) {
    int dpi = GetDpiForWindow(w);
    return CreateFontW(-MulDiv(points, dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void RoundedRect(HDC dc, const RECT& r, COLORREF fill, COLORREF outline, int radius = 10) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void Text(HDC dc, const std::wstring& str, RECT r, COLORREF color, UINT flags = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS) {
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, str.c_str(), static_cast<int>(str.size()), &r, flags | DT_NOPREFIX);
}

// Sparkline helper: draws a compact battery history sparkline inside rect
void DrawSparkline(HDC dc, const RECT& rect, const std::vector<battery_history::Sample>& samples, COLORREF color) {
    if (samples.empty()) return;
    int w = rect.right - rect.left;
    int h = rect.bottom - rect.top;
    if (w <= 10 || h <= 10) return;

    if(samples.size()==1) {
        int x=rect.right-3,y=rect.bottom-samples.front().percent*h/100;
        RoundedRect(dc,{x-3,y-3,x+3,y+3},color,color,6);
        return;
    }
    HPEN pen = CreatePen(PS_SOLID, 2, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);

    size_t count = samples.size();
    for (size_t i = 1; i < count; ++i) {
        int x1 = rect.left + static_cast<int>((i - 1) * w / (count - 1));
        int y1 = rect.bottom - static_cast<int>(samples[i - 1].percent * h / 100);
        int x2 = rect.left + static_cast<int>(i * w / (count - 1));
        int y2 = rect.bottom - static_cast<int>(samples[i].percent * h / 100);
        y1 = std::clamp(y1, static_cast<int>(rect.top), static_cast<int>(rect.bottom));
        y2 = std::clamp(y2, static_cast<int>(rect.top), static_cast<int>(rect.bottom));
        if(samples[i].breakBefore||samples[i].timestamp-samples[i-1].timestamp>14400)continue;
        MoveToEx(dc, x1, y1, nullptr);
        LineTo(dc, x2, y2);
    }
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// Draw a battery progress bar
void DrawProgressBar(HDC dc, const RECT& r, int percent, COLORREF barColor, COLORREF trackColor) {
    RoundedRect(dc, r, trackColor, trackColor, 6);
    if (percent > 0) {
        int totalW = static_cast<int>(r.right - r.left);
        int fillW = std::clamp(totalW * percent / 100, 4, totalW);
        RECT fillRect{ r.left, r.top, r.left + fillW, r.bottom };
        RoundedRect(dc, fillRect, barColor, barColor, 6);
    }
}

std::wstring KindToString(DeviceKind k) {
    switch (k) {
        case DeviceKind::Mouse: return L"鼠标";
        case DeviceKind::Headset: return L"耳机";
        case DeviceKind::Keyboard: return L"键盘";
        case DeviceKind::Gamepad: return L"手柄";
        case DeviceKind::Phone: return L"手机";
        case DeviceKind::Microphone: return L"麦克风";
        default: return L"设备";
    }
}

// ---------------- Paint View Tabs ----------------

std::wstring ComponentName(const std::wstring& name) {
    return name==L"Left"?L"左耳":name==L"Right"?L"右耳":name==L"Case"?L"充电仓":name;
}
int Rail(HWND w) {
    RECT r{}; GetClientRect(w,&r);
    return r.right>=Ui(w,896) ? Ui(w,168) : 0;
}
int Columns(HWND w,int width) {
    int target=width>Ui(w,1160)?3:width>Ui(w,640)?2:1;
    return std::clamp(target,1,std::max(1,(int)g_devices.size()));
}
bool Narrow(HWND w) {
    RECT r{}; GetClientRect(w,&r);
    return r.right-Rail(w)<Ui(w,720);
}
constexpr int cardHeight=184;
int OverviewHeight(HWND w,int rows) {
    return Ui(w,60)+Ui(w,14)+std::max(2,rows)*(Ui(w,cardHeight)+Ui(w,14));
}
RECT OverviewCard(HWND w,int index,int top) {
    RECT client{};GetClientRect(w,&client);
    const int pad=Ui(w,14),cols=Columns(w,client.right);
    const int width=(client.right-Rail(w)-pad)/cols-pad;
    int x=pad+(index%cols)*(width+pad);
    int y=top+pad+(index/cols)*(Ui(w,cardHeight)+pad);
    return {x,y,x+width,y+Ui(w,cardHeight)};
}
bool Live(const DeviceStatus& d) {return d.connected && !d.asleep;}
bool Powered(const DeviceStatus& d) {return personal::showCharging(d);}
bool Low(const DeviceStatus& d) {
    return Live(d)&&!d.full&&!d.charging&&d.levelText.empty()&&d.percent>=0&&d.percent<=15;
}
const wchar_t* DeviceState(const DeviceStatus& d){
    if(!d.connected)return L"离线";
    if(d.asleep)return L"休眠";
    if(personal::showFull(d))return L"已充满";
    if(Powered(d))return L"充电中";
    if(Low(d))return L"电量低";
    return personal::current(d)||!d.levelText.empty()?L"在线":L"暂无读数";
}
std::wstring Reading(const DeviceStatus& d) {
    if(d.previousPercent>=0)
        return d.previousLevel.empty()?std::to_wstring(d.previousPercent)+L"%":T(d.previousLevel);
    if(!d.levelText.empty()) return T(d.levelText);
    return d.percent>=0 && d.percent<=100 ? std::to_wstring(d.percent)+L"%" : L"—";
}
std::wstring Link(const DeviceStatus& d) {
    if(d.via==L"Bluetooth") return L"蓝牙";
    if(d.via==L"ROG Omni Receiver"||d.via==L"2.4 GHz receiver") return L"2.4G";
    if(d.via==L"USB cable") return L"USB";
    return T(d.via);
}
int MinWindowHeight(HWND w) {
    RECT frame{0,0,Ui(w,420),OverviewHeight(w,2)};
    AdjustWindowRectExForDpi(&frame,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_APPWINDOW,GetDpiForWindow(w));
    MONITORINFO mi{sizeof(mi)};
    if(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi))
        return std::min<int>(frame.bottom-frame.top,mi.rcWork.bottom-mi.rcWork.top-24);
    return frame.bottom-frame.top;
}
void FitHeight(HWND w) {
    if (!w || manualSize || IsZoomed(w) || IsIconic(w)) return;
    RECT r{},client{};GetWindowRect(w,&r);GetClientRect(w,&client);
    int cols=Columns(w,client.right);
    int rows=std::max(1,((int)g_devices.size()+cols-1)/cols);
    int target=(g_selectedTab==0 ? OverviewHeight(w,rows) : Ui(w,650))+r.bottom-r.top-client.bottom;
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&mi);
    target=std::min<int>(target,mi.rcWork.bottom-mi.rcWork.top-24);
    int y=std::max<int>(mi.rcWork.top,std::min<int>(r.top,mi.rcWork.bottom-target));
    if (target!=r.bottom-r.top || y!=r.top)
        SetWindowPos(w,nullptr,r.left,y,r.right-r.left,target,SWP_NOACTIVATE|SWP_NOZORDER);
}
void PaintOverview(HWND w, HDC dc, const RECT& area, int64_t now) {
    if (g_devices.empty()) {
        RECT r = area;
        SelectObject(dc, g_fontRegular);
        Text(dc, T(L"No devices connected or previously detected."), r, P().muted, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        return;
    }

    for(size_t i=0;i<g_devices.size();++i) {
        const auto& d=g_devices[i];
        RECT r=OverviewCard(w,(int)i,area.top);
        if(r.top>=area.bottom) break;
        if(r.bottom<=Ui(w,60)) continue;
        RoundedRect(dc,r,P().panel,P().border,Ui(w,23));
        auto x=[&](int v){return r.left+Ui(w,v);};
        auto y=[&](int v){return r.top+Ui(w,v);};
        int right=r.right-Ui(w,18);
        const COLORREF neutral=RGB(241,244,245);
        RoundedRect(dc,{x(18),y(16),x(60),y(58)},neutral,neutral,Ui(w,20));
        widget::DeviceTile(dc,d,x(39),y(37),Ui(w,21),RGB(51,65,75),neutral);
        SelectObject(dc,g_fontBold);
        auto title=d.name==L"ROG Harpe Ace Aim Lab Edition"?L"ROG Harpe Ace":d.name;
        Text(dc,title,{x(72),y(14),right,y(37)},P().text);
        bool valid=d.percent>=0&&d.percent<=100;
        unsigned fill=card_color::rgb(d.percent,Powered(d),d.full||(d.levelText.empty()&&d.percent==100));
        COLORREF tone=Live(d)&&valid?RGB(fill>>16,(fill>>8)&255,fill&255):RGB(148,156,165);
        std::wstring status=DeviceState(d);
        auto via=Link(d);
        if(!via.empty())status+=L"   ·   "+via;
        SelectObject(dc,g_fontSmall);
        RoundedRect(dc,{x(73),y(43),x(80),y(50)},tone,tone,Ui(w,7));
        Text(dc,status,{x(87),y(36),right,y(57)},P().muted);
        SelectObject(dc,g_fontValue);
        Text(dc,Reading(d),{x(18),y(65),x(151),y(111)},personal::current(d)?P().text:P().muted);
        auto samples=g_store.For(d.key,now-7*86400,now);
        if(!d.levelText.empty()||!d.previousLevel.empty())samples.clear();
        DrawSparkline(dc,{std::max<int>(x(155),right-Ui(w,116)),y(74),right,y(106)},samples,tone);
        DrawProgressBar(dc,{x(18),y(116),right,y(122)},d.previousPercent>=0?d.previousPercent:valid?d.percent:0,d.previousPercent>=0?P().muted:tone,P().grid);
        RoundedRect(dc,{x(18),y(138),right,y(138)+1},P().grid,P().grid,0);
        std::wstring info;
        if(d.previousPercent>=0)info=L"上次记录 · 等待新读数";
        else if(!Live(d))info=valid?L"上次记录 · 暂停更新":L"等待重新连接";
        else for(auto& b:d.batteries) {
            if(b.percent<0||b.percent>100)continue;
            if(!info.empty()) info+=L"   ";
            info+=ComponentName(b.name)+L" "+std::to_wstring(b.percent)+L"%";
            if(b.charging&&!b.full)info+=L" ⚡";
        }
        if(info.empty()) {
            if(!valid)info=L"等待设备上报电量";
            else if(!d.levelText.empty())info=Powered(d)?L"正在充电":L"设备仅上报电量档位";
            else if(Powered(d))info=L"正在充电";
            else if(Low(d))info=L"建议尽快充电";
            else if(d.full||d.percent==100)info=L"电量已满";
            else {
                auto drain=battery_intelligence::CalculateDrainRate(d.key,d.name,samples,d.percent,d.charging,now);
                if(drain.hasData&&drain.hoursRemaining>=1)
                    info=L"预计剩余 "+std::to_wstring((int)std::round(drain.hoursRemaining))+L" 小时";
                else info=KindToString(d.kind)+L"   ·   "+std::to_wstring(samples.size())+L" 条近期记录";
            }
        }
        SelectObject(dc,g_fontSmall);
        Text(dc,info,{x(18),y(143),right-Ui(w,51),y(178)},P().muted);
        Text(dc,L"详情  ›",{right-Ui(w,50),y(143),right,y(178)},P().muted,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
    }
}

int historyDays=7;
const int periods[]={1,7,30};
RECT HistoryButton(HWND w,int index) {
    RECT client{};GetClientRect(w,&client);
    client.right-=Rail(w);
    int x=Ui(w,30)+index*Ui(w,69);
    int y=Ui(w,60)+Ui(w,18)+Ui(w,112)+Ui(w,10)-scrollY;
    if(index==3) return {client.right-Ui(w,122),y,client.right-Ui(w,29),y+Ui(w,28)};
    return {x,y,x+Ui(w,64),y+Ui(w,28)};
}
void HistoryPanel(HWND w,HDC dc,RECT box,const DeviceStatus& d,int64_t now) {
    const int64_t span=86400LL*historyDays;
    auto points=g_store.For(d.key,now-span,now);
    if(!d.levelText.empty()||!d.previousLevel.empty())points.clear();
    auto summary=battery_history::Summarize(points);
    RoundedRect(dc,box,P().panel,P().border,Ui(w,12));
    const UINT center=DT_SINGLELINE|DT_CENTER|DT_VCENTER;
    SelectObject(dc,g_fontSmall);
    const wchar_t* labels[]={L"24 小时",L"7 天",L"30 天",L"清除历史"};
    for(int i=0;i<4;i++) {
        RECT b=HistoryButton(w,i);
        bool active=i<3 && historyDays==periods[i];
        if(i!=3) RoundedRect(dc,b,active?P().activeTab:P().panel,active?P().activeTab:P().border,Ui(w,8));
        Text(dc,labels[i],b,i==3?P().red:active?P().blue:P().text,center);
    }
    auto pct=[](int n)->std::wstring {return n<0?L"—":std::to_wstring(n)+L"%";};
    int change=summary.last-summary.first;
    std::wstring delta=summary.count<2?L"—":(change>0?L"+":L"")+std::to_wstring(change);
    const wchar_t* names[]={L"上次记录",L"最低",L"最高",L"变化百分点",L"记录数"};
    std::wstring values[]={pct(summary.last),pct(summary.lowest),pct(summary.highest),delta,std::to_wstring(summary.count)};
    for(int i=0;i<5;i++) {
        int x=box.left+(box.right-box.left)*i/5,end=box.left+(box.right-box.left)*(i+1)/5;
        SelectObject(dc,g_fontSmall);
        Text(dc,names[i],{x,box.top+Ui(w,46),end,box.top+Ui(w,65)},P().muted,center);
        SelectObject(dc,g_fontBold);
        Text(dc,values[i],{x,box.top+Ui(w,64),end,box.top+Ui(w,86)},i==0?P().blue:P().text,center);
    }
    RECT plot{box.left+Ui(w,50),box.top+Ui(w,100),box.right-Ui(w,22),box.top+Ui(w,210)};
    SelectObject(dc,g_fontSmall);
    HPEN grid=CreatePen(PS_SOLID,1,P().grid),normal=CreatePen(PS_SOLID,Ui(w,2),P().blue),
         rise=CreatePen(PS_SOLID,Ui(w,2),P().green);
    HGDIOBJ old=SelectObject(dc,grid);
    for(int i=0;i<=4;i++) {
        int y=plot.top+(plot.bottom-plot.top)*i/4;
        int x=plot.left+(plot.right-plot.left)*i/4;
        Text(dc,pct(100-i*25),{box.left,y-Ui(w,10),plot.left-Ui(w,6),y+Ui(w,10)},P().muted,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);
        MoveToEx(dc,plot.left,y,nullptr);LineTo(dc,plot.right,y);
        MoveToEx(dc,x,plot.top,nullptr);LineTo(dc,x,plot.bottom);
    }
    int px=0,py=0;
    for(size_t i=0;i<points.size();i++) {
        const auto& p=points[i];
        int x=plot.left+int((plot.right-plot.left)*(p.timestamp-now+span)/span);
        int y=plot.bottom-(plot.bottom-plot.top)*p.percent/100;
        bool join=i && !p.breakBefore && p.timestamp>points[i-1].timestamp && p.timestamp-points[i-1].timestamp<=14400 &&
                  std::abs(p.percent-points[i-1].percent)<=25;
        bool up=join && p.percent>points[i-1].percent;
        if(join) {
            SelectObject(dc,up?rise:normal);
            MoveToEx(dc,px,py,nullptr);LineTo(dc,x,y);
        }
        if (!join || i+1==points.size()) {
            int radius=Ui(w,2);
            COLORREF color=up?P().green:P().blue;
            RoundedRect(dc,{x-radius,y-radius,x+radius,y+radius},color,color,radius*2);
        }
        px=x;py=y;
    }
    SelectObject(dc,old);DeleteObject(grid);DeleteObject(normal);DeleteObject(rise);
    if(points.empty()) Text(dc,L"这段时间没有电量记录",plot,P().muted,center);
    Text(dc,historyDays==1?L"24 小时前":std::to_wstring(historyDays)+L" 天前",
         {plot.left,plot.bottom+Ui(w,4),plot.right,plot.bottom+Ui(w,26)},P().muted);
    Text(dc,L"现在",{plot.left,plot.bottom+Ui(w,4),plot.right,plot.bottom+Ui(w,26)},P().muted,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
    std::wstring remaining=battery_history::TimeToEmpty(d.key);
    if(personal::showFull(d)) remaining=L"已充满";
    else if(!personal::current(d)) remaining=L"暂无实时读数";
    else if(!d.levelText.empty()) remaining=L"仅有档位，无法估算";
    else if(d.charging) remaining=L"充电中，暂停估算";
    else if(remaining.empty()) remaining=L"数据不足";
    Text(dc,L"预计剩余续航  "+remaining,{box.left+Ui(w,14),box.bottom-Ui(w,35),box.right-Ui(w,12),box.bottom-Ui(w,6)},P().muted);
    if(!Narrow(w)) Text(dc,L"蓝色为电量记录，绿色为电量上升",{box.left,box.bottom-Ui(w,35),box.right-Ui(w,14),box.bottom-Ui(w,6)},
                           P().muted,DT_SINGLELINE|DT_RIGHT|DT_VCENTER);
}
RECT DevicePicker(HWND w) {
    RECT r{};GetClientRect(w,&r);
    int right=r.right-Rail(w)-Ui(w,34), y=Ui(w,60)+Ui(w,18)+Ui(w,58)-scrollY;
    return {right-Ui(w,86),y,right,y+Ui(w,28)};
}
void PaintDetails(HWND w, HDC dc, const RECT& area, int64_t now) {
    if (g_devices.empty() || g_selectedDeviceIndex >= static_cast<int>(g_devices.size())) {
        RECT r = area;
        SelectObject(dc, g_fontRegular);
        Text(dc, T(L"No device selected."), r, P().muted, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        return;
    }

    const auto& d = g_devices[g_selectedDeviceIndex];
    auto samples = g_store.For(d.key, now - 86400 * 30, now);
    auto drain = battery_intelligence::CalculateDrainRate(d.key, d.name, samples, d.percent, d.charging, now);
    auto fullRun = battery_intelligence::EstimateFullChargeRuntime(d.key, samples, now);
    if(!d.levelText.empty()||!d.previousLevel.empty()){
        drain={};drain.statusReason=L"设备只提供电量档位";
        fullRun={};
    }else if(!personal::current(d)||d.full){
        drain={};drain.statusReason=d.full?L"已充满":L"暂无实时读数";
    }
    auto health = battery_intelligence::GetBatteryHealth(d.key, d);
    auto chargeList = battery_intelligence::GetChargingHistory(d.key);

    const int pad = Ui(w, 18);
    int y = area.top + pad;

    // Header Card: Device Identity & Status
    RECT headCard{ area.left + pad, y, area.right - pad, y + Ui(w, 100) };
    RoundedRect(dc, headCard, P().panel, P().border, Ui(w, 12));

    SelectObject(dc, g_fontTitle);
    widget::DeviceTile(dc,d,headCard.left+Ui(w,27),y+Ui(w,30),Ui(w,20),P().text,P().panel);
    std::wstring headTitle=d.name==L"ROG Harpe Ace Aim Lab Edition"?L"ROG Harpe Ace":d.name;
    if(!Narrow(w)) headTitle+=L"  (" + KindToString(d.kind) + L")";
    else SelectObject(dc,g_fontBold);
    RECT nameRect{ headCard.left + Ui(w, 46), y + Ui(w, 14), headCard.right - Ui(w, 94), y + Ui(w, 46) };
    Text(dc, headTitle, nameRect, P().text);

    SelectObject(dc, g_fontRegular);
    std::wstring sub=DeviceState(d);
    const auto connection=Link(d);
    if(!connection.empty())sub+=L"   ·   "+connection;
    RECT subRect{ headCard.left + Ui(w, 18), y + Ui(w, 50), headCard.right - Ui(w, 112), y + Ui(w, 75) };
    if(d.previousPercent>=0||(!Live(d)&&d.percent>=0))sub+=L"   ·   上次记录";
    Text(dc, sub, subRect, P().muted);
    if(g_devices.size()>1) {
        RECT pick=DevicePicker(w);
        RoundedRect(dc,pick,P().panel,P().border,Ui(w,10));
        SelectObject(dc,g_fontSmall);
        Text(dc,L"切换设备  ▾",pick,P().text,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
    }

    // Large battery %
    SelectObject(dc, g_fontTitle);
    std::wstring pctStr = Reading(d);
    COLORREF pctColor = !personal::current(d)?P().muted:Powered(d)?P().blue:Low(d)?P().red:P().text;
    RECT bigPctRect{ headCard.right - Ui(w, 90), y + Ui(w, 14), headCard.right - Ui(w, 18), y + Ui(w, 52) };
    Text(dc, pctStr, bigPctRect, pctColor, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);

    y += Ui(w, 112);

    HistoryPanel(w,dc,{pad,y,area.right-pad,y+Ui(w,274)},d,now);
    y+=Ui(w,286);

    // Two-column layout for details
    const bool stacked=Narrow(w);
    int colW = stacked ? area.right-area.left-2*pad : (area.right-area.left-3*pad)/2;

    // Left Column: Intelligence, Drain Rate, Runtime & Health
    int leftX = area.left + pad;
    int leftY = y;

    // 1. Drain Rate Card
    RECT drainCard{ leftX, leftY, leftX + colW, leftY + Ui(w, 130) };
    RoundedRect(dc, drainCard, P().panel, P().border, Ui(w, 12));
    SelectObject(dc, g_fontBold);
    Text(dc, T(L"Battery Drain Rate"), RECT{ drainCard.left + Ui(w, 14), leftY + Ui(w, 10), drainCard.right - Ui(w, 14), leftY + Ui(w, 32) }, P().muted);

    SelectObject(dc, g_fontRegular);
    if (drain.hasData) {
        SelectObject(dc, g_fontTitle);
        Text(dc, drain.rateLabel, RECT{ drainCard.left + Ui(w, 14), leftY + Ui(w, 32), drainCard.right - Ui(w, 14), leftY + Ui(w, 62) }, P().blue);
        SelectObject(dc, g_fontSmall);
        Text(dc, drain.summaryMessage, RECT{ drainCard.left + Ui(w, 14), leftY + Ui(w, 64), drainCard.right - Ui(w, 14), leftY + Ui(w, 118) }, P().text, DT_LEFT | DT_WORDBREAK);
    } else {
        SelectObject(dc, g_fontRegular);
        std::wstring msg = drain.statusReason.empty() ? T(L"Insufficient reliable history.") : drain.statusReason;
        Text(dc, msg, RECT{ drainCard.left + Ui(w, 14), leftY + Ui(w, 40), drainCard.right - Ui(w, 14), leftY + Ui(w, 80) }, P().muted);
    }
    leftY += Ui(w, 142);

    // 2. Full-Charge Runtime & Battery Health Card
    RECT runtimeCard{ leftX, leftY, leftX + colW, leftY + Ui(w, 145) };
    RoundedRect(dc, runtimeCard, P().panel, P().border, Ui(w, 12));
    SelectObject(dc, g_fontBold);
    Text(dc, T(L"Full-Charge Runtime & Battery Health"), RECT{ runtimeCard.left + Ui(w, 14), leftY + Ui(w, 10), runtimeCard.right - Ui(w, 14), leftY + Ui(w, 32) }, P().muted);

    SelectObject(dc, g_fontRegular);
    std::wstring runStr = fullRun.hasEstimate ? fullRun.displayLabel : (std::wstring(L"预计满电续航  ") + T(L"Collecting data"));
    if(!d.levelText.empty()||!d.previousLevel.empty())runStr=L"仅有档位，无法估算满电续航";
    Text(dc, runStr, RECT{ runtimeCard.left + Ui(w, 14), leftY + Ui(w, 36), runtimeCard.right - Ui(w, 14), leftY + Ui(w, 58) }, P().text);

    if (fullRun.hasEstimate) {
        SelectObject(dc, g_fontSmall);
        std::wstring sessDetail = fullRun.recentLabel + L"  •  " + fullRun.averageLabel;
        Text(dc, sessDetail, RECT{ runtimeCard.left + Ui(w, 14), leftY + Ui(w, 60), runtimeCard.right - Ui(w, 14), leftY + Ui(w, 80) }, P().muted);
    }

    // Health line
    SelectObject(dc, g_fontRegular);
    std::wstring healthStr = TF(L"Battery Health: {status}", { { L"status", health.displayText } });
    if (health.supported && health.designCapacityMwh > 0) {
        healthStr += TF(L"({full}/{design} mWh)", {
            { L"full", std::to_wstring(health.fullChargeCapacityMwh) },
            { L"design", std::to_wstring(health.designCapacityMwh) }
        });
    }
    Text(dc, healthStr, RECT{ runtimeCard.left + Ui(w, 14), leftY + Ui(w, 86), runtimeCard.right - Ui(w, 14), leftY + Ui(w, 110) },
         health.supported ? P().green : P().muted);

    SelectObject(dc, g_fontSmall);
    Text(dc, T(L"* Health tracking applies only when hardware reports valid capacity data."),
         RECT{ runtimeCard.left + Ui(w, 14), leftY + Ui(w, 112), runtimeCard.right - Ui(w, 14), leftY + Ui(w, 136) }, P().muted);

    leftY += Ui(w, 157);

    // Multi-battery component card if applicable
    if (!d.batteries.empty()) {
        RECT compCard{ leftX, leftY, leftX + colW, leftY + Ui(w, 50+22*(int)d.batteries.size()) };
        RoundedRect(dc, compCard, P().panel, P().border, Ui(w, 12));
        SelectObject(dc, g_fontBold);
        Text(dc, T(L"Independent Battery Components"), RECT{ compCard.left + Ui(w, 14), leftY + Ui(w, 10), compCard.right - Ui(w, 14), leftY + Ui(w, 32) }, P().muted);

        int cy = leftY + Ui(w, 38);
        SelectObject(dc, g_fontRegular);
        for (const auto& b : d.batteries) {
            std::wstring compLine = ComponentName(b.name) + L" " + (b.percent >= 0 ? (std::to_wstring(b.percent) + L"%") : L"—") +
                                    (b.charging ? L"（充电中）" : L"");
            Text(dc, compLine, RECT{ compCard.left + Ui(w, 16), cy, compCard.right - Ui(w, 16), cy + Ui(w, 22) }, P().text);
            cy += Ui(w, 22);
        }
    }

    // Right Column: Battery History & Charging Log
    int rightX = stacked ? leftX : leftX+colW+pad;
    int rightY = stacked ? leftY+(d.batteries.empty()?0:Ui(w,62+22*(int)d.batteries.size())) : y;

    // 2. Charging Sessions for this Device
    RECT chgCard{ rightX, rightY, rightX + colW, rightY + Ui(w, 180) };
    RoundedRect(dc, chgCard, P().panel, P().border, Ui(w, 12));
    SelectObject(dc, g_fontBold);
    Text(dc, T(L"Recent Charging Sessions"), RECT{ chgCard.left + Ui(w, 14), rightY + Ui(w, 10), chgCard.right - Ui(w, 14), rightY + Ui(w, 32) }, P().muted);

    SelectObject(dc, g_fontSmall);
    int rowY = rightY + Ui(w, 36);
    if (chargeList.empty()) {
        Text(dc, T(L"No charging sessions recorded yet."), RECT{ chgCard.left + Ui(w, 14), rowY, chgCard.right - Ui(w, 14), rowY + Ui(w, 25) }, P().muted);
    } else {
        // Table header
        Text(dc, L"日期", RECT{ chgCard.left + Ui(w, 14), rowY, chgCard.left + Ui(w, 90), rowY + Ui(w, 20) }, P().muted);
        Text(dc, L"起止电量", RECT{ chgCard.left + Ui(w, 95), rowY, chgCard.left + Ui(w, 190), rowY + Ui(w, 20) }, P().muted);
        Text(dc, L"时长", RECT{ chgCard.left + Ui(w, 195), rowY, chgCard.left + Ui(w, 270), rowY + Ui(w, 20) }, P().muted);
        Text(dc, L"状态", RECT{ chgCard.left + Ui(w, 275), rowY, chgCard.right - Ui(w, 14), rowY + Ui(w, 20) }, P().muted);
        rowY += Ui(w, 22);

        size_t showCount = std::min<size_t>(chargeList.size(), 4);
        for (size_t s = 0; s < showCount; ++s) {
            const auto& sess = chargeList[s];
            std::time_t t = static_cast<std::time_t>(sess.startTime);
            std::tm tmVal{};
            localtime_s(&tmVal, &t);
            wchar_t dateBuf[32]{};
            wcsftime(dateBuf, 32, L"%m-%d", &tmVal);

            std::wstring range = std::to_wstring(sess.startPercent) + L"% → " + std::to_wstring(sess.endPercent) + L"%";
            std::wstring dur = sess.durationMinutes<1?L"不足 1 分钟":std::to_wstring(sess.durationMinutes)+L" 分钟";
            std::wstring status = sess.active ? L"充电中" : sess.completed ? L"已充满" : L"未确认充满";

            Text(dc, dateBuf, RECT{ chgCard.left + Ui(w, 14), rowY, chgCard.left + Ui(w, 90), rowY + Ui(w, 20) }, P().text);
            Text(dc, range, RECT{ chgCard.left + Ui(w, 95), rowY, chgCard.left + Ui(w, 190), rowY + Ui(w, 20) }, P().text);
            Text(dc, dur, RECT{ chgCard.left + Ui(w, 195), rowY, chgCard.left + Ui(w, 270), rowY + Ui(w, 20) }, P().text);
            Text(dc, status, RECT{ chgCard.left + Ui(w, 275), rowY, chgCard.right - Ui(w, 14), rowY + Ui(w, 20) }, sess.active ? P().blue : sess.completed ? P().green : P().muted);
            rowY += Ui(w, 22);
        }
    }
}

void PaintComparison(HWND w, HDC dc, const RECT& area, int64_t now) {
    const int pad = Ui(w, 18);
    int y = area.top + pad;

    SelectObject(dc, g_fontTitle);
    Text(dc, T(L"Battery Consumption Comparison"), RECT{ area.left + pad, y, area.right - pad, y + Ui(w, 36) }, P().text);

    SelectObject(dc, g_fontSmall);
    Text(dc, T(L"Compare battery consumption across devices over comparable observation periods."),
         RECT{ area.left + pad, y + Ui(w, 34), area.right - pad, y + Ui(w, 54) }, P().muted);

    y += Ui(w, 64);

    auto list = battery_intelligence::CompareConsumption(g_devices, g_store, now, g_filterKind);

    // Disclaimer alert box
    RECT alertBox{ area.left + pad, y, area.right - pad, y + Ui(w, 48) };
    RoundedRect(dc, alertBox, P().card, P().border, 8);
    SelectObject(dc, g_fontSmall);
    Text(dc, T(L"Notice: Comparisons are percentage-based (%/day). Devices with larger battery capacities may consume more energy (mWh) per percentage point."),
         RECT{ alertBox.left + Ui(w, 12), alertBox.top + Ui(w, 6), alertBox.right - Ui(w, 12), alertBox.bottom - Ui(w, 6) }, P().muted, DT_LEFT | DT_WORDBREAK);

    y += Ui(w, 62);

    if (Narrow(w)) {
        for (const auto& item:list) {
            RECT box{pad,y,area.right-pad,y+Ui(w,70)};
            RoundedRect(dc,box,P().panel,P().border,Ui(w,9));
            SelectObject(dc,g_fontBold);
            Text(dc,item.name,{pad+Ui(w,12),y+Ui(w,5),box.right-Ui(w,12),y+Ui(w,31)},P().text);
            SelectObject(dc,g_fontSmall);
            Text(dc,L"耗电速度  "+item.rateText+L"     满电续航  "+item.runtimeText,
                 {pad+Ui(w,12),y+Ui(w,32),box.right-Ui(w,12),box.bottom-Ui(w,5)},P().muted);
            y+=Ui(w,80);
        }
        return;
    }
    // Comparison Table
    RECT tableHead{ area.left + pad, y, area.right - pad, y + Ui(w, 30) };
    RoundedRect(dc, tableHead, P().panel, P().border, 6);
    SelectObject(dc, g_fontBold);
    Text(dc, L"设备", RECT{ tableHead.left + Ui(w, 16), y, tableHead.left + Ui(w, 240), y + Ui(w, 30) }, P().muted);
    Text(dc, L"类型", RECT{ tableHead.left + Ui(w, 245), y, tableHead.left + Ui(w, 350), y + Ui(w, 30) }, P().muted);
    Text(dc, L"耗电速度", RECT{ tableHead.left + Ui(w, 355), y, tableHead.left + Ui(w, 500), y + Ui(w, 30) }, P().muted);
    Text(dc, L"满电续航", RECT{ tableHead.left + Ui(w, 505), y, tableHead.right - Ui(w, 16), y + Ui(w, 30) }, P().muted);

    y += Ui(w, 36);

    SelectObject(dc, g_fontRegular);
    for (const auto& item : list) {
        RECT rowRect{ area.left + pad, y, area.right - pad, y + Ui(w, 42) };
        RoundedRect(dc, rowRect, P().panel, P().grid, 6);

        Text(dc, item.name, RECT{ rowRect.left + Ui(w, 16), y, rowRect.left + Ui(w, 240), y + Ui(w, 42) }, P().text);
        Text(dc, KindToString(item.kind), RECT{ rowRect.left + Ui(w, 245), y, rowRect.left + Ui(w, 350), y + Ui(w, 42) }, P().muted);
        Text(dc, item.rateText, RECT{ rowRect.left + Ui(w, 355), y, rowRect.left + Ui(w, 500), y + Ui(w, 42) }, item.hasData ? P().blue : P().muted);
        Text(dc, item.runtimeText, RECT{ rowRect.left + Ui(w, 505), y, rowRect.right - Ui(w, 16), y + Ui(w, 42) }, item.hasData ? P().green : P().muted);

        y += Ui(w, 48);
    }
}

void PaintChargingHistory(HWND w, HDC dc, const RECT& area) {
    const int pad = Ui(w, 18);
    int y = area.top + pad;

    auto sessions=battery_intelligence::GetAllChargingHistory();
    const size_t active=std::count_if(sessions.begin(),sessions.end(),[](const auto& s){return s.active;});
    std::stable_partition(sessions.begin(),sessions.end(),[](const auto& s){return s.active;});
    SelectObject(dc,g_fontTitle);
    const auto title=L"充电中 "+std::to_wstring(active)+L" 台    ·    已结束 "+std::to_wstring(sessions.size()-active)+L" 次";
    Text(dc,title,{area.left+pad,y,area.right-pad,y+Ui(w,36)},P().text);
    SelectObject(dc,g_fontSmall);
    Text(dc,L"时长按实际观测计算，休眠和断连时停止计时。",
         {area.left+pad,y+Ui(w,34),area.right-pad,y+Ui(w,54)},P().muted);
    y+=Ui(w,64);

    if (!Narrow(w)) {
    // Table Header
    RECT tableHead{ area.left + pad, y, area.right - pad, y + Ui(w, 32) };
    RoundedRect(dc, tableHead, P().panel, P().border, 6);
    SelectObject(dc, g_fontBold);
    Text(dc, L"开始时间", RECT{ tableHead.left + Ui(w, 16), y, tableHead.left + Ui(w, 150), y + Ui(w, 32) }, P().muted);
    Text(dc, L"设备", RECT{ tableHead.left + Ui(w, 155), y, tableHead.left + Ui(w, 380), y + Ui(w, 32) }, P().muted);
    Text(dc, L"起止电量", RECT{ tableHead.left + Ui(w, 385), y, tableHead.left + Ui(w, 520), y + Ui(w, 32) }, P().muted);
    Text(dc, L"时长", RECT{ tableHead.left + Ui(w, 525), y, tableHead.left + Ui(w, 620), y + Ui(w, 32) }, P().muted);
    Text(dc, L"状态", RECT{ tableHead.left + Ui(w, 625), y, tableHead.right - Ui(w, 16), y + Ui(w, 32) }, P().muted);

    y += Ui(w, 38);
    }

    if (sessions.empty()) {
        SelectObject(dc, g_fontRegular);
        RECT noRec{ area.left + pad, y + Ui(w, 20), area.right - pad, y + Ui(w, 60) };
        Text(dc, T(L"No charging sessions recorded yet. Plug in a device to record history."), noRec, P().muted, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        return;
    }

    SelectObject(dc, g_fontRegular);
    size_t limit = sessions.size();
    for (size_t i = 0; i < limit; ++i) {
        const auto& s = sessions[i];
        int rowH=Ui(w,Narrow(w)?88:42);
        if (y>area.bottom) break;
        if (y+rowH<Ui(w,60)) { y+=rowH; continue; }
        RECT rowRect{ area.left + pad, y, area.right - pad, y + rowH-Ui(w,6) };
        RoundedRect(dc, rowRect, P().panel, P().grid, 6);

        std::time_t t = static_cast<std::time_t>(s.startTime);
        std::tm tmVal{};
        localtime_s(&tmVal, &t);
        wchar_t dateBuf[64]{};
        wcsftime(dateBuf, 64, L"%Y-%m-%d %H:%M", &tmVal);

        std::wstring levelStr = std::to_wstring(s.startPercent) + L"% → " + std::to_wstring(s.endPercent) + L"% (" + (s.endPercent>=s.startPercent?L"+":L"") +
                                std::to_wstring(s.endPercent - s.startPercent) + L"%)";
        std::wstring durStr = s.durationMinutes<1?L"不足 1 分钟":std::to_wstring(s.durationMinutes)+L" 分钟";
        std::wstring outStr = s.active ? L"充电中" : s.completed ? L"已充满" : L"未确认充满";

        if (Narrow(w)) {
            int x=rowRect.left+Ui(w,12),end=rowRect.right-Ui(w,12);
            SelectObject(dc,g_fontBold);
            Text(dc,s.deviceName,{x,y+Ui(w,5),end,y+Ui(w,30)},P().text);
            SelectObject(dc,g_fontSmall);
            Text(dc,std::wstring(dateBuf)+L"    "+durStr+L"    "+outStr,{x,y+Ui(w,30),end,y+Ui(w,52)},P().muted);
            Text(dc,levelStr,{x,y+Ui(w,52),end,y+Ui(w,76)},s.active?P().blue:s.completed?P().green:P().text);
            y+=rowH;
            continue;
        }
        Text(dc, dateBuf, RECT{ rowRect.left + Ui(w, 16), y, rowRect.left + Ui(w, 150), y + Ui(w, 36) }, P().muted);
        Text(dc, s.deviceName, RECT{ rowRect.left + Ui(w, 155), y, rowRect.left + Ui(w, 380), y + Ui(w, 36) }, P().text);
        Text(dc, levelStr, RECT{ rowRect.left + Ui(w, 385), y, rowRect.left + Ui(w, 520), y + Ui(w, 36) }, P().text);
        Text(dc, durStr, RECT{ rowRect.left + Ui(w, 525), y, rowRect.left + Ui(w, 620), y + Ui(w, 36) }, P().text);
        Text(dc, outStr, RECT{ rowRect.left + Ui(w, 625), y, rowRect.right - Ui(w, 16), y + Ui(w, 36) }, s.active ? P().blue : s.completed ? P().green : P().muted);

        y += Ui(w, 42);
    }
}

// ---------------- Main Paint & WndProc ----------------

int g_group=1, g_offset=0;
std::vector<Setting> g_rows;
const wchar_t* groups[]={L"设备管理",L"任务栏显示",L"电量与提醒",L"音频与快捷键",L"常规",L"关于与支持",L"桌面图标布局保护"};
const wchar_t* hints[]={L"上下移动调整基础顺序，点击设备名称查看更多选项",L"调整图标样式、设备数量和休眠显示",L"管理历史记录、检查间隔和充电提醒",L"调整麦克风、耳机和应用音量",L"管理界面语言与启动选项",L"查看版本和反馈渠道",L"只恢复已保存的屏幕组合，自动排列开启时跳过"};
bool CompactSettings(HWND w) {
    RECT r{};GetClientRect(w,&r);
    return Narrow(w) || r.bottom<Ui(w,400);
}
void LoadRows(HWND w) {
    g_rows=Settings(static_cast<Group>(g_group),w);
}
bool Managing(){return g_group==int(Group::Devices);}
bool StackControls(HWND w){
    RECT r{};GetClientRect(w,&r);
    return r.right-Rail(w)<Ui(w,CompactSettings(w)?598:790);
}
int SettingsTop(HWND w){
    return Ui(w,CompactSettings(w)?(Managing()?166:122):136);
}
int RowStep(HWND w){return Ui(w,Managing()?(StackControls(w)?94:74):44);}
int PageSize(HWND w) {
    RECT r{}; GetClientRect(w,&r);
    return std::max(1,(int)(r.bottom-SettingsTop(w)-Ui(w,42))/RowStep(w));
}
void Scroll(HWND w,int by) {
    g_offset=std::clamp(g_offset+by,0,std::max(0,(int)g_rows.size()-PageSize(w)));
    InvalidateRect(w,nullptr,FALSE);
}
RECT Category(HWND w,int i) {
    int y=Ui(w,82)+i*Ui(w,45);
    return {Ui(w,16),y,Ui(w,177),y+Ui(w,39)};
}
RECT Row(HWND w,int i) {
    RECT r{}; GetClientRect(w,&r);r.right-=Rail(w);
    int y=SettingsTop(w)+i*RowStep(w);
    return {Ui(w,CompactSettings(w)?14:201),y,r.right-Ui(w,CompactSettings(w)?14:20),y+RowStep(w)-Ui(w,Managing()?7:4)};
}
RECT Pager(HWND w,bool next) {
    RECT r{}; GetClientRect(w,&r);r.right-=Rail(w);
    int x=r.right-Ui(w,next?96:180);
    return {x,r.bottom-Ui(w,40),x+Ui(w,76),r.bottom-Ui(w,10)};
}
RECT DeviceOption(HWND w,bool smart){
    RECT client{};GetClientRect(w,&client);
    const bool small=CompactSettings(w);
    const int right=client.right-Rail(w)-Ui(w,small?14:20);
    const int width=small?(right-Ui(w,22))/2:Ui(w,134);
    const int x=right-width-(smart?width+Ui(w,8):0),y=Ui(w,small?120:74);
    return {x,y,x+width,y+Ui(w,32)};
}
constexpr Quick actions[]={Quick::Earlier,Quick::Later,Quick::Alert,Quick::Visibility,Quick::More};
RECT DeviceButton(HWND w,RECT r,Quick action){
    const bool stack=StackControls(w);
    const int top=stack?r.bottom-Ui(w,39):(r.top+r.bottom-Ui(w,31))/2;
    const int edge=r.right-Ui(w,12);
    const int gap=Ui(w,6);
    const int span=stack?r.right-r.left-Ui(w,24):Ui(w,288);
    const int unit=(span-4*gap)/9;
    int x=edge-span;
    for(auto a:actions){
        int width=unit*(a==Quick::Alert?3:a==Quick::Visibility||a==Quick::More?2:1);
        if(a==action)return {x,top,a==Quick::More?edge:x+width,top+Ui(w,31)};
        x+=width+gap;
    }
    return {};
}
bool Available(const Setting& e,Quick a){
    return e.enabled && (a!=Quick::Earlier||e.earlier) && (a!=Quick::Later||e.later);
}
Quick DeviceHit(HWND w,RECT row,POINT pt){
    for(auto a:actions){
        RECT button=DeviceButton(w,row,a);
        if(PtInRect(&button,pt))return a;
    }
    return Quick::More;
}
void DeviceRow(HWND w,HDC dc,RECT r,const Setting& e){
    const auto& d=e.device;
    const int x=r.left+Ui(w,12),cy=StackControls(w)?r.top+Ui(w,26):(r.top+r.bottom)/2;
    const int end=StackControls(w)?r.right-Ui(w,12):DeviceButton(w,r,Quick::Earlier).left-Ui(w,8);
    const int radius=Ui(w,18);
    RoundedRect(dc,{x,cy-radius,x+2*radius,cy+radius},P().grid,P().grid,Ui(w,15));
    widget::DeviceTile(dc,d,x+radius,cy,Ui(w,19),P().text,P().grid);
    const int start=x+Ui(w,46);
    auto title=e.label==L"ROG Harpe Ace Aim Lab Edition"?L"ROG Harpe Ace":e.label;
    SelectObject(dc,g_fontBold);
    Text(dc,(e.pinned?L"★  ":L"")+title,{start,cy-Ui(w,22),end,cy},P().text);
    std::wstring detail=DeviceState(d);
    if(personal::current(d))detail+=L"  ·  "+Reading(d);
    if(!d.via.empty())detail+=L"  ·  "+Link(d);
    SelectObject(dc,g_fontSmall);
    Text(dc,detail,{start,cy,end,cy+Ui(w,21)},P().muted);
    for(auto a:actions){
        RECT b=DeviceButton(w,r,a);
        const bool enabled=Available(e,a),selected=a==Quick::Visibility&&e.checked;
        RoundedRect(dc,b,selected?P().activeTab:P().panel,selected?P().blue:P().border,Ui(w,8));
        std::wstring label=a==Quick::Earlier?L"↑":a==Quick::Later?L"↓":a==Quick::Alert?e.value:
                           a==Quick::Visibility?(e.checked?L"允许显示":L"已隐藏"):L"更多";
        SelectObject(dc,(a==Quick::Earlier||a==Quick::Later)?g_fontBold:g_fontSmall);
        Text(dc,label,b,!enabled?RGB(188,193,200):selected?P().blue:P().text,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
}
void PaintSettings(HWND w,HDC dc,const RECT& area) {
    const UINT center=DT_CENTER|DT_VCENTER|DT_SINGLELINE;
    int x=Ui(w,CompactSettings(w)?14:201);
    if (CompactSettings(w)) {
        RECT r{x,Ui(w,73),area.right-x,Ui(w,112)};
        RoundedRect(dc,r,P().activeTab,P().border,Ui(w,9));
        SelectObject(dc,g_fontBold);
        Text(dc,std::wstring(groups[g_group])+L"    ▾",r,P().blue,center);
    } else {
    for(int i=0;i<int(std::size(groups));i++) {
        RECT r=Category(w,i);
        if(i==g_group) RoundedRect(dc,r,P().activeTab,P().activeTab,Ui(w,9));
        SelectObject(dc,i==g_group?g_fontBold:g_fontRegular);
        r.left+=Ui(w,15);
        Text(dc,groups[i],r,i==g_group?P().blue:P().text);
    }
    SelectObject(dc,g_fontTitle);
    Text(dc,groups[g_group],{x,Ui(w,74),area.right,Ui(w,103)},P().text);
    SelectObject(dc,g_fontSmall);
    Text(dc,hints[g_group],{x,Ui(w,104),area.right,Ui(w,126)},P().muted);
    }
    if(Managing()){
        const auto options=Options();
        SelectObject(dc,g_fontSmall);
        for(bool smart:{true,false}){
            RECT box=DeviceOption(w,smart);
            bool on=smart?options.smart:options.hideSleep;
            std::wstring label=smart?L"智能排序":L"休眠隐藏";
            if(!smart&&on&&options.keepMouse)label=L"休眠保留鼠标";
            label+=on?L"  ·  开":L"  ·  关";
            RoundedRect(dc,box,P().panel,on?P().blue:P().border,Ui(w,9));
            Text(dc,label,box,on?P().blue:P().muted,center);
        }
    }
    int count=(int)g_rows.size(),page=PageSize(w);
    g_offset=std::min(g_offset,std::max(0,count-page));
    for(int i=0;i<page && i+g_offset<count;++i) {
        const auto& entry=g_rows[i+g_offset];
        RECT r=Row(w,i);
        RoundedRect(dc,r,P().panel,P().border,Ui(w,8));
        if(!entry.device.key.empty()){DeviceRow(w,dc,r,entry);continue;}
        SelectObject(dc,g_fontRegular);
        RECT name=r; name.left+=Ui(w,14); name.right-=Ui(w,entry.value.empty()?70:CompactSettings(w)?140:188);
        if (CompactSettings(w)) {
            SelectObject(dc,g_fontSmall);
            RECT measured=name;
            DrawTextW(dc,entry.label.c_str(),-1,&measured,DT_WORDBREAK|DT_CALCRECT|DT_NOPREFIX);
            name.top+=std::max<LONG>(0,(name.bottom-measured.bottom)/2);
            Text(dc,entry.label,name,entry.enabled?P().text:P().muted,DT_LEFT|DT_WORDBREAK|DT_END_ELLIPSIS);
        } else Text(dc,entry.label,name,entry.enabled?P().text:P().muted);
        if(entry.toggle) {
            int cx=r.right-Ui(w,15),cy=(r.top+r.bottom)/2;
            int rad=Ui(w,9);
            RECT toggle{cx-4*rad,cy-rad,cx,cy+rad};
            auto color=!entry.enabled?P().grid:entry.checked?P().blue:P().muted;
            RoundedRect(dc,toggle,color,color,rad*2);
            int knob=cx-(entry.checked?rad:3*rad),k=rad-Ui(w,2);
            RoundedRect(dc,{knob-k,cy-k,knob+k,cy+k},RGB(255,255,255),RGB(255,255,255),2*k);
        } else if(entry.enabled) {
            r.right-=Ui(w,16); r.left=r.right-Ui(w,CompactSettings(w)?115:156);
            SelectObject(dc,g_fontSmall);
            std::wstring value=entry.value;
            if (CompactSettings(w) && value==L"图标（紧凑，百分比）") value=L"紧凑百分比";
            if (CompactSettings(w) && value==L"图标（紧凑，条形）") value=L"紧凑条形";
            Text(dc,entry.popup?value+L"   ›":g_group==int(Group::Desktop)?L"执行":L"打开",r,P().text,DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_END_ELLIPSIS);
        }
    }
    if(count>page) {
        SelectObject(dc,g_fontSmall);
        Text(dc,std::to_wstring(g_offset+1)+L" – "+std::to_wstring(std::min(count,g_offset+page))+L" / "+std::to_wstring(count),
             {x,area.bottom-Ui(w,40),x+Ui(w,160),area.bottom-Ui(w,10)},P().muted);
        for(bool next:{false,true}) {
            RECT r=Pager(w,next);
            RoundedRect(dc,r,P().panel,P().border,8);
            Text(dc,next?L"下一页":L"上一页",r,(next?g_offset+page<count:g_offset>0)?P().text:P().muted,center);
        }
    }
}
void SettingsClick(HWND w,POINT pt) {
    if (CompactSettings(w)) {
        RECT client{};GetClientRect(w,&client);client.right-=Rail(w);
        RECT box{Ui(w,14),Ui(w,73),client.right-Ui(w,14),Ui(w,112)};
        if (PtInRect(&box,pt)) {
            HMENU m=CreatePopupMenu();
            for (int i=0;i<int(std::size(groups));i++) AppendMenuW(m,MF_STRING|(i==g_group?MF_CHECKED:0),i+1,groups[i]);
            POINT pos{box.left+Rail(w),box.bottom};ClientToScreen(w,&pos);
            UINT pick=TrackPopupMenuEx(m,TPM_RETURNCMD|TPM_NONOTIFY,pos.x,pos.y,w,nullptr);
            DestroyMenu(m);
            if(pick) {g_group=pick-1;g_offset=0;LoadRows(w);InvalidateRect(w,nullptr,FALSE);}
            return;
        }
    } else for(int i=0;i<int(std::size(groups));i++) {
        RECT r=Category(w,i);
        if(PtInRect(&r,pt)) { g_group=i;g_offset=0;LoadRows(w);InvalidateRect(w,nullptr,FALSE);return; }
    }
    if(Managing())for(bool smart:{true,false}){
        RECT box=DeviceOption(w,smart);
        if(PtInRect(&box,pt)){ToggleOption(smart);LoadRows(w);InvalidateRect(w,nullptr,FALSE);return;}
    }
    int page=PageSize(w);
    for(int i=0;i<page && i+g_offset<(int)g_rows.size();i++) {
        RECT r=Row(w,i);
        if(!PtInRect(&r,pt)) continue;
        int index=g_offset+i;
        auto entry=g_rows[index];
        if(!entry.enabled) return;
        if(!entry.device.key.empty()){
            entry.action=DeviceHit(w,r,pt);
            if(!Available(entry,entry.action))return;
            if(entry.action!=Quick::More)r=DeviceButton(w,r,entry.action);
        }
        POINT at{r.left+Rail(w),r.bottom};ClientToScreen(w,&at);
        Settings(static_cast<Group>(g_group),w,index,&entry,at);
        if(IsWindow(w)) { LoadRows(w); InvalidateRect(w,nullptr,FALSE); }
        return;
    }
    if((int)g_rows.size()<=page)return;
    for(bool next:{false,true}) {
        RECT r=Pager(w,next);
        if(PtInRect(&r,pt)) Scroll(w,next?page:-page);
    }
}
RECT Tab(HWND w,int i) {
    RECT client{};GetClientRect(w,&client);
    if(Rail(w)) {
        int top=i==4?client.bottom-Ui(w,58):Ui(w,76+i*48);
        return {Ui(w,10),top,Rail(w)-Ui(w,10),top+Ui(w,42)};
    }
    int start=Ui(w,Narrow(w)?10:132), step=(client.right-start-Ui(w,10))/5;
    return {start+i*step,Ui(w,12),start+(i+1)*step-Ui(w,6),Ui(w,48)};
}
void RenderDashboard(HWND w,HDC screen) {
    RECT bounds{};
    GetClientRect(w, &bounds);
    int width = bounds.right, height = bounds.bottom;
    if (width <= 0 || height <= 0) return;

    HDC memDC = CreateCompatibleDC(screen);
    HBITMAP memBitmap = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ oldBmp = SelectObject(memDC, memBitmap);

    // Background fill
    HBRUSH bgBrush = CreateSolidBrush(P().bg);
    FillRect(memDC, &bounds, bgBrush);
    DeleteObject(bgBrush);

    int navH = Ui(w, 60);

    // Top Navigation Bar
    RECT navRect{ 0, 0, width, navH };
    RoundedRect(memDC, navRect, P().panel, P().panel, 0);
    RoundedRect(memDC,{0,navH-1,width,navH},P().border,P().border,0);

    const int rail=Rail(w);
    if(rail) {
        RoundedRect(memDC,{0,0,rail,height},P().panel,P().panel,0);
        RoundedRect(memDC,{rail-1,0,rail,height},P().border,P().border,0);
    }
    // App Title on Top-Left
    SelectObject(memDC, g_fontTitle);
    if(!Narrow(w)) {
        int size=Ui(w,27);
        DrawIconEx(memDC,Ui(w,14),(navH-size)/2,LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1)),size,size,0,nullptr,DI_NORMAL);
        Text(memDC,L"LumiBar",{Ui(w,49),0,Ui(w,145),navH},P().text);
    }
    const wchar_t* tabTitles[]={L"设备概览",L"设备详情",L"电量对比",L"充电记录",L"设置"};
    if(rail) {
        Text(memDC,tabTitles[g_selectedTab],{rail+Ui(w,18),0,width,navH},P().text);
        if(g_selectedTab==0) {
            int online=0,power=0,low=0,sleeping=0;
            for(auto& d:g_devices){online+=Live(d);power+=Powered(d);low+=Low(d);sleeping+=d.connected&&d.asleep;}
            SelectObject(memDC,g_fontSmall);
            auto summary=std::to_wstring(online)+L" 台在线   ·   "+std::to_wstring(power)+
                L" 台充电中   ·   "+std::to_wstring(low)+L" 台低电量";
            if(sleeping)summary+=L"   ·   "+std::to_wstring(sleeping)+L" 台休眠";
            Text(memDC,summary,{rail+Ui(w,136),0,width-Ui(w,20),navH},P().muted,DT_RIGHT|DT_SINGLELINE|DT_VCENTER);
        }
    }
    for(int i=0;i<5;++i) {
        RECT tabR=Tab(w,i);
        bool isActive = (i == g_selectedTab);
        const wchar_t symbols[]={0xF246,0xE946,0xE9D2,0xE81C,0xE713};
        COLORREF ink=isActive?P().blue:P().muted;
        SelectObject(memDC,isActive?g_fontBold:g_fontRegular);
        if(rail) {
            if(isActive) {
                RoundedRect(memDC,tabR,P().activeTab,P().activeTab,Ui(w,13));
                RoundedRect(memDC,{tabR.left,tabR.top+Ui(w,11),tabR.left+Ui(w,3),tabR.bottom-Ui(w,11)},ink,ink,Ui(w,3));
            }
            Text(memDC,tabTitles[i],{Ui(w,54),tabR.top,tabR.right,tabR.bottom},isActive?ink:P().text);
            SelectObject(memDC,g_fontIcon);
            Text(memDC,std::wstring(1,symbols[i]),{Ui(w,24),tabR.top,Ui(w,47),tabR.bottom},ink);
            continue;
        }
        SIZE size{};
        GetTextExtentPoint32W(memDC,tabTitles[i],(int)wcslen(tabTitles[i]),&size);
        if (width<Ui(w,540)) {
            Text(memDC,tabTitles[i],tabR,ink,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
            int mid=(tabR.left+tabR.right)/2;
            if (isActive) RoundedRect(memDC,{mid-size.cx/2,navH-Ui(w,3),mid+size.cx/2,navH},ink,ink,3);
            continue;
        }
        int x=(tabR.left+tabR.right-size.cx-Ui(w,25))/2;
        SelectObject(memDC,g_fontIcon);
        Text(memDC,std::wstring(1,symbols[i]),{x,0,x+Ui(w,19),navH},ink,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        SelectObject(memDC,isActive?g_fontBold:g_fontRegular);
        Text(memDC,tabTitles[i],{x+Ui(w,25),0,tabR.right,navH},ink);
        if(isActive) RoundedRect(memDC,{x,navH-Ui(w,3),x+Ui(w,25)+size.cx,navH},ink,ink,Ui(w,3));
    }

    // View Content Area
    int content=0;
    if(g_selectedTab==0) {
        int cols=Columns(w,width);
        content=Ui(w,14)+((int(g_devices.size())+cols-1)/cols)*(Ui(w,cardHeight)+Ui(w,14));
    } else if(g_selectedTab==1 && g_selectedDeviceIndex<(int)g_devices.size()) {
        int n=(int)g_devices[g_selectedDeviceIndex].batteries.size();
        int lhs=299+(n?62+n*22:0);
        content=Ui(w,434+(Narrow(w)?lhs+180:std::max(lhs,180)));
    } else if(g_selectedTab==2) {
        content=Ui(w,162+(Narrow(w)?0:36)+(int)g_devices.size()*(Narrow(w)?80:48));
    } else if(g_selectedTab==3) {
        int n=(int)battery_intelligence::GetAllChargingHistory().size();
        content=Ui(w,100+(Narrow(w)?0:38)+std::max(60,n*(Narrow(w)?88:42)));
    }
    maxScroll=std::max(0,content-height+navH);
    scrollY=std::clamp(scrollY,0,maxScroll);
    SetViewportOrgEx(memDC,rail,0,nullptr);
    RECT contentArea{ 0, navH-scrollY, width-rail, height };
    IntersectClipRect(memDC,0,navH,width-rail,height);
    int64_t now = static_cast<int64_t>(std::time(nullptr));

    switch (g_selectedTab) {
        case 0: PaintOverview(w, memDC, contentArea, now); break;
        case 1: PaintDetails(w, memDC, contentArea, now); break;
        case 2: PaintComparison(w, memDC, contentArea, now); break;
        case 3: PaintChargingHistory(w, memDC, contentArea); break;
        case 4: PaintSettings(w,memDC,contentArea); break;
    }

    SetViewportOrgEx(memDC,0,0,nullptr);
    if(maxScroll>0) {
        const int view=height-navH,thumb=std::max(Ui(w,24),int(1LL*view*view/content));
        int y=navH+int(1LL*(view-thumb)*scrollY/maxScroll);
        RoundedRect(memDC,{width-Ui(w,6),y,width-Ui(w,2),y+thumb},P().border,P().border,4);
    }
    SelectClipRgn(memDC,nullptr);
    BitBlt(screen, 0, 0, width, height, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(memBitmap);
    DeleteDC(memDC);

}

void OnClick(HWND w, int x, int y) {
    int navH = Ui(w, 60);
    int rail=Rail(w);
    if(x<rail || y<navH) {
        if(rail&&x>=rail)return;
        for(int i=0;i<5;++i) {
            RECT tab=Tab(w,i);
            if(PtInRect(&tab,POINT{x,y})) { Navigate(i);return; }
        }
        return;
    }
    x-=rail;
    if(g_selectedTab==1 && g_selectedDeviceIndex<(int)g_devices.size()) {
        RECT picker=DevicePicker(w);
        if(g_devices.size()>1&&PtInRect(&picker,{x,y})) {
            HMENU menu=CreatePopupMenu();
            if(!menu)return;
            std::vector<std::wstring> keys;
            for(auto& d:g_devices) {
                keys.push_back(d.key);
                AppendMenuW(menu,MF_STRING|((int)keys.size()==g_selectedDeviceIndex+1?MF_CHECKED:0),keys.size(),d.name.c_str());
            }
            POINT pos{picker.right+rail,picker.bottom};
            ClientToScreen(w,&pos);
            UINT pick=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTALIGN|TPM_NONOTIFY,pos.x,pos.y,w,nullptr);
            DestroyMenu(menu);
            if(pick&&pick<=keys.size()) SelectDevice(keys[pick-1]);
            return;
        }
        for(int i=0;i<4;i++) {
            RECT b=HistoryButton(w,i);
            if(!PtInRect(&b,POINT{x,y})) continue;
            if(i<3) historyDays=periods[i];
            else {
                const auto device=g_devices[g_selectedDeviceIndex];
                std::wstring question=L"清除「"+device.name+L"」的全部电量历史？此操作无法撤销。";
                if(MessageBoxW(w,question.c_str(),L"清除设备历史",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES) {
                    if(!battery_history::ClearDevice(device.key))
                        MessageBoxW(w,T(L"Could not save history changes."),L"LumiBar",MB_OK|MB_ICONWARNING);
                    g_store=battery_history::GetStore();
                }
            }
            InvalidateRect(w,nullptr,FALSE);return;
        }
    } else if(g_selectedTab==4) {
        SettingsClick(w,POINT{x,y});
    } else if (g_selectedTab == 0) {
        y+=scrollY;
        // Overview card click: select device and open Details tab
        for(size_t i=0;i<g_devices.size();++i) {
            RECT card=OverviewCard(w,(int)i,navH);
            if(PtInRect(&card,{x,y})) {
                g_selectedDeviceIndex = static_cast<int>(i);
                Navigate(1); // Switch to Details
                InvalidateRect(w, nullptr, FALSE);
                return;
            }
        }
    }
}

void ResetFonts(HWND w) {
    if (g_fontIcon) DeleteObject(g_fontIcon);
    if (g_fontRegular) DeleteObject(g_fontRegular);
    if (g_fontBold) DeleteObject(g_fontBold);
    if (g_fontTitle) DeleteObject(g_fontTitle);
    if (g_fontValue) DeleteObject(g_fontValue);
    if (g_fontSmall) DeleteObject(g_fontSmall);
    g_fontIcon = g_fontRegular = g_fontBold = g_fontTitle = g_fontValue = g_fontSmall = nullptr;
    if(!w) return;
    g_fontIcon=CreateFontW(-Ui(w,16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe Fluent Icons");
    g_fontRegular = CreateFontScaled(w, 10, FW_NORMAL);
    g_fontBold = CreateFontScaled(w, 10, FW_SEMIBOLD);
    g_fontTitle = CreateFontScaled(w, 14, FW_SEMIBOLD);
    g_fontValue = CreateFontScaled(w, 22, FW_SEMIBOLD);
    g_fontSmall = CreateFontScaled(w, 9, FW_NORMAL);
}
LRESULT CALLBACK DashboardProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            ApplyTheme(w);
            manualSize=false; scrollY=wheelDelta=0;
            ResetFonts(w);
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_ACTIVATE:
            if (msg==WM_DISPLAYCHANGE || LOWORD(wp)!=WA_INACTIVE) RefreshDesktopLayout();
            break;
        case WM_SETTINGCHANGE: {
            if (lp && !lstrcmpW(reinterpret_cast<LPCWSTR>(lp), L"ImmersiveColorSet")) {
                ApplyTheme(w);
                InvalidateRect(w, nullptr, TRUE);
            }
            break;
        }
        case WM_KEYDOWN:
            if(wp!=VK_NEXT && wp!=VK_PRIOR && wp!=VK_UP && wp!=VK_DOWN) break;
            if(g_selectedTab==4) Scroll(w,(wp==VK_NEXT||wp==VK_DOWN?1:-1)*(wp==VK_NEXT||wp==VK_PRIOR?PageSize(w):1));
            else {
                RECT bounds{}; GetClientRect(w,&bounds);
                int step=wp==VK_PRIOR || wp==VK_NEXT ? bounds.bottom-Ui(w,80):Ui(w,42);
                scrollY=std::clamp(scrollY+(wp==VK_NEXT || wp==VK_DOWN ? step:-step),0,maxScroll);
                InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            wheelDelta+=GET_WHEEL_DELTA_WPARAM(wp);
            int ticks=wheelDelta/WHEEL_DELTA;
            wheelDelta%=WHEEL_DELTA;
            if(g_selectedTab==4) Scroll(w,-ticks*3);
            else {
                scrollY=std::clamp(scrollY-ticks*Ui(w,72),0,maxScroll);
                InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            int x = LOWORD(lp);
            int y = HIWORD(lp);
            OnClick(w, x, y);
            return 0;
        }
        case WM_DPICHANGED: {
            auto r=reinterpret_cast<const RECT*>(lp);
            ResetFonts(w);
            SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE|SWP_NOZORDER);
            InvalidateRect(w,nullptr,FALSE);
            return 0;
        }
        case WM_SIZING: manualSize=true;break;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            if (info) {
                info->ptMinTrackSize.x = Ui(w, 422);
                info->ptMinTrackSize.y = MinWindowHeight(w);
            }
            return 0;
        }
        case WM_SIZE: {
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC screen=BeginPaint(w,&ps);
            RenderDashboard(w,screen);
            EndPaint(w,&ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_CLOSE: {
            DestroyWindow(w);
            return 0;
        }
        case WM_DESTROY: {
            g_dashWnd = nullptr;
            ResetFonts(nullptr);
            return 0;
        }
    }
    return DefWindowProcW(w, msg, wp, lp);
}

} // namespace

void RefreshDesktopLayout() {
    if (g_dashWnd && g_selectedTab==4 && g_group==int(Group::Desktop)) {
        LoadRows(g_dashWnd);
        InvalidateRect(g_dashWnd,nullptr,FALSE);
    }
}
void Navigate(int page) {
    if (!g_dashWnd || page<0 || page>4) return;
    g_selectedTab=page;
    scrollY=wheelDelta=0;
    FitHeight(g_dashWnd);
    if(page==4) { g_offset=0;LoadRows(g_dashWnd); }
    InvalidateRect(g_dashWnd,nullptr,FALSE);
}
void Show(HWND owner) {
    if (g_dashWnd && IsWindow(g_dashWnd)) {
        if (IsIconic(g_dashWnd)) ShowWindow(g_dashWnd, SW_RESTORE);
        SetForegroundWindow(g_dashWnd);
        InvalidateRect(g_dashWnd, nullptr, TRUE);
        return;
    }

    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.hInstance = inst;
    wc.lpfnWndProc = DashboardProc;
    wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));
    wc.hIconSm=(HICON)LoadImageW(inst,MAKEINTRESOURCEW(2),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kDashboardClass;
    RegisterClassExW(&wc);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    RECT bounds{ 0, 0, std::min<int>(Ui(owner,1180),work.right-work.left-48),
                 std::min<int>(Ui(owner,650),work.bottom-work.top-100) };
    AdjustWindowRectEx(&bounds, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_APPWINDOW);

    g_dashWnd = CreateWindowExW(WS_EX_APPWINDOW, kDashboardClass, L"LumiBar 设备仪表盘",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                bounds.right - bounds.left, bounds.bottom - bounds.top,
                                owner, nullptr, inst, nullptr);

    if (!g_dashWnd) return;
    FitHeight(g_dashWnd);
    ShowWindow(g_dashWnd, SW_SHOWNORMAL);
    UpdateWindow(g_dashWnd);
    SetForegroundWindow(g_dashWnd);
}

void Close() {
    if (g_dashWnd && IsWindow(g_dashWnd)) {
        DestroyWindow(g_dashWnd);
    }
}

bool IsOpen() {
    return g_dashWnd && IsWindow(g_dashWnd);
}

void UpdateDevices(const std::vector<DeviceStatus>& devices, const battery_history::Store& store) {
    std::wstring previous=g_selectedDeviceIndex<(int)g_devices.size()?g_devices[g_selectedDeviceIndex].key:L"";
    g_devices = devices;
    for(auto& d:g_devices) {
        auto& parts=d.batteries;
        parts.erase(std::remove_if(parts.begin(),parts.end(),[](const BatteryComponent& b){
            return b.percent<0 || b.percent>100;
        }),parts.end());
    }
    for (int i=0;i<(int)g_devices.size();i++) if (g_devices[i].key==previous) g_selectedDeviceIndex=i;
    g_store = store;
    if(g_selectedTab==0) FitHeight(g_dashWnd);
    if(g_dashWnd && g_selectedTab==4 && g_group!=int(Group::Desktop)) LoadRows(g_dashWnd);
    if (g_selectedDeviceIndex >= static_cast<int>(g_devices.size())) {
        g_selectedDeviceIndex = 0;
    }
    if (g_dashWnd && IsWindow(g_dashWnd)) {
        InvalidateRect(g_dashWnd, nullptr, FALSE);
    }
}

void SelectDevice(const std::wstring& key) {
    for (size_t i = 0; i < g_devices.size(); ++i) {
        if (g_devices[i].key == key) {
            g_selectedDeviceIndex = static_cast<int>(i);
            Navigate(1); // Details tab
            if (g_dashWnd && IsWindow(g_dashWnd)) {
                InvalidateRect(g_dashWnd, nullptr, FALSE);
            }
            break;
        }
    }
}

} // namespace dashboard
