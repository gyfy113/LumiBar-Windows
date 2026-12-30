#include "../src/battery_intelligence.h"
#include "../src/runtime_estimate.h"
#include <windows.h>
#include <cassert>
#include <cstdio>
using namespace battery_intelligence;
using namespace battery_history;
int main(){
    // Exercise real persistence without reading or touching the user's profile.
    std::wstring root=L"build\\history-test-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    if(!CreateDirectoryW(root.c_str(),nullptr)||!SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str()))return 2;
    Initialize(false);
    const int64_t t=1795000000;
    DeviceStatus d; d.key=L"test:mouse";d.name=L"测试鼠标";d.charging=true;
    ObserveDevice(d,t);
    assert(GetAllChargingHistory().empty());
    d.percent=20;ObserveDevice(d,t+30);
    auto current=GetChargingHistory(d.key);
    assert(current.size()==1&&current.front().active&&current.front().startPercent==20);
    d.percent=40;ObserveDevice(d,t+150);
    d.asleep=true;d.percent=-1;ObserveDevice(d,t+7200);
    auto rows=GetAllChargingHistory();
    assert(rows.size()==1&&!rows[0].active&&!rows[0].completed&&rows[0].durationMinutes==2);
    assert(rows[0].endTime==t+150&&rows[0].endPercent==40);
    d.asleep=false;d.percent=60;d.levelText=L"Medium";ObserveDevice(d,t+8000);
    assert(GetAllChargingHistory().size()==1);
    d.levelText.clear();d.percent=88;ObserveDevice(d,t+8100);
    d.percent=98;d.charging=false;ObserveDevice(d,t+8700);
    rows=GetAllChargingHistory();
    assert(rows.size()==2&&!rows[0].completed&&!rows[0].active);
    d.charging=true;d.percent=98;ObserveDevice(d,t+9000);
    d.percent=100;ObserveDevice(d,t+9300);
    ObserveDevice(d,t+10800);
    rows=GetAllChargingHistory();
    assert(rows.size()==3&&rows[0].completed&&rows[0].durationMinutes==5);
    d.percent=20;ObserveDevice(d,t+11000);
    d.percent=30;ObserveDevice(d,t+11120);
    EndObservation(d.key);
    d.percent=40;ObserveDevice(d,t+11500);
    d.percent=55;ObserveDevice(d,t+11680);
    Shutdown();Initialize(false);
    rows=GetChargingHistory(d.key);
    assert(rows.size()==5&&rows[0].durationMinutes==3&&rows[1].durationMinutes==2);
    assert(rows[0].deviceName==d.name&&!rows[0].active);
    d.percent=80;ObserveDevice(d,t+12000);
    ClearChargingHistory(d.key);
    assert(GetChargingHistory(d.key).empty());
    Shutdown();
    puts("Active sessions, sleep, missing, 98%, full, stop, clear, isolated disk roundtrip OK");
    Store log;
    for(int i=0;i<5;++i)assert(log.Record({d.key,t+1800*i,90-2*i,false}));
    auto points=log.For(d.key,t,t+7200);
    assert(EstimateRuntime(points,t+7200).state==RuntimeState::Ready);
    assert(RoughEstimate(points,t+7200)>0);
    assert(log.Record({d.key,t+7210,81,false,true}));
    Store reload;reload.Load(log.Serialize(),t+7210);
    points=reload.For(d.key,t,t+7210);
    assert(points.size()==6&&points.back().breakBefore);
    assert(EstimateRuntime(points,t+7210).state==RuntimeState::Insufficient);
    assert(RoughEstimate(points,t+7210)<0);
    assert(!CalculateDrainRate(d.key,d.name,points,81,false,t+7210).hasData);
    assert(EstimateFullChargeRuntime(d.key,points,t+7210).historicalSessions==1);
    std::vector<Sample> separated;
    separated.push_back({d.key,t,80,false});
    separated.push_back({d.key,t+22000,75,false});
    assert(RoughEstimate(separated,t+22000)<0);
    d.levelText=L"Medium";auto coarse=CompareConsumption({d},reload,t+7210);
    assert(coarse.size()==1&&!coarse.front().hasData);
    puts("History boundaries, old rows, current vs historical runtime, coarse controllers OK");
}
