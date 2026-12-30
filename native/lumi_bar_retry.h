#pragma once
#include <cstdint>

namespace lumi::shell {
// Only the UI thread updates this state. Failures belong to one taskbar instance.
struct BarRetry {
    std::uintptr_t window = 0;
    unsigned long pid = 0;
    unsigned failures = 0;
    std::uint64_t due = 0;
    std::uint64_t settlingUntil = 0;
    // Explorer can publish the HWND before its XAML island is usable.
    // Bound this grace period to one per shell, even on repeated broadcasts.
    void trayReady(std::uint64_t now) {
        if (!settlingUntil) settlingUntil = now + 15000;
    }
    bool paused() const { return failures >= 3; }

    bool observe(std::uintptr_t hwnd, unsigned long process, std::uint64_t now) {
        if (!hwnd || !process || (window == hwnd && pid == process)) return false;
        bool replaced = window != 0;
        window = hwnd;
        pid = process;
        failures = 0;
        settlingUntil = 0;
        due = replaced ? now + 2500 : now;
        return replaced;
    }
    void exited(unsigned long code, std::uint64_t now, std::uint64_t elapsed) {
        if (elapsed > 60000) failures = 0;
        // TB/high contrast, shell replacement and a locked session are transient.
        if (code == 2) due = now + 15000;
        else if (code == 8 || (code == 5 && now < settlingUntil)) due = now + 2500;
        else if (code == 9) due = now;
        else {
            ++failures;
            due = now + (failures == 1 ? 5000 : 30000);
        }
    }
    bool ready(std::uint64_t now) const { return window && !paused() && now >= due; }
};
}
