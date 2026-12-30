#pragma once
#include "../devices.h"
#include <cstdint>
#include <string>
#include <vector>
namespace chike {
// Validate KeyLinker transport envelope (81 F9 AA BB CC payload[10..20]) and correlate AA with expectedSeq.
// Payload length >= 10 guarantees descrambled byte[8] falls inside stage-3 payload (4..len-2), not the trailing byte.
inline bool extractReplyHex(const std::vector<std::uint8_t>& report, int n, std::uint8_t expectedSeq, std::wstring& hexOut) {
    hexOut.clear();
    if (n < 15 || n > static_cast<int>(report.size())) return false;
    if (report[0] != 0x81 || report[1] != 0xF9) return false;
    if (report[2] != expectedSeq || report[3] != 0x00) return false;
    const int len = report[4];
    if (len < 10 || len > 20 || 5 + len > n) return false;
    static constexpr wchar_t digits[] = L"0123456789ABCDEF";
    hexOut.reserve(static_cast<size_t>(len) * 2);
    for (int j = 5; j < 5 + len; ++j) {
        hexOut += digits[report[j] >> 4];
        hexOut += digits[report[j] & 15];
    }
    return true;
}

// Vendor battery API returns 1..4 charging and 5..8 discharging.
// percent is exclusively a bar position and must not be used for estimates.
inline bool reading(int value,DeviceStatus& s){
    if(value<1||value>8)return false;
    int bars=(value-1)%4+1;
    s.kind=DeviceKind::Gamepad;
    s.key=L"personal:chike";
    s.name=L"炽壳 魔术师";
    s.via=L"KeyLinker HID";
    s.levelText=std::to_wstring(bars)+L"/4";
    s.percent=bars*25;
    s.full=false;
    s.charging=value<=4;
    s.graceSec=1800;
    return true;
}
}
