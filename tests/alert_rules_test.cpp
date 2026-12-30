// Standalone portable policy tests; no real wireless device required.
#include "../src/alert_rules.h"

#include <cassert>
#include <cstdio>
#include <map>

static void RepeatedCycles() {
    int count=0;
    for(int threshold:alerts::kThresholds) for(bool tiers:{false,true}) for(int limit:alerts::kChargeLimits){
        alerts::State state;
        DeviceStatus d;
        int lows=0,fulls=0,limits=0;
        for(int cycle=0;cycle<4;++cycle){
            for(int phase=0;phase<2;++phase){
                d.charging=phase;
                for(int i=0;i<=100;++i){
                    d.percent=phase?i:100-i;
                    for(int j=0;j<3;++j){
                        ++count;
                        auto event=alerts::Evaluate(d,state,threshold,tiers,true,limit,true,false);
                        if(event.low!=alerts::LowAlert::None){
                            assert(!phase && !j && d.percent<=threshold);
                            ++lows;
                        }
                        if(event.charged){assert(phase && !j && d.percent==100); ++fulls;}
                        if(event.limit){assert(phase && !j && d.percent==limit); ++limits;}
                    }
                }
            }
            assert(lows==(cycle+1)*(1+(tiers&&threshold>10)+(tiers&&threshold>5)));
            assert(fulls==cycle+1 && limits==cycle+1);
        }
    }
    std::printf("%d repeated readings OK\n",count);
}

int main() {
    RepeatedCycles();
    using namespace alerts;
    std::map<std::wstring, int> prefs;
    const std::wstring mouse = L"mouse:key";
    const std::wstring headset = L"headset:key";
    assert(EffectiveThreshold(prefs, mouse) == 20);
    assert(OverrideFor(prefs, mouse) == kUseDefault);
    prefs[mouse] = 30;
    prefs[headset] = kDisabled;
    assert(EffectiveThreshold(prefs, mouse) == 30);
    assert(EffectiveThreshold(prefs, headset) == kDisabled);
    assert(EffectiveThreshold(prefs, L"other:key") == 20);
    // The global default only applies without an override.
    assert(EffectiveThreshold(prefs, L"other:key", 25) == 25);
    assert(EffectiveThreshold(prefs, L"other:key", kDisabled) == kDisabled);
    assert(EffectiveThreshold(prefs, mouse, 25) == 30);
    assert(EffectiveThreshold(prefs, headset, 25) == kDisabled);
    assert(ValidOverride(kDisabled));
    for (int n : kThresholds) assert(ValidOverride(n));
    assert(!ValidOverride(0) && !ValidOverride(51) && !ValidOverride(kUseDefault));

    DeviceStatus s;
    s.key = mouse;
    s.percent = 21;
    bool warned = false;
    assert(!ShouldNotify(s, 20, warned));
    s.percent = 20;
    assert(ShouldNotify(s, 20, warned));
    assert(warned);
    assert(!ShouldNotify(s, 20, warned));  // same reading must not notify again
    s.percent = 25;
    assert(!ShouldNotify(s, 20, warned));  // hysteresis prevents flapping
    s.percent = -1;
    assert(!ShouldNotify(s, 20, warned));
    assert(warned);                        // unknown reading preserves latch
    s.percent = 10;
    assert(!ShouldNotify(s, 20, warned));  // returning from unknown is not a new alert
    s.asleep = true;
    assert(!ShouldNotify(s, 20, warned));
    s.asleep = false;
    s.connected = false;
    assert(!ShouldNotify(s, 20, warned));
    s.connected = true;
    assert(!ShouldNotify(s, 20, warned));
    s.percent = 31;
    assert(!ShouldNotify(s, 20, warned));  // armed again only > threshold + 10
    assert(!warned);
    s.percent = 19;
    assert(ShouldNotify(s, 20, warned));

    s.charging = true;
    assert(!ShouldNotify(s, 20, warned));
    assert(!warned);
    s.charging = false;
    assert(ShouldNotify(s, 20, warned));

    assert(!ShouldNotify(s, kDisabled, warned));
    assert(!warned);
    assert(ShouldNotify(s, 20, warned));   // re-enabled: new low battery alert
    s.percent = 105;
    warned = false;
    assert(!ShouldNotify(s, 20, warned));  // invalid data never alerts
    s.percent = 0;
    assert(ShouldNotify(s, 20, warned));   // 0% is a valid critical reading
    DeviceStatus headphones;
    headphones.key = headset;
    headphones.percent = 9;
    bool secondWarned = false;
    assert(ShouldNotify(headphones, 15, secondWarned));
    assert(!ShouldNotify(headphones, 15, secondWarned));
    assert(warned);                        // the mouse and headphones have independent latches

    // charge limit ("unplug at 80%")
    {
        DeviceStatus c;
        c.key = L"logi:mouse";
        c.charging = true;
        bool limitWarned = false;
        c.percent = 81;
        assert(ShouldNotifyChargeLimit(c, 80, 78, limitWarned) && limitWarned);   // crossed while seen
        c.percent = 83;
        assert(!ShouldNotifyChargeLimit(c, 80, 81, limitWarned));                 // once per charge
        c.charging = false;
        assert(!ShouldNotifyChargeLimit(c, 80, 83, limitWarned) && !limitWarned); // unplugged: re-armed
        c.charging = true;
        c.percent = 90;
        assert(!ShouldNotifyChargeLimit(c, 80, -1, limitWarned));                 // no earlier reading: silent
        assert(!ShouldNotifyChargeLimit(c, 80, 85, limitWarned));                 // already above when seen
        c.percent = 100;
        assert(!ShouldNotifyChargeLimit(c, 80, 75, limitWarned));                 // straight to full
        c.percent = 86;
        assert(!ShouldNotifyChargeLimit(c, 0, 84, limitWarned));                  // off
        assert(ShouldNotifyChargeLimit(c, 85, 84, limitWarned));                  // other limit
        c.asleep = true;
        limitWarned = false;
        assert(!ShouldNotifyChargeLimit(c, 85, 84, limitWarned));                 // stale reading
    }

    {   // Tiered low-battery alerts (PR #3946)
        DeviceStatus d;
        LowLatch l;
        auto at = [&](int pct, int threshold = 20, bool tiers = true) { d.percent = pct; return EvaluateLow(d, threshold, l, tiers); };
        assert(at(50) == LowAlert::None);
        assert(at(20) == LowAlert::Low);
        assert(at(19) == LowAlert::None);
        assert(at(10) == LowAlert::Critical);
        assert(at(9) == LowAlert::None);
        assert(at(5) == LowAlert::Emergency);
        assert(at(4) == LowAlert::None);
        assert(at(31) == LowAlert::None);   // recovered past threshold + 10: re-armed
        assert(at(3) == LowAlert::Emergency);  // a drop straight to 3% says the most urgent thing once
        assert(at(10) == LowAlert::None && at(20) == LowAlert::None);
        l = {};
        assert(at(10, 10) == LowAlert::Low);   // threshold 10: no separate critical step
        assert(at(5, 10) == LowAlert::Emergency);
        l = {};
        assert(at(5, 20, false) == LowAlert::Low && at(4, 20, false) == LowAlert::None);  // tiers off
        l = {};
        d.charging = true;
        assert(at(5) == LowAlert::None);
        d.charging = false;
        d.asleep = true;
        assert(at(5) == LowAlert::None);
        d.asleep = false;
        assert(at(5, kDisabled) == LowAlert::None);
    }
    {   // "Fully charged" (PR #3946)
        DeviceStatus d;
        d.charging = true;
        bool warned = false;
        d.percent = 100;
        assert(!ShouldNotifyCharged(d, -1, warned) && warned);   // already full when first seen
        d.charging = false; d.percent = 99;
        assert(!ShouldNotifyCharged(d, 100, warned) && !warned);  // unplugged: re-armed
        d.charging = true; d.percent = 98;
        assert(!ShouldNotifyCharged(d, 99, warned));
        d.percent = 100;
        assert(ShouldNotifyCharged(d, 98, warned));
        assert(!ShouldNotifyCharged(d, 100, warned));             // once per charge
        d.charging = false; d.percent = 95;
        ShouldNotifyCharged(d, 100, warned);
        d.charging = true; d.full = true; d.percent = 96;
        assert(ShouldNotifyCharged(d, 95, warned));               // the device's own full flag counts
        d.full = false; d.charging = false; d.percent = 90;
        ShouldNotifyCharged(d, 96, warned);
        d.charging = true; d.percent = 100; d.asleep = true;
        assert(!ShouldNotifyCharged(d, 99, warned));              // stale reading
        // Coarse 4/4 levels must never fire charged or charge-limit alerts even via direct helpers.
        d.asleep = false; d.levelText = L"4/4"; d.percent = 100; d.charging = true;
        warned = false;
        assert(!ShouldNotifyCharged(d, 75, warned) && !warned);
        d.levelText = L"3/4"; d.percent = 75;
        bool limitWarned = false;
        assert(!ShouldNotifyChargeLimit(d, 80, 50, limitWarned) && !limitWarned);
        d.levelText = L"4/4"; d.percent = 100;
        assert(!ShouldNotifyChargeLimit(d, 80, 75, limitWarned) && !limitWarned);
        d.levelText.clear();
    }

    {
        State a;
        DeviceStatus d;
        auto poll=[&](int value,bool charging=false,bool gap=false,bool visible=true,bool enabled=true){
            d.percent=value;
            d.charging=charging;
            return Evaluate(d,a,20,true,enabled,80,visible,gap);
        };
        assert(poll(20).low==LowAlert::Low);
        assert(poll(20,true).low==LowAlert::None);
        assert(poll(20).low==LowAlert::None);
        assert(poll(10).low==LowAlert::Critical);
        assert(poll(5).low==LowAlert::Emergency);
        a.interrupt();
        assert(poll(4).low==LowAlert::None);
        poll(15,true);
        assert(poll(13).low==LowAlert::None);
        assert(poll(10).low==LowAlert::Critical);
        poll(25,true);
        assert(poll(20).low==LowAlert::Low);
        d.levelText=L"Low";
        assert(poll(2).low==LowAlert::None);
        assert(!poll(100,true).charged);
        d.levelText.clear();
        assert(!poll(100,true).charged);
        poll(60);
        assert(!poll(90,true).limit);
        poll(50);
        poll(79,true);
        assert(poll(81,true).limit);
        assert(!poll(82,true).limit);
        assert(!poll(98).charged);
        assert(!poll(100,true).charged);
        poll(70);
        poll(75,true);
        auto jump=poll(100,true);
        assert(jump.charged && !jump.limit);
        assert(!poll(100,true).charged);
        for(int reason=0;reason<8;++reason){
            poll(60);
            poll(78,true);
            if(reason==0)a.interrupt();
            if(reason==1){d.asleep=true;poll(79,true);d.asleep=false;}
            if(reason==2){d.connected=false;poll(79,true);d.connected=true;}
            if(reason==3)poll(-1,true);
            if(reason==4)poll(79,true,false,false);
            if(reason==5)d.via=L"USB";
            if(reason==6){d.levelText=L"Full";poll(79,true);d.levelText.clear();}
            assert(!poll(100,true,reason==7).charged);
        }
        poll(65);
        poll(72,true);
        d.full=true;
        auto flagged=poll(96,false);
        assert(flagged.charged && !flagged.limit);
        d.full=false;
        poll(75);
        poll(79,true);
        assert(!poll(100,true,false,true,false).charged);
        assert(!poll(100,true).charged);
        poll(70);
        a.shortRuntime=true;
        a.interrupt();
        poll(69);
        assert(a.shortRuntime);
        poll(69,true);
        assert(!a.shortRuntime);
        d.name=L"Redmi Buds 6";
        poll(93);
        d.batteries={{L"Left",95,true},{L"Right",96,true},{L"Case",100,true}};
        assert(!poll(95,true).charged);
        d.batteries={{L"Left",100,true},{L"Case",100,true}};
        assert(!poll(100,true).charged);
        d.batteries={{L"Left",100,true},{L"Right",98,true}};
        assert(!poll(98,true).charged);
        d.batteries[1].percent=100;
        assert(poll(100,true).charged);
        assert(!poll(100,true).charged);
    }
    std::puts("Smart Battery Alerts: tiers, cable bounce, gaps, limits, full, Redmi pair passed");
}
