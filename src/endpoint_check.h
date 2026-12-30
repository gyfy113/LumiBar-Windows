#pragma once
#include "devices.h"
#include <atomic>
#include <cstdint>
#include <string>

// Explicit diagnostic requests only. The worker owns the capture during a normal
// poll; no secondary HID handles, Bluetooth requests, or separate polling thread.
namespace endpoint_check {
inline constexpr const wchar_t* profiles[]={L"",L"personal:mg68",L"personal:ikf",L"personal:chike",L"rog:1A94:ms"};
inline bool valid(unsigned profile){return profile>0 && profile<5;}
inline std::atomic<uint64_t> pending{0};
inline uint64_t request(unsigned profile,uint32_t ticket){
    return valid(profile)&&ticket?(uint64_t(ticket)<<8)|profile:0;
}
struct Sample {
    std::wstring path;
    int percent;
    std::wstring level;
    bool connected,asleep,charging,full;
    unsigned pass;
};
struct Capture {
    unsigned profile=0;
    uint32_t ticket=0;
    unsigned pass=1;
    std::vector<Sample> sources;
    explicit Capture(uint64_t req):profile(unsigned(req&255)),ticket(uint32_t(req>>8)){}
    bool accepts(const DeviceStatus& d) const {
        if(!valid(profile)||!ticket||d.unsupported)return false;
        if(profile==2)return d.key==L"personal:ikf:0D8C:0334"||d.key==L"personal:ikf:379A:6600";
        return d.key==profiles[profile];
    }
    void add(const DeviceStatus& d,const std::wstring& path){
        if(!accepts(d)||path.empty()||sources.size()>=32)return;
        sources.push_back({path,d.percent,d.levelText,d.connected,d.asleep,d.charging,d.full,pass});
    }
};
inline thread_local Capture* current=nullptr;
struct ScopedCapture {
    explicit ScopedCapture(Capture& capture){
        if(valid(capture.profile))current=&capture;
    }
    ~ScopedCapture(){current=nullptr;}
    ScopedCapture(const ScopedCapture&)=delete;
    ScopedCapture& operator=(const ScopedCapture&)=delete;
};
inline std::wstring mousePath(const DeviceStatus& d){
    if(d.via==L"USB cable")return L"USB 0B05:1A92";
    if(d.via==L"ROG Omni Receiver")return L"Omni 0B05:1ACE";
    return L"ROG 0B05:1A94";
}
inline void captureMouse(const DeviceStatus& d){
    if(current&&current->accepts(d)&&current->profile==4)current->add(d,mousePath(d));
}
inline void capturePersonal(DeviceStatus& d,const std::wstring& original){
    if(!current||!current->accepts(d)||current->profile==4)return;
    // The original key is internal. Emit only explicitly approved interface labels.
    if(current->profile==1)
        d.endpointLabel=d.via==L"USB cable"?L"USB 3151:502F":L"2.4G 3151:5038";
    if(current->profile==2){
        d.endpointLabel=d.via==L"USB cable"?L"USB ":d.via==L"2.4 GHz receiver"?L"2.4G ":L"";
        d.endpointLabel+=original.rfind(L"hsc:",0)==0?L"HeadsetControl ":original.rfind(L"ble:",0)==0?L"BLE ":L"HID ";
        d.endpointLabel+=original.find(L"0D8C:0334")!=std::wstring::npos?L"0D8C:0334":L"379A:6600";
    }
    if(current->profile==3)
        d.endpointLabel=d.via==L"KeyLinker HID"?L"KeyLinker 413D:2131":original==L"hid:413D:2131"?L"HID 413D:2131":L"XInput 413D:2131";
    current->add(d,d.endpointLabel);
}
std::string json(const Capture& capture,const std::vector<DeviceStatus>& chosen);
bool write(const Capture& capture,const std::vector<DeviceStatus>& chosen);
}
