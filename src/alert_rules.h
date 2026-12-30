#pragma once
// Pure, portable policy for per-device low-battery notifications.
// No HID access, Windows dependencies, timers or disk/network writes.
#include "devices.h"

#include <map>
#include <string>

namespace alerts {
constexpr int kDefaultThreshold = 20;
constexpr int kUseDefault = -2;   // no per-device override persisted
constexpr int kDisabled = -1;     // notifications disabled for this device
constexpr int kThresholds[] = {5, 10, 15, 20, 25, 30, 35, 40};
constexpr int kThresholdCount = sizeof(kThresholds) / sizeof(kThresholds[0]);

inline bool ValidOverride(int value) {
    if (value == kDisabled) return true;
    for (int threshold : kThresholds)
        if (value == threshold) return true;
    return false;
}

inline int OverrideFor(const std::map<std::wstring, int>& overrides, const std::wstring& key) {
    const auto it = overrides.find(key);
    return it == overrides.end() ? kUseDefault : it->second;
}

// defaultThreshold: the "Default battery alert" level, used when the device has no override.
inline int EffectiveThreshold(const std::map<std::wstring, int>& overrides, const std::wstring& key,
                              int defaultThreshold = kDefaultThreshold) {
    int value = OverrideFor(overrides, key);
    return value == kUseDefault ? defaultThreshold : value;
}

// This is invoked only for a fresh poll result. Unknown, sleeping and disconnected
// readings don't reset the latch: a transient missing report must not spam alerts.
inline bool ShouldNotify(const DeviceStatus& s, int threshold, bool& warned) {
    if (threshold == kDisabled) { warned = false; return false; }
    if (!s.connected || s.asleep || s.percent < 0 || s.percent > 100) return false;
    if (s.charging) { warned = false; return false; }
    if (s.percent > threshold + 10) { warned = false; return false; }
    if (s.percent <= threshold && !warned) {
        warned = true;
        return true;
    }
    return false;
}

// Tiered low-battery alerts (PR #3946): the device's threshold, then 10% (when the threshold is above it)
// and 5%. A brief cable connection at the same level must not re-arm an alert.
enum class LowAlert { None, Low, Critical, Emergency };
struct LowLatch { bool low = false, critical = false, emergency = false; };
constexpr int kCriticalLevel = 10, kEmergencyLevel = 5;

inline LowAlert EvaluateLow(const DeviceStatus& s, int threshold, LowLatch& l, bool tiers = true) {
    if (threshold == kDisabled) { l = {}; return LowAlert::None; }
    if (!s.connected || s.asleep || s.percent < 0 || s.percent > 100) return LowAlert::None;
    if (!s.levelText.empty()) return LowAlert::None;
    if (s.full || s.percent > threshold + 10) { l = {}; return LowAlert::None; }
    if (s.charging) {
        if (s.percent >= threshold + 5) l.low = false;
        if (s.percent >= kCriticalLevel + 5) l.critical = false;
        if (s.percent >= kEmergencyLevel + 5) l.emergency = false;
        return LowAlert::None;
    }
    if (tiers && s.percent <= kEmergencyLevel && !l.emergency) {
        l.emergency = l.critical = l.low = true;
        return LowAlert::Emergency;
    }
    if (tiers && threshold > kCriticalLevel && s.percent <= kCriticalLevel && !l.critical) {
        l.critical = l.low = true;
        return LowAlert::Critical;
    }
    if (s.percent <= threshold && !l.low) {
        l.low = true;
        return LowAlert::Low;
    }
    return LowAlert::None;
}

// "Fully charged" (PR #3946): once per charge, only when the level is seen reaching full while charging,
// so a device already full on its charger when the app starts says nothing. Re-armed when unplugged.
inline bool ShouldNotifyCharged(const DeviceStatus& s, int previousPercent, bool& warned) {
    if (!s.connected || s.asleep || s.percent < 0 || s.percent > 100 || !s.levelText.empty()) return false;
    if (!s.charging && !s.full) { warned = false; return false; }
    bool full = s.full || s.percent >= 100;
    if (!warned && full && previousPercent >= 0 && previousPercent < 100) {
        warned = true;
        return true;
    }
    if (full) warned = true;  // already full when first seen: wait for the next charge
    return false;
}

// "Unplug to save the battery": charging past `limit` (e.g. 80%) wears a lithium battery faster, so the
// app can say when the level crosses it. Only when it is seen crossing (previous reading below the limit),
// so starting the app on a device already at 90% says nothing; once per charge, re-armed when unplugged
// or after the level drops 5 points below the limit. A jump straight to 100% is left to "fully charged".
constexpr int kChargeLimits[] = {80, 85, 90};
constexpr int kChargeLimitCount = sizeof(kChargeLimits) / sizeof(kChargeLimits[0]);

inline bool ShouldNotifyChargeLimit(const DeviceStatus& s, int limit, int previousPercent, bool& warned) {
    if (limit <= 0) { warned = false; return false; }
    if (!s.connected || s.asleep || s.percent < 0 || s.percent > 100 || !s.levelText.empty()) return false;
    if (!s.charging || s.percent < limit - 5) { warned = false; return false; }
    if (!warned && s.percent >= limit && s.percent < 100 && previousPercent >= 0 && previousPercent < limit) {
        warned = true;
        return true;
    }
    return false;
}
// Keep per-device latches across temporary removal, but never compare samples
// across missing polls, sleep, hidden devices, or a change of transport.
struct State {
    LowLatch low;
    bool charged=false, limit=false, shortRuntime=false;
    int previous=-1;
    std::wstring via;
    void interrupt() { previous=-1; }
};
struct Decision {
    LowAlert low=LowAlert::None;
    bool charged=false, limit=false;
};

inline bool CompleteBuds(const DeviceStatus& s) {
    if (s.name.find(L"Redmi Buds 6")==std::wstring::npos) return true;
    bool left=false, right=false;
    for (const auto& b:s.batteries) {
        if (b.percent<0 || b.percent>100 || !(b.charging || b.full)) continue;
        if ((b.name==L"Left" || b.name==L"Right") && b.percent<s.percent && !b.full) continue;
        if ((b.name==L"Left" || b.name==L"Right") && s.full && !b.full && b.percent!=100) continue;
        if (b.name==L"Left") left=true;
        if (b.name==L"Right") right=true;
    }
    return left && right;
}

inline Decision Evaluate(const DeviceStatus& s, State& state, int threshold, bool tiers,
                         bool enableFull, int limit, bool visible, bool gap) {
    Decision out;
    if (gap || state.via!=s.via) state.interrupt();
    if (!visible || !s.connected || s.asleep || s.unsupported || s.percent<0 ||
        s.percent>100 || !s.levelText.empty()) {
        state.interrupt();
        return out;
    }
    out.low=EvaluateLow(s,threshold,state.low,tiers);
    state.via=s.via;
    if (!s.charging && !s.full) {
        state.interrupt();
        state.charged=state.limit=false;
        return out;
    }
    if (!CompleteBuds(s)) {
        state.interrupt();
        return out;
    }
    state.shortRuntime=false;
    bool full=ShouldNotifyCharged(s,state.previous,state.charged);
    out.charged=enableFull && full;
    if (!s.full && s.percent<100 && !state.charged)
        out.limit=ShouldNotifyChargeLimit(s,limit,state.previous,state.limit);
    state.previous=s.percent;
    return out;
}
}  // namespace alerts
