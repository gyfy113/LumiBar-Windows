#pragma once
#include "ble_adverts.h"
#include "../devices.h"
#include <algorithm>
bool ReadRedmiStream(UINT64 addr,FastPairBattery& out);
namespace redmi {
// A valid case reading can outlive the lid-open broadcast. This timeout is
// display freshness, not an inference about the physical state of the lid.
constexpr ULONGLONG caseWindow=15000;
inline bool valid(int p){return p>=0&&p<=100;}
inline bool fresh(ULONGLONG now,ULONGLONG tick){
    return tick&&now>=tick&&now-tick<=caseWindow;
}
// Keep the case independent of the latest ear-only broadcast.
FastPairBattery lookupCase(UINT64 address);
void forgetCase(UINT64 address);
void cacheCase(UINT64 address,const FastPairBattery& reading);
bool connectedNow(UINT64 address);

// One schedule per online headset, confined to the polling worker. An
// ear-only packet never renews the case. A failed read gets one retry.
struct CaseRefresh {
    UINT64 address;
    ULONGLONG tick;
    unsigned attempts=0;
    ULONGLONG retryAt=0;

    void observe(const FastPairBattery& b,ULONGLONG now){
        if(valid(b.box)&&fresh(now,b.tick)&&b.tick>tick){
            tick=b.tick;
            attempts=0;
            retryAt=0;
        }
    }
    // New broadcasts can arrive while sleeping. Recheck within the 8s lead
    // time even when no case has been seen yet. UI expiry runs independently.
    DWORD waitMs(ULONGLONG now,ULONGLONG pollAt) const{
        if(now>=pollAt)return 0;
        const auto remaining=pollAt-now;
        if(!address||remaining<=3500)return DWORD(remaining);
        if(!fresh(now,tick)||attempts>=2)return DWORD(std::min<ULONGLONG>(6000,remaining));
        const auto next=std::max(tick+8000,retryAt);
        if(next<=now)return DWORD(std::min<ULONGLONG>(1000,remaining));
        return DWORD(std::min(next-now,remaining));
    }
    bool due(ULONGLONG now,ULONGLONG pollAt) const{
        return address&&fresh(now,tick)&&now-tick>=8000&&attempts<2&&
               now>=retryAt&&pollAt>now+3500;
    }
    void complete(const FastPairBattery& b,bool received,ULONGLONG now){
        ++attempts;
        retryAt=now+1000;
        if(received&&!valid(b.box))attempts=2; // earbuds available, case not reported
        if(received)observe(b,now);
    }
};
inline FastPairBattery merge(FastPairBattery stream,const FastPairBattery& advert,ULONGLONG now){
    if(!fresh(now,stream.tick))stream={};
    if(!fresh(now,advert.tick))return stream;
    if(!valid(stream.left)){stream.left=advert.left;stream.leftChg=advert.leftChg;}
    if(!valid(stream.right)){stream.right=advert.right;stream.rightChg=advert.rightChg;}
    if(!valid(stream.box)&&valid(advert.box)){
        stream.box=advert.box;stream.boxChg=advert.boxChg;stream.tick=advert.tick;
    }
    return stream;
}
inline bool updateCase(DeviceStatus& d,const FastPairBattery& adv,ULONGLONG now){
    if(!d.redmiAddress)return false;
    auto& items=d.batteries;
    auto it=std::find_if(items.begin(),items.end(),[](const auto& b){return b.name==L"Case";});
    int value=it==items.end()?-1:it->percent;
    bool charging=it!=items.end()&&it->charging;
    if(!d.connected||d.asleep)d.caseTick=0;
    else if(fresh(now,adv.tick)&&adv.tick>d.caseTick&&valid(adv.box)){
        value=adv.box;charging=adv.boxChg;d.caseTick=adv.tick;
    }
    if(!d.connected||d.asleep||!fresh(now,d.caseTick))value=-1;
    if(!valid(value)){
        if(it==items.end())return false;
        items.erase(it);
    }else if(it==items.end())items.push_back({L"Case",value,charging});
    else{
        if(it->percent==value&&it->charging==charging)return false;
        it->percent=value;it->charging=charging;
    }
    // Keep the legacy tooltip and JSON detail in sync with the component list.
    d.detail.clear();
    for(auto& part:items){
        if(!valid(part.percent))continue;
        if(!d.detail.empty())d.detail+=L", ";
        d.detail+=part.name==L"Left"?L"L ":part.name==L"Right"?L"R ":L"case ";
        d.detail+=std::to_wstring(part.percent)+L"%";
        if(part.charging)d.detail+=L" ⚡";
    }
    return true;
}
// A poll can complete after the UI received a newer case event.
inline void reconcileCase(DeviceStatus& next,const DeviceStatus& previous,ULONGLONG now){
    if(!next.redmiAddress||!next.connected||next.asleep)return;
    FastPairBattery prior;
    if(previous.connected&&!previous.asleep&&previous.redmiAddress==next.redmiAddress){
        for(const auto& item:previous.batteries)if(item.name==L"Case"){
            prior.box=item.percent;
            prior.boxChg=item.charging;
            prior.tick=previous.caseTick;
            break;
        }
    }
    updateCase(next,prior,now);
}
}
