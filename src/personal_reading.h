#pragma once
#include "devices.h"
#include "reading_freshness.h"
namespace personal {
inline bool directReading(const DeviceStatus& d){
    return d.key==L"rog:1A94:ms" || d.key==L"personal:mg68" ||
           d.key.rfind(L"personal:ikf:",0)==0 || d.key==L"personal:chike" ||
           d.name.find(L"Redmi Buds 6")!=std::wstring::npos;
}
inline bool current(const DeviceStatus& d){
    return reading_freshness::Confirmed(d.percent,d.connected,d.asleep);
}
inline void clearInactive(DeviceStatus& d){
    if(d.connected&&!d.asleep)return;
    d.charging=false;
    d.full=false;
    d.batteries.clear();
    d.detail.clear();
    d.caseTick=0;
}
inline bool showFull(const DeviceStatus& d){
    return d.connected&&!d.asleep&&(d.full||(d.charging&&d.levelText.empty()&&d.percent==100));
}
inline bool showCharging(const DeviceStatus& d){
    return d.connected&&!d.asleep&&d.charging&&!showFull(d);
}
inline bool remember(const DeviceStatus& d,int& last,std::wstring& level){
    if(!current(d))return false;
    last=d.percent;
    level=d.levelText;
    return true;
}
inline DeviceStatus forDashboard(const DeviceStatus& d,int last,const std::wstring& level){
    DeviceStatus view=d;
    clearInactive(view);
    if(!current(view)&&last>=0&&last<=100){
        view.previousPercent=last;
        view.previousLevel=level;
    }
    return view;
}
}
