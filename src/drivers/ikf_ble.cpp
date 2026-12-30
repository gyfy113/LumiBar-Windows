// iKF-V11 MAX passive BLE battery reader while using the 2.4 GHz receiver (0D8C:0334).
// The 2.4 GHz USB receiver does not expose battery telemetry, but the headset broadcasts its
// real battery percentage every ~300 ms over BLE ("iKF-V11 Max-App", Company ID 0xCC12) even in
// pure 2.4 GHz mode. Listening is strictly passive: no pairing, no GATT connection, zero audio impact.
#include "drivers.h"
#include "ble_adverts.h"
#include "ikf_ble.h"

#include <map>
#include <string>

namespace {

SRWLOCK g_lock = SRWLOCK_INIT;

struct Entry {
    int percent = -1;
    int rssi = -127;
    ULONGLONG tick = 0;
    std::wstring name;
};

std::map<UINT64, Entry> g_entries;

// Headset broadcasts every ~300 ms while powered on in 2.4 GHz mode and stops immediately when
// powered off or switched to USB wired mode (379A:6600).

bool LookupFresh(int& percentOut) {
    const ULONGLONG now = GetTickCount64();
    int bestPct = -1;
    int bestRssi = -1000;
    ULONGLONG bestTick = 0;
    AcquireSRWLockShared(&g_lock);
    for (const auto& kv : g_entries) {
        const Entry& e = kv.second;
        if (e.percent < 0 || !ikf_ble::Fresh(now, e.tick)) continue;
        if (!ikf_ble::NameAllowed(e.name)) continue;
        // Prefer strongest signal (closest headset); tie-break by newest timestamp.
        if (bestPct < 0 || e.rssi > bestRssi || (e.rssi == bestRssi && e.tick > bestTick)) {
            bestPct = e.percent;
            bestRssi = e.rssi;
            bestTick = e.tick;
        }
    }
    ReleaseSRWLockShared(&g_lock);
    if (bestPct < 0) return false;
    percentOut = bestPct;
    return true;
}

}  // namespace

void IkfOnAdvert(UINT64 addr, int rssi, const BYTE* data, UINT32 len) {
    int pct = -1;
    if (!ikf_ble::ParseManufacturerData(addr, data, len, pct)) return;
    const ULONGLONG now = GetTickCount64();
    AcquireSRWLockExclusive(&g_lock);
    Entry& e = g_entries[addr];
    e.percent = pct;
    e.rssi = rssi;
    e.tick = now;
    ReleaseSRWLockExclusive(&g_lock);
}

void IkfOnLocalName(UINT64 addr, const std::wstring& name) {
    if (!addr || name.empty()) return;
    AcquireSRWLockExclusive(&g_lock);
    auto it = g_entries.find(addr);
    if (it != g_entries.end()) {
        it->second.name = name;
    } else if (name.rfind(L"iKF-V11", 0) == 0) {
        g_entries[addr].name = name;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void PollIkfBle(PollContext& ctx, bool* pendingBeacon) {
    if (ctx.IsClaimed(0x0D8C, 0x0334)) return;
    auto colls = ctx.Find(0x0D8C, 0x0334, [](const HidColl&) { return true; });
    if (colls.empty()) return;

    // ADV_IND (0xCC12 manufacturer data) arrives in passive scan; no active scan or watcher restart needed.
    const bool justStarted = EnsureBleWatcher();

    int pct = -1;
    bool ok = LookupFresh(pct);
    if (!ok && justStarted && pendingBeacon) {
        *pendingBeacon = true;
        return;
    }
    const int waitMs = ikf_ble::FirstBeaconWaitMs(justStarted, pendingBeacon != nullptr);
    for (int elapsed = 0; elapsed < waitMs && !ok; elapsed += 50) {
        Sleep(50);
        ok = LookupFresh(pct);
    }
    if (!ok) return;

    DeviceStatus s;
    s.key = L"ble:0D8C:0334";
    s.name = L"iKF-V11 MAX";
    s.kind = DeviceKind::Headset;
    s.via = L"2.4 GHz receiver";
    s.percent = pct;
    s.charging = false;  // never infer charging without verified hardware evidence
    s.connected = true;
    s.graceSec = 0;
    ctx.Add(s, 0x0D8C, 0x0334);
}
