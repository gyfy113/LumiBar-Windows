#include "../src/drivers/ikf_ble.h"
#include "../src/drivers/ble_watcher_state.h"
#include "../src/personal_devices.h"

#include <cassert>
#include <cstdio>

int main() {
    static_assert(ikf_ble::FirstBeaconWaitMs(true,false)==1200);
    static_assert(ikf_ble::FirstBeaconWaitMs(true,true)==0);
    static_assert(ikf_ble::FirstBeaconWaitMs(false,false)==0);
    static_assert(ikf_ble::Fresh(15001,1) && !ikf_ble::Fresh(15002,1));
    static_assert(!ikf_ble::Fresh(1,0) && !ikf_ble::Fresh(1,2));
    constexpr uint64_t kAddr = 0x021122334455ULL;
    // Anonymized payload before charging: 0x5A = 90%
    uint8_t p90[18] = {
        0x3F, 0x77, 0x5A, 0x00, 0x00, 0xF0,
        0x02, 0x11, 0x22, 0xAA, 0xBB, 0xCC,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    int pct = -1;
    assert(ikf_ble::ParseManufacturerData(kAddr, p90, sizeof(p90), pct) && pct == 90);

    // Anonymized payload after 2-minute charge: 0x64 = 100% (both 0xF0 and 0xB0 state flags observed)
    uint8_t p100[18];
    for (int i = 0; i < 18; ++i) p100[i] = p90[i];
    p100[2] = 0x64;
    assert(ikf_ble::ParseManufacturerData(kAddr, p100, sizeof(p100), pct) && pct == 100);
    p100[5] = 0xB0;
    assert(ikf_ble::ParseManufacturerData(kAddr, p100, sizeof(p100), pct) && pct == 100);
    p100[5] = 0xF0;

    // Boundary 0% valid; >100 or high-bit (unverified) rejected.
    p100[2] = 0x00;
    assert(ikf_ble::ParseManufacturerData(kAddr, p100, sizeof(p100), pct) && pct == 0);
    p100[2] = 0x65;
    assert(!ikf_ble::ParseManufacturerData(kAddr, p100, sizeof(p100), pct));
    p100[2] = 0xE4;  // 100 | 0x80: unverified charging bit rejected until hardware-confirmed
    assert(!ikf_ble::ParseManufacturerData(kAddr, p100, sizeof(p100), pct));

    // Wrong length, header, flags, OUI mismatch, or non-zero trailing bytes rejected.
    assert(!ikf_ble::ParseManufacturerData(kAddr, p90, 17, pct));
    assert(!ikf_ble::ParseManufacturerData(kAddr, nullptr, 18, pct));
    uint8_t bad[18];
    for (int i = 0; i < 18; ++i) bad[i] = p90[i];
    bad[0] = 0x3E; assert(!ikf_ble::ParseManufacturerData(kAddr, bad, 18, pct));
    bad[0] = 0x3F; bad[5] = 0xF1; assert(!ikf_ble::ParseManufacturerData(kAddr, bad, 18, pct));
    bad[5] = 0xF0; bad[6] = 0xAA; assert(!ikf_ble::ParseManufacturerData(kAddr, bad, 18, pct));
    bad[6] = p90[6]; bad[17] = 0x01; assert(!ikf_ble::ParseManufacturerData(kAddr, bad, 18, pct));

    // Name filter accepts empty (passive scan) or iKF-V11* and rejects other devices.
    assert(ikf_ble::NameAllowed(L""));
    assert(ikf_ble::NameAllowed(L"iKF-V11 Max-App"));
    assert(!ikf_ble::NameAllowed(L"OtherHeadset-App"));

    // PersonalDevices canonicalizes ble:0D8C:0334 into personal:ikf:0D8C:0334.
    DeviceStatus d;
    d.key = L"ble:0D8C:0334";
    d.name = L"iKF-V11 MAX";
    d.kind = DeviceKind::Headset;
    d.via = L"2.4 GHz receiver";
    d.percent = 90;
    d.connected = true;
    std::vector<DeviceStatus> list{ d };
    PersonalDevices(list, 0x6600);
    assert(list.size() == 1);
    assert(list[0].key == L"personal:ikf:0D8C:0334");
    assert(list[0].name == L"iKF-V11 MAX");
    assert(list[0].via == L"2.4 GHz receiver");
    assert(list[0].percent == 90 && !list[0].charging);

    // BLE watcher recovery state machine (boot with BT off, BT toggle off/on, active mode switch).
    using ble_watcher::Action;
    using ble_watcher::NextAction;
    assert(NextAction(false, ble_watcher::kCreated, false, false) == Action::Recreate);
    assert(NextAction(true, ble_watcher::kCreated, false, false) == Action::Start);
    assert(NextAction(true, ble_watcher::kStopped, false, false) == Action::Start);
    assert(NextAction(true, ble_watcher::kAborted, false, false) == Action::Recreate);
    assert(NextAction(true, ble_watcher::kStarted, false, false) == Action::KeepRunning);
    assert(NextAction(true, ble_watcher::kStopping, false, false) == Action::KeepRunning);
    assert(NextAction(true, ble_watcher::kStarted, true, false) == Action::StopForActiveMode);
    assert(NextAction(true, ble_watcher::kStopping, true, false) == Action::KeepRunning);
    assert(NextAction(true, ble_watcher::kStopped, true, false) == Action::Start);
    assert(NextAction(true, ble_watcher::kCreated, true, false) == Action::Start);
    assert(NextAction(true, ble_watcher::kAborted, true, true) == Action::Recreate);

    puts("iKF BLE passive parser, personal mapping and watcher recovery OK");
    return 0;
}
