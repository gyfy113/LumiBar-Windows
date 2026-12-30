#include "../src/personal_devices.h"
#include <cassert>
#include <cstdio>
#include "../src/drivers/mg68_power.h"
#include "../src/drivers/chike.h"
#include "../src/drivers/chike_codec.h"
#include "../src/json_output.h"
#include "../src/personal_reading.h"
#include "../src/coarse_level.h"
int main() {
    for(int value=0;value<=9;++value){
        DeviceStatus pad;
        bool ok=chike::reading(value,pad);
        assert(ok==(value>=1&&value<=8));
        if(!ok)continue;
        int bars=(value-1)%4+1;
        assert(pad.percent==bars*25 && pad.levelText==std::to_wstring(bars)+L"/4");
        assert(pad.graceSec==1800);
        assert(coarse_level::IsFourBarLevel(pad.levelText));
        assert(coarse_level::IconLabel(pad.levelText)==std::to_wstring(bars));
        assert(!personal::showFull(pad)&&personal::showCharging(pad)==(value<=4));
        assert(!NeedsChikeLevel(0x413D,0x2131,{pad}));
        auto j=DevicesToJson({pad});
        assert(j.find("\"percent\":null")!=std::string::npos);
        assert(j.find("\"percent\":100")==std::string::npos);
        assert(j.find("\"level\":\""+std::to_string(bars)+"/4\"")!=std::string::npos);
        pad.asleep=true;assert(!personal::showCharging(pad));
    }
    assert(!coarse_level::IsFourBarLevel(L"Full") && !coarse_level::IsFourBarLevel(L"5/4") && !coarse_level::IsFourBarLevel(L"0/4"));
    {
        // KeyLinker reply envelope validation: seq correlation, BB==0, payload len 10..20.
        std::wstring hex;
        std::vector<std::uint8_t> rep(64, 0);
        rep[0]=0x81; rep[1]=0xF9; rep[2]=0x07; rep[3]=0x00; rep[4]=10;
        for(int i=0;i<10;++i) rep[5+i]=std::uint8_t(0xA0+i);
        assert(chike::extractReplyHex(rep, 64, 0x07, hex) && hex.size()==20 && hex.rfind(L"A0A1",0)==0);
        assert(!chike::extractReplyHex(rep, 64, 0x06, hex));  // stale/mismatched AA seq
        rep[3]=0x01; assert(!chike::extractReplyHex(rep, 64, 0x07, hex));  // ACK/init flag BB!=0
        rep[3]=0x00; rep[4]=9; assert(!chike::extractReplyHex(rep, 64, 0x07, hex));  // truncated < 10B
        rep[4]=21; assert(!chike::extractReplyHex(rep, 64, 0x07, hex));  // exceeds 20B max
        rep[4]=12; assert(!chike::extractReplyHex(rep, 16, 0x07, hex));  // 5+12 > n
    }
#if defined(_WIN32) && __has_include("../third_party/chike.h")
    {
        // Across >1 full 64-step cycle, every query is valid 22-hex and consecutive frames differ.
        std::wstring prev;
        for(unsigned step=0;step<70;++step){
            chike::Codec c;
            auto q=c.query(step);
            assert(q.size()==22 && q.find_first_not_of(L"0123456789ABCDEF")==std::wstring::npos);
            if(!prev.empty()) assert(q!=prev);
            prev=q;
        }
        // Same-thread interleaved Codec instances: destroying c1 must not break c0.battery() context activation.
        chike::Codec c0;
        assert(c0.query(0).size()==22);
        {
            chike::Codec c1;
            assert(c1.query(1).size()==22);
        }
        assert(c0.battery(L"")==0 && c0.battery(L"1234")==0 && c0.battery(L"001122334455667788")==0);
        assert(c0.battery(L"0011223344556677889")==0 && c0.battery(L"ZZZZZZZZZZZZZZZZZZZZ")==0);
        // Valid-length 20-hex non-heartbeat payload enters JS eval after c1 destruction cleanly.
        assert(c0.battery(L"00000000000000000000")==0);
    }
#endif
    mg68::Frame status{0,0,99,0,0,1,1,1};
    auto checkPower = [&](int flag, int echo, int level, int delay) {
        int count = 0;
        bool result = mg68::charging(status, [&](const mg68::Frame& cmd, mg68::Frame& reply) {
            assert(cmd.size()==65 && ((cmd[1]+cmd[2]+cmd[8]) & 255)==255);
            reply=status;
            if (++count==1) assert(cmd[1]==130);
            else if(count<=delay+2) {
                assert(cmd[1]==247);
                reply[1]=count==delay+2;
            } else {
                assert(cmd[1]==252 && cmd[2]==10);
                reply[1]=echo; reply[2]=level; reply[3]=flag;
            }
            return true;
        });
        assert(count<=20);
        return result;
    };
    assert(checkPower(1,130,99,5));
    assert(!checkPower(0,130,99,3));
    assert(!checkPower(1,129,99,0));
    assert(!checkPower(1,130,101,0));
    assert(!checkPower(1,130,99,18));
    assert(!checkPower(2,130,99,1));
    for(int index:{1,4,5,6}){
        auto busy=status;busy[index]^=1;
        assert(!mg68::ready(busy));
    }
    assert(!mg68::ready({0,0,99}));
    {
        // Stateful recovery 1: our own 0x82 timed out, leaving a stale reply in status[1]==1.
        // Next poll drains the stale 0x82 reply, confirms status[1]==0, and queries fresh 0x82.
        mg68::PowerState st;
        assert(!mg68::charging(status, st, [&](const mg68::Frame& cmd, mg68::Frame& reply) {
            reply = status;
            if (cmd[1] == 0xF7) reply[1] = 0;  // never answers within 18 polls
            return true;
        }));
        assert(st.ownPending);

        mg68::Frame latched = status;
        latched[1] = 1;
        latched[2] = 91;
        int step = 0;
        bool chg = mg68::charging(latched, st, [&](const mg68::Frame& cmd, mg68::Frame& reply) {
            reply = latched;
            ++step;
            if (step == 1) {
                assert(cmd[1] == 0xFC && cmd[2] == 10);
                reply[1] = 0x82; reply[2] = 67; reply[3] = 0;  // stale old reply drained
            } else if (step == 2) {
                assert(cmd[1] == 0xF7);
                reply[1] = 0;  // receiver now clear
            } else if (step == 3) {
                assert(cmd[1] == 0x82);
            } else if (step == 4) {
                assert(cmd[1] == 0xF7);
                reply[1] = 1;  // fresh reply ready
            } else if (step == 5) {
                assert(cmd[1] == 0xFC && cmd[2] == 10);
                reply[1] = 0x82; reply[2] = 91; reply[3] = 1;  // fresh charging=1
            } else {
                assert(false);
            }
            return true;
        });
        assert(chg && step == 5 && !st.ownPending && st.lastCharging);
    }
    {
        // Stateful recovery 2: external orphaned status[1]==1 (e.g. CLI run or prior crash).
        // Poll 1 skips politely without stealing a potential WebHID reply; Poll 2 drains & recovers.
        mg68::PowerState st;
        st.lastCharging = true;
        mg68::Frame latched = status;
        latched[1] = 1;
        int sent = 0;
        bool p1 = mg68::charging(latched, st, [&](const mg68::Frame&, mg68::Frame&) {
            ++sent;
            return true;
        });
        assert(p1 && sent == 0 && st.stalePolls == 1);  // skipped once, held lastCharging

        int step = 0;
        bool p2 = mg68::charging(latched, st, [&](const mg68::Frame& cmd, mg68::Frame& reply) {
            reply = latched;
            ++step;
            if (step == 1) { assert(cmd[1] == 0xFC && cmd[2] == 10); reply[1] = 0x82; reply[2] = 67; reply[3] = 0; }
            else if (step == 2) { assert(cmd[1] == 0xF7); reply[1] = 0; }
            else if (step == 3) { assert(cmd[1] == 0x82); }
            else if (step == 4) { assert(cmd[1] == 0xF7); reply[1] = 1; }
            else if (step == 5) { assert(cmd[1] == 0xFC && cmd[2] == 10); reply[1] = 0x82; reply[2] = 92; reply[3] = 0; }
            else assert(false);
            return true;
        });
        assert(!p2 && step == 5 && !st.lastCharging && st.stalePolls == 0);
    }
    {
        // Going offline clears stalePolls & lastCharging.
        mg68::PowerState st;
        st.stalePolls = 1;
        st.lastCharging = true;
        auto offlineStatus = status;
        offlineStatus[4] = 1;
        assert(!mg68::charging(offlineStatus, st, [&](const mg68::Frame&, mg68::Frame&) {
            assert(false);
            return false;
        }));
        assert(st.stalePolls == 0 && !st.lastCharging);
    }
    DeviceStatus a,b;
    a.key=L"rongyuan:3151:5038:kb"; a.name=L"2.4G Wireless Keyboard"; a.percent=38;
    b.key=L"vgn:3151:502F:rongyuan"; b.name=L"IROK MG68 MAX"; b.percent=45;
    auto run=[](std::vector<DeviceStatus> v){PersonalDevices(v);return DedupeByKey(v);};
    for(auto v:{run({a,b}),run({b,a})}) {
        assert(v.size()==1 && v[0].percent==45 && !v[0].charging && v[0].key==L"personal:mg68");
    }
    a.charging=true;
    assert(run({a,b})[0].percent==45 && !run({a,b})[0].charging);
    b.asleep=true;
    assert(run({b,a})[0].percent==38);
    b.asleep=false;a.charging=false;
    b.percent=-1; assert(run({b,a})[0].percent==38);
    a.name=L"MonsGeek keyboard";assert(run({a,b}).size()==2);
    a.key=L"hid:0D8C:0334";b.key=L"hid:379A:6600";b.percent=65;b.charging=true;
    auto v=run({a,b});assert(v.size()==2&&v[0].key!=v[1].key&&v[1].charging&&v[1].percent==65);
    assert(!v[0].charging&&v[0].percent==38&&v[0].name!=v[1].name);
    for(unsigned pid:{0x0334u,0x6600u}){
        for(bool reverse:{false,true}){
            std::vector<DeviceStatus> sample{a,b};
            if(reverse)std::swap(sample[0],sample[1]);
            PersonalDevices(sample,pid);
            auto merged=DedupeByKey(sample);
            assert(merged.size()==1&&merged.front().via==L"USB cable");
            assert(merged.front().percent==(pid==0x6600?65:38));
            assert(merged.front().charging==(pid==0x6600));
            sample={pid==0x6600?a:b};
            PersonalDevices(sample,pid);
            assert(sample.front().key==merged.front().key&&sample.front().via==L"2.4 GHz receiver");
        }
    }
    auto offline=b;offline.percent=-1;
    std::vector<DeviceStatus> fallback{offline,a};
    PersonalDevices(fallback,0x6600);
    assert(fallback.front().percent==38&&!fallback.front().charging);
    assert(run({a,b}).size()==2);
    puts("iKF separate until confirmed, both cable directions, stable key, wireless fallback OK");
    auto same=b;same.key=L"hsc:379A:6600";same.asleep=true;
    v=run({same,b});assert(v.size()==1&&v[0].percent==65&&!v[0].asleep);
    a.key=L"personal:chike";a.levelText=L"Medium";b.key=L"hid:413D:2131";
    v=run({a,b});assert(v.size()==1 && v[0].levelText.empty());
    a.key=L"xinput:0:0";assert(run({a,b}).size()==2);
    b.key=L"hid:413D:2131";b.percent=-1;
    assert(NeedsChikeLevel(0x413D,0x2131,{b}));
    assert(!NeedsChikeLevel(0x045E,0x028E,{b}));
    a.key=L"personal:chike";a.percent=60;a.levelText=L"Medium";
    v=run({b,a});assert(v.size()==1&&v[0].levelText==L"Medium");
    b.percent=0;assert(!NeedsChikeLevel(0x413D,0x2131,{b}));
    b.asleep=true;assert(NeedsChikeLevel(0x413D,0x2131,{b}));
    a.key=L"hid:0D8C:0334";a.percent=48;a.levelText.clear();
    b.key=L"hid:379A:6600";b.percent=100;b.charging=true;
    v=run({b,a});assert(v.size()==2&&v[1].percent==48&&!v[1].charging&&v[0].asleep);
    b.asleep=false;b.percent=-1;
    v=run({a,b});assert(v.size()==2&&v[0].percent==48&&v[1].percent==-1);
    puts("MG68 + iKF endpoint priority, XInput fallback, unknown/zero and sleep: OK");
}
