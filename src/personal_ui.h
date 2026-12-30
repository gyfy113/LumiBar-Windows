#pragma once
#include <cstdint>
namespace personal {
struct SleepClock {
    std::uint64_t since=0;
    bool expired=false;
    void observe(bool sleeping, std::uint64_t now) {
        if (!sleeping) { since=0; expired=false; }
        else if (!since) since=now;
    }
    bool tick(std::uint64_t now) {
        if (!since || expired || now-since<30000) return false;
        expired=true;
        return true;
    }
};
inline int rank(int pct, bool asleep, bool charging, bool full, bool pinned) {
    if (asleep) return 600;
    const int level=pct<0?101:pct;
    if (!charging && !full && level<=15) return level;
    if (charging && !full) return 110+level;
    return (pinned?220:330)+level;
}
}
