#pragma once
#include "devices.h"
#include "endpoint_check.h"

inline bool LiveBattery(const DeviceStatus& d){
    return d.connected && !d.asleep && d.percent>=0 && d.percent<=100;
}
// A claimed HID collection may have exposed an empty generic battery field.
// Only allow the precisely identified controller to try an XInput fallback.
inline bool NeedsChikeLevel(unsigned vid,unsigned pid,const std::vector<DeviceStatus>& list){
    if(vid!=0x413D||pid!=0x2131)return false;
    for(const auto& s:list)
        if((s.key==L"hid:413D:2131"||s.key==L"personal:chike")&&LiveBattery(s))return false;
    return true;
}

// Local profile for this PC. Never generate a battery measurement or infer
// charging solely from an enumerated cable. Group only recognized endpoints.
inline void PersonalDevices(std::vector<DeviceStatus>& list,unsigned ikfCable=0) {
    for (auto& d : list) {
        std::wstring original;
        if(endpoint_check::current)original=d.key;
        bool cable = d.key == L"vgn:3151:502F:rongyuan" || d.key == L"hid:3151:502F";
        bool receiver = d.key == L"rongyuan:3151:5038:kb" || d.key == L"hid:3151:5038";
        if ((cable && d.name.find(L"MG68") != std::wstring::npos) ||
            (receiver && (d.name == L"2.4G Wireless Keyboard" || d.name.find(L"MG68") != std::wstring::npos))) {
            d.name = L"IROK MG68 MAX";
            d.key = L"personal:mg68";
            d.kind = DeviceKind::Keyboard;
            d.via = cable ? L"USB cable" : L"2.4 GHz receiver";
        } else if (d.key == L"hid:0D8C:0334" || d.key == L"hid:379A:6600" ||
                   d.key == L"hsc:0D8C:0334" || d.key == L"hsc:379A:6600" ||
                   d.key == L"ble:0D8C:0334") {
            d.name = L"iKF-V11 MAX";
            d.kind = DeviceKind::Headset;
            // Only join the products after a confirmed plug/unplug comparison.
            bool first=d.key.find(L"0D8C:0334")!=std::wstring::npos;
            if(ikfCable==0x0334||ikfCable==0x6600){
                d.via=(first==(ikfCable==0x0334))?L"USB cable":L"2.4 GHz receiver";
                first=ikfCable==0x6600; // retain receiver history when plugged in
            }
            d.key=first?L"personal:ikf:0D8C:0334":L"personal:ikf:379A:6600";
        } else if (d.key == L"hid:413D:2131" || d.key == L"personal:chike") {
            d.name = L"炽壳 魔术师";
            d.kind = DeviceKind::Gamepad;
            d.key = L"personal:chike";
        } else continue;
        endpoint_check::capturePersonal(d,original);
    }
    bool ikfA=false,ikfB=false;
    for(const auto& d:list){
        ikfA|=d.key==L"personal:ikf:0D8C:0334";
        ikfB|=d.key==L"personal:ikf:379A:6600";
    }
    if(ikfA&&ikfB)for(auto& d:list){
        if(d.key==L"personal:ikf:0D8C:0334")d.name+=L" (0334)";
        if(d.key==L"personal:ikf:379A:6600")d.name+=L" (6600)";
    }
    // DedupeByKey keeps the first entry. Put a live, precise reading first.
    auto rank = [](const DeviceStatus& d) {
        if (!LiveBattery(d)) return !d.connected?0:d.asleep?1:2;
        // Live precise USB values take precedence even if a receiver still says charging.
        return 4 + 8 * d.levelText.empty() + 2 * (d.charging || d.full) + 4 * (d.via == L"USB cable");
    };
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].key.find(L"personal:") != 0) continue;
        for (size_t j = i+1; j < list.size(); ++j)
            if (list[i].key == list[j].key && rank(list[j]) > rank(list[i])) std::swap(list[i],list[j]);
    }
}
