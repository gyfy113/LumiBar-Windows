#include "../src/drivers/redmi.cpp"
#include "../src/personal_ui.h"
#include "../src/drivers/redmi_case.h"
#include <cassert>
#include <cstdio>
int main(){
    FastPairBattery b;
    assert(!ReadBatteryFrame({3,3,0,3,87,91},b));
    assert(!ReadBatteryFrame({3,3,0,3,255,255,255},b));
    assert(ReadBatteryFrame({3,1,0,3,1,2,3,3,3,0,3,87,91,255},b));
    assert(b.left==87 && b.right==91 && b.box==-1 && !b.boxChg);
    assert(ReadBatteryFrame({3,3,0,3,215,91,65},b));
    assert(b.left==87 && b.leftChg && b.right==91 && b.box==65);
    // Replay the open-lid values without a Bluetooth connection.
    for(auto pair:{std::pair<int,int>{97,98},{97,97},{96,97},{96,96},{95,96},{95,95}}){
        FastPairBattery sample;
        assert(ReadBatteryFrame({3,3,0,3,BYTE(pair.first),BYTE(pair.second),255},sample));
        assert(sample.left==pair.first&&sample.right==pair.second&&sample.box==-1);
    }
    assert(ReadBatteryFrame({3,3,0,3,255,255,255,3,3,0,3,96,97,255,3,3,0,3,255,255,188,3},b));
    assert(b.left==96&&b.right==97&&b.box==60&&b.boxChg);
    FastPairBattery ear,adv;
    ear.left=95;ear.right=96;ear.tick=20000;
    adv.left=22;adv.box=0;adv.tick=18000;
    auto split=redmi::merge(ear,adv,20000);
    assert(split.left==95&&split.right==96&&split.box==0&&split.tick==18000);
    assert(redmi::merge(ear,adv,33001).box==-1);
    DeviceStatus device;
    device.percent=95;device.batteries={{L"Left",95},{L"Right",96}};
    assert(!redmi::updateCase(device,adv,20001));
    device.redmiAddress=1;
    assert(redmi::updateCase(device,adv,20001)&&device.batteries.size()==3);
    assert(!redmi::updateCase(device,adv,33000));
    assert(redmi::updateCase(device,adv,33001)&&device.batteries.size()==2&&device.percent==95);
    assert(device.detail.find(L"case")==std::wstring::npos);
    adv.box=58;adv.tick=34000;
    assert(redmi::updateCase(device,adv,34001));
    device.connected=false;
    assert(redmi::updateCase(device,adv,34002)&&device.batteries.size()==2);
    puts("Redmi multi-frame, advertised case, unknown, expiry, disconnect: OK");
    // Case-only and ear-only packets can arrive between adjacent UI ticks.
    const BYTE caseOnly[]={0,0x34,127,127,0x80};
    const BYTE earsOnly[]={0,0x33,97,98,255};
    const BYTE cut[]={0,0x33,1,2};
    const BYTE model[]={0,0x13,77};
    FastPairOnAdvert(11,caseOnly,sizeof caseOnly);
    auto cached=redmi::lookupCase(11);
    assert(cached.tick&&cached.box==0&&cached.boxChg);
    FastPairOnAdvert(11,earsOnly,sizeof earsOnly);
    FastPairOnAdvert(11,cut,sizeof cut);
    FastPairOnAdvert(11,model,sizeof model);
    FastPairBattery latest;
    assert(FastPairLookup(11,latest)&&latest.left==97&&latest.right==98&&latest.box==-1);
    auto kept=redmi::lookupCase(11);
    assert(kept.box==0&&kept.tick==cached.tick&&kept.boxChg);
    assert(redmi::lookupCase(12).box==-1);
    DeviceStatus old;old.redmiAddress=11;old.percent=97;
    assert(redmi::updateCase(old,kept,kept.tick));
    DeviceStatus next;next.redmiAddress=11;next.percent=96;next.batteries={{L"Left",96}};
    redmi::reconcileCase(next,old,kept.tick+14999);
    assert(next.percent==96&&next.caseTick==kept.tick&&next.batteries.size()==2);
    assert(next.detail==L"L 96%, case 0% \x26A1");
    redmi::reconcileCase(next,old,kept.tick+15001);
    assert(next.batteries.size()==1&&next.detail==L"L 96%");
    next.redmiAddress=12;
    redmi::reconcileCase(next,old,kept.tick+10);
    assert(next.batteries.size()==1);
    next.redmiAddress=11;
    kept.tick+=20;kept.box=47;kept.boxChg=false;
    assert(redmi::updateCase(next,kept,kept.tick));
    redmi::reconcileCase(next,old,kept.tick+10);
    assert(next.batteries.back().percent==47&&!next.batteries.back().charging);
    redmi::forgetCase(11);
    assert(redmi::lookupCase(11).box==-1);
    puts("Redmi split BLE, zero, cache isolation, poll race and expiry: OK");
    // Simulate one minute of intermittent case broadcasts and UI timer ticks.
    redmi::CaseRefresh schedule{11,1000};
    DeviceStatus view;view.redmiAddress=11;view.percent=92;
    view.batteries={{L"Left",92,true},{L"Right",92,true}};
    FastPairBattery report;report.box=100;report.tick=1000;
    int reads=0;
    for(ULONGLONG now=1000;now<=61000;now+=1000){
        if(schedule.due(now,61000)){
            ++reads;
            report.tick=now;report.boxChg=reads==2;
            schedule.complete(report,true,now);
        }
        redmi::updateCase(view,report,now);
        assert(view.batteries.size()==3&&view.percent==92);
        assert(view.batteries.back().charging==(reads==2));
    }
    assert(reads==7);
    // Compare deadline-driven worker with the original one-second schedule.
    redmi::CaseRefresh timed{11,1000};
    int wakes=0,queries=0;
    for(ULONGLONG now=1000;now<61000;){
        DWORD wait=timed.waitMs(now,61000);
        assert(wait&&now+wait<=61000);
        now+=wait;
        ++wakes;
        if(timed.due(now,61000)){
            ++queries;
            assert(now==1000+8000ULL*queries);
            report.tick=now;
            timed.complete(report,true,now);
        }
    }
    assert(queries==reads&&wakes==8);
    assert(!timed.waitMs(61000,61000));
    puts("Redmi 60s model: 8 scheduled waits instead of 60, same 7 case reads OK");
    redmi::CaseRefresh retry{11,1000};
    assert(!retry.due(8999,61000)&&retry.due(9000,61000));
    assert(!retry.due(9000,12000)&&!retry.due(16001,61000));
    retry.complete({},false,10000);
    assert(retry.waitMs(10000,61000)==1000);
    assert(retry.waitMs(10000,10600)==600);
    assert(!retry.due(10999,61000)&&retry.due(11000,61000));
    retry.complete({},false,12000);
    assert(!retry.due(13000,61000));
    FastPairBattery partial;partial.left=80;partial.tick=13500;
    retry.observe(partial,13500);assert(retry.tick==1000);
    partial.box=0;retry.observe(partial,13500);
    assert(!retry.due(21000,61000)&&retry.due(21500,61000));
    partial.box=-1;retry.complete(partial,true,21500);
    assert(!retry.due(23000,61000));
    redmi::CaseRefresh unseen{11,0};
    assert(!unseen.due(10000,61000));
    assert(unseen.waitMs(10000,61000)==6000);
    assert(unseen.waitMs(10000,11000)==1000);
    // A new broadcast while waiting postpones the next query.
    report.tick=14000;
    unseen.observe(report,16000);
    assert(unseen.waitMs(16000,61000)==6000);
    report.tick=GetTickCount64();report.box=72;report.boxChg=true;
    redmi::cacheCase(11,report);
    report.tick--;report.box=90;
    redmi::cacheCase(11,report);
    assert(redmi::lookupCase(11).box==72&&redmi::lookupCase(11).boxChg);
    assert(redmi::lookupCase(12).box==-1);
    redmi::forgetCase(11);
    assert(redmi::lookupCase(11).box==-1);
    puts("Redmi 60s continuity, retry limit, removal, stale and cross-device isolation: OK");
    personal::SleepClock c;
    c.observe(true,100); c.observe(true,15100);
    assert(!c.tick(30099) && c.tick(30100) && !c.tick(31000));
    c.observe(false,31500); assert(!c.expired && !c.since);
    c.observe(true,35000); c.observe(false,36000); assert(!c.tick(67000));
    using personal::rank;
    int a=rank(15,false,false,false,false), b1=rank(60,false,true,false,false),
        d=rank(80,false,false,false,true), e=rank(40,false,false,false,false),
        f=rank(3,true,false,false,true);
    assert(a<b1 && b1<d && d<e && e<f);
    puts("Fast Pair, 30-second sleep, wake and 5-device priority: OK");
}
