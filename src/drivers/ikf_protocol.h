#pragma once
// Pure-logic encoder/decoder for the iKF-V11 MAX (C-Media XearONE / CmHIDSDK)
// two-step HID battery protocol discovered via static analysis of XearONE.exe:
//   1. InitBatteryProtocol: 64-byte payload [0x55, 0x65, 0x00, ...] (wait 500 ms)
//   2. RequestBattery:      64-byte payload [0x55, 0x65, 0x01, ...] (wait 200 ms)
//   3. Response frame:      [0x55, 0x65, percentage, chargingState, ...]
//      - chargingState == 0x03 : charging
//      - chargingState == 0x02 : discharging
//      - chargingState == 0x04 : not charging (full if percentage == 100)
//      - chargingState == 0x1A : headset disconnected / battery info lost
//
// NOTE: Kept strictly unwired from PollAllDevices() until confirmed on live
// hardware (0D8C:0334). Do not claim iKF battery support prior to hardware verification.
#include <array>
#include <cstdint>
#include <cstddef>

namespace ikf_protocol {

constexpr uint8_t kHeader0 = 0x55;
constexpr uint8_t kHeader1 = 0x65;
constexpr uint8_t kSubInit = 0x00;
constexpr uint8_t kSubQuery = 0x01;

constexpr uint8_t kStateDischarging = 0x02;
constexpr uint8_t kStateCharging = 0x03;
constexpr uint8_t kStateNotChargingAlt = 0x04;
constexpr uint8_t kStateDisconnected = 0x1A;

// Build a 64-byte report. When reportId == 0x55 (raw CmHIDSDK Write layout),
// byte 0 is 0x55; otherwise reportId is placed at byte 0 followed by 55 65 sub.
inline std::array<uint8_t, 64> BuildCommand(uint8_t reportId, uint8_t subCommand) {
    std::array<uint8_t, 64> buf{};
    if (reportId == kHeader0) {
        buf[0] = kHeader0;
        buf[1] = kHeader1;
        buf[2] = subCommand;
    } else {
        buf[0] = reportId;
        buf[1] = kHeader0;
        buf[2] = kHeader1;
        buf[3] = subCommand;
    }
    return buf;
}

inline std::array<uint8_t, 64> BuildInit(uint8_t reportId = kHeader0) {
    return BuildCommand(reportId, kSubInit);
}

inline std::array<uint8_t, 64> BuildQuery(uint8_t reportId = kHeader0) {
    return BuildCommand(reportId, kSubQuery);
}

enum class Status { Invalid, Disconnected, Reading };

struct Reading {
    Status status = Status::Invalid;
    int percent = -1;
    bool charging = false;
    bool full = false;
};

// Parse either a raw frame [55 65 pct state ...] or a report-ID-prefixed frame
// [reportId 55 65 pct state ...].
inline Reading ParseResponse(const uint8_t* data, size_t len, uint8_t expectedReportId = 0) {
    Reading out;
    if (!data || len < 4) return out;
    size_t off = 0;
    if (expectedReportId != 0 && expectedReportId != kHeader0 && data[0] == expectedReportId) {
        off = 1;
    } else if (data[0] != kHeader0 && len >= 5 && data[1] == kHeader0 && data[2] == kHeader1) {
        off = 1;
    }
    if (len < off + 4) return out;
    if (data[off] != kHeader0 || data[off + 1] != kHeader1) return out;

    const uint8_t pct = data[off + 2];
    const uint8_t state = data[off + 3];
    if (state == kStateDisconnected) {
        out.status = Status::Disconnected;
        return out;
    }
    if (pct > 100) return out;
    if (state == kStateCharging) {
        out.status = Status::Reading;
        out.percent = pct;
        out.charging = true;
        out.full = false;
        return out;
    }
    if (state == kStateDischarging || state == kStateNotChargingAlt) {
        out.status = Status::Reading;
        out.percent = pct;
        out.charging = false;
        out.full = (state == kStateNotChargingAlt && pct == 100);
        return out;
    }
    return out;
}

}  // namespace ikf_protocol
