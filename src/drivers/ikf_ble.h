#pragma once
// Pure-logic parser for iKF-V11 MAX passive BLE advertisements (Company ID 0xCC12).
// Hardware-verified on iKF-V11 MAX in pure 2.4 GHz mode ("iKF-V11 Max-App"):
//   AD 0xFF raw (20 B): 12 CC | 3F 77 [PCT] 00 00 F0 [MAC0..5] 00 00 00 00 00 00
// WinRT GetManufacturerDataByCompanyId(0xCC12) strips the 2-byte Company ID,
// delivering the remaining 18 bytes:
//   [0..1]   = 0x3F 0x77  model header
//   [2]      = battery %  0..100 (verified 0x5A=90% before charge -> 0x64=100% after charge,
//                         matching official iKF mobile app)
//   [3..4]   = 0x00 0x00  unused single-battery over-ear slots
//   [5]      = live state bitmask (observed 0xF0 idle and 0xB0 in call/mode change)
//   [6..11]  = 6-byte classic BT MAC sharing top 3 OUI bytes with BLE advertiser addr
//   [12..17] = 0x00 * 6
// Passive listen only: never connects, pairs, or touches audio endpoints.
#include <cstddef>
#include <cstdint>
#include <string>

namespace ikf_ble {

inline constexpr uint16_t kCompanyId = 0xCC12;
inline constexpr size_t kPayloadLen = 18;

constexpr int FirstBeaconWaitMs(bool justStarted, bool gui) {
    return justStarted && !gui ? 1200 : 0;
}
constexpr bool Fresh(uint64_t now, uint64_t tick) {
    return tick && now >= tick && now - tick <= 15000;
}

inline bool NameAllowed(const std::wstring& name) {
    return name.empty() || name.rfind(L"iKF-V11", 0) == 0;
}

inline bool ParseManufacturerData(uint64_t bleAddr, const uint8_t* data, size_t len, int& percentOut) {
    percentOut = -1;
    if (!data || len != kPayloadLen) return false;
    if (data[0] != 0x3F || data[1] != 0x77) return false;
    if (data[2] > 100) return false;  // reject unknown/unverified high-bit or out-of-range values
    if (data[3] != 0x00 || data[4] != 0x00) return false;
    if ((data[5] & 0x0F) != 0x00) return false;  // high-nibble status flags (0xF0 / 0xB0)
    // Embedded classic BT MAC must be non-zero and share top 3 OUI bytes with the BLE advertiser address.
    bool macNonZero = false;
    for (size_t i = 6; i < 12; ++i) macNonZero |= (data[i] != 0);
    if (!macNonZero) return false;
    if (bleAddr != 0) {
        const uint8_t oui0 = static_cast<uint8_t>((bleAddr >> 40) & 0xFF);
        const uint8_t oui1 = static_cast<uint8_t>((bleAddr >> 32) & 0xFF);
        const uint8_t oui2 = static_cast<uint8_t>((bleAddr >> 24) & 0xFF);
        if (data[6] != oui0 || data[7] != oui1 || data[8] != oui2) return false;
    }
    for (size_t i = 12; i < kPayloadLen; ++i) {
        if (data[i] != 0x00) return false;
    }
    percentOut = static_cast<int>(data[2]);
    return true;
}

}  // namespace ikf_ble
