#pragma once
#include <vector>
#include <cstdint>

namespace mg68 {
using Frame = std::vector<uint8_t>;

struct PowerState {
    bool ownPending = false;   // true if our own 0x82 timed out before 0xFC 0x0A
    int stalePolls = 0;        // consecutive polls with status[1]==1 while online
    bool lastCharging = false; // preserved across a single busy poll to avoid flicker
};

// IROK WebHID (hid.irok.cn), Rongyuan wireless transport. Byte 0 is
// Windows' report ID.
inline bool online(const Frame& status) {
    return status.size() >= 8 && status[0] == 0 && status[1] <= 1 &&
           status[2] <= 100 && status[4] == 0 && status[5] == 1 && status[6] == 1;
}

// Never fetch an answer pending before our request on a fresh/stateless poll.
inline bool ready(const Frame& status) {
    return online(status) && status[1] == 0;
}

template<class Exchange>
bool charging(const Frame& status, PowerState& state, Exchange exchange) {
    if (!online(status)) {
        state.stalePolls = 0;
        state.lastCharging = false;
        return false;
    }
    Frame reply;
    auto send = [&](int op, int arg = 0) {
        Frame cmd(65, 0);
        cmd[1] = op;
        cmd[2] = arg;
        cmd[8] = static_cast<uint8_t>(255 - op - arg);
        return exchange(cmd, reply) && reply.size() >= 8 && reply[0] == 0;
    };
    if (status[1] == 1) {
        ++state.stalePolls;
        if (!state.ownPending && state.stalePolls < 2) {
            // Could be WebHID actively reading; skip once without stealing its reply.
            return state.lastCharging;
        }
        // Either our own prior 0x82 reply arrived late, or status[1]==1 stayed
        // latched across two poll intervals (WebHID drains within milliseconds).
        state.ownPending = false;
        state.stalePolls = 0;
        if (!send(0xFC, 10)) return state.lastCharging;
        if (!send(0xF7) || !ready(reply)) return state.lastCharging;
    } else {
        state.ownPending = false;
        state.stalePolls = 0;
    }
    if (!send(0x82)) return false;
    state.ownPending = true;
    for (int attempt = 0; attempt < 18; ++attempt) {
        if (!send(0xF7) || reply[4] != 0 || reply[5] != 1 || reply[1] > 1) return false;
        if (!reply[1]) continue;
        state.ownPending = false;
        if (!send(0xFC, 10) || reply[1] != 0x82 || reply[2] > 100 || reply[3] > 1) return false;
        state.lastCharging = (reply[3] == 1);
        return state.lastCharging;
    }
    return false;
}

template<class Exchange>
bool charging(const Frame& status, Exchange exchange) {
    PowerState state;
    return charging(status, state, exchange);
}
}
