#include "../src/personal_devices.h"
#include <cassert>
#include <cstdio>
using namespace endpoint_check;
int main(){
    assert(!request(0,1)&&!request(5,1)&&!request(1,0));
    DeviceStatus kb,usb,privateDevice;
    kb.key=L"rongyuan:3151:5038:kb";kb.name=L"2.4G Wireless Keyboard";kb.percent=49;
    usb.key=L"vgn:3151:502F:rongyuan";usb.name=L"IROK MG68 MAX";usb.percent=42;usb.charging=true;
    privateDevice.key=L"bt:private";privateDevice.name=L"private";privateDevice.detail=L"private";
    for(bool reverse:{true,false}){
        Capture c(request(1,123));
        std::vector<DeviceStatus> list{kb,usb,privateDevice};
        if(reverse)std::swap(list[0],list[1]);
        {
            ScopedCapture scope(c);
            PersonalDevices(list);
        }
        assert(current==nullptr&&c.sources.size()==2);
        auto chosen=DedupeByKey(list);
        assert(chosen.size()==2&&chosen[0].percent==42&&chosen[0].endpointLabel==L"USB 3151:502F");
        auto out=json(c,chosen);
        assert(out.find("private")==std::string::npos&&out.find("3151:5038")!=std::string::npos);
        if(!reverse)puts(out.c_str());
    }
    usb.percent=-1;
    Capture missing(request(1,124));
    std::vector<DeviceStatus> list{usb,kb};
    {ScopedCapture scope(missing);PersonalDevices(list);}
    assert(list.front().percent==49);
    puts(json(missing,DedupeByKey(list)).c_str());
    Capture pad(request(3,125));
    DeviceStatus x;x.key=L"personal:chike";x.via=L"XInput";x.percent=60;x.levelText=L"Medium";
    list={x};
    {ScopedCapture scope(pad);PersonalDevices(list);}
    auto out=json(pad,list);
    assert(out.find("Medium")!=std::string::npos&&out.find("\"percent\":60")==std::string::npos);
    puts(out.c_str());
    {
        Capture pad4(request(3,128));
        DeviceStatus k;k.key=L"personal:chike";k.via=L"KeyLinker HID";k.percent=100;k.levelText=L"4/4";k.charging=true;
        std::vector<DeviceStatus> kl{k};
        {ScopedCapture scope(pad4);PersonalDevices(kl);}
        auto kout=json(pad4,kl);
        assert(kl[0].endpointLabel==L"KeyLinker 413D:2131");
        assert(kout.find("\"levelText\":\"4/4\"")!=std::string::npos);
        assert(kout.find("\"percent\":null")!=std::string::npos);
        assert(kout.find("\"full\":false")!=std::string::npos);
        assert(kout.find("\"charging\":true")!=std::string::npos);
        assert(kout.find("100")==std::string::npos);
    }
    Capture mouse(request(4,126));DeviceStatus m;m.key=L"rog:1A94:ms";m.percent=100;
    {ScopedCapture scope(mouse);m.via=L"ROG Omni Receiver";captureMouse(m);
        m.via=L"USB cable";m.charging=true;captureMouse(m);}
    assert(mouse.sources.size()==2);
    puts(json(mouse,{m}).c_str());
    Capture headset(request(2,127));
    DeviceStatus h;h.key=L"hid:0D8C:0334";h.percent=29;
    DeviceStatus other;other.key=L"hid:379A:6600";other.asleep=true;other.percent=100;
    list={other,h};
    {ScopedCapture scope(headset);headset.pass=2;PersonalDevices(list);}
    assert(DedupeByKey(list).size()==2&&list.back().percent==29&&list.front().asleep);
    puts(json(headset,DedupeByKey(list)).c_str());
    Capture off(0);assert(json(off,list).empty());
}
