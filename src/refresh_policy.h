#pragma once
// When to poll again after sign-in, a resume or a device arrival, while battery levels are often not
// readable yet. Plain C++ so it can be tested without Windows.
#include "devices.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace refresh_policy {
// While active, another input can only move the idle deadline later.
// Explicit refresh and stop events still interrupt the wait immediately.
constexpr unsigned long IdleAfterMs=30000;
inline unsigned long ActiveWait(unsigned long remaining,bool idleAware,unsigned long idleMs){
    if(!idleAware)return remaining;
    if(idleMs>=IdleAfterMs)return 0;
    return std::min(remaining,IdleAfterMs-idleMs);
}


// Sign-in: a receiver can enumerate before its wireless link is up, and many drivers leave a device that
// does not answer out of the results, so there is nothing to wait for. Always poll at these times.
constexpr unsigned long kStartupDelaysMs[] = { 3000, 7000, 15000 };
// Resume and arrivals: poll again after these delays until the devices waited for report a level.
constexpr unsigned long kFollowUpDelaysMs[] = { 3000, 5000, 10000, 15000 };
// Device events end a wait early. After this many in one step the step counts as used anyway.
constexpr unsigned kMaxEventWakesPerStep = 4;

enum class Mode { Idle, Startup, Resume, Arrival };

// Connected and awake, but no level yet (the link or the device's report is not ready).
inline bool SupportedAwake(const DeviceStatus& s){
    return !s.unsupported && s.connected && !s.asleep;
}
inline bool Ready(const DeviceStatus& s){
    return SupportedAwake(s) && ((s.percent>=0 && s.percent<=100) || !s.levelText.empty());
}
inline bool Pending(const DeviceStatus& s){return SupportedAwake(s)&&!Ready(s);}

// Worker-owned. Remember identities, never reuse percentages from previous polls.
class RetryState {
    std::set<std::wstring> ready_,pending_;
public:
    bool Needed(const std::vector<DeviceStatus>& first,unsigned long long elapsedMs,
                bool diagnostic=false)const{
        // A synchronous driver call cannot be interrupted here. Avoid another
        // whole scan after a slow response. Explicit diagnostics retain both passes.
        if(!diagnostic&&elapsedMs>=8000)return false;
        auto missing=ready_;
        for(const auto& s:first){
            missing.erase(s.key);
            if(Pending(s)&&(diagnostic||!pending_.count(s.key)))return true;
        }
        return !missing.empty();
    }
    void Remember(const std::vector<DeviceStatus>& results){
        ready_.clear();pending_.clear();
        for(const auto& s:results){
            if(Ready(s))ready_.insert(s.key);
            if(Pending(s))pending_.insert(s.key);
        }
    }
};

// A failed read on the same endpoint shouldn't erase a successful one from
// this pass. A transport change, power transition or explicit sleep wins.
inline std::vector<DeviceStatus> MergeRetry(std::vector<DeviceStatus> first,
                                            std::vector<DeviceStatus> second){
    for(auto& old:first){
        auto it=std::find_if(second.begin(),second.end(),[&](const auto& d){return d.key==old.key;});
        if(it==second.end())second.push_back(std::move(old));
        else if(Ready(old)&&Pending(*it)&&old.via==it->via&&old.charging==it->charging&&
                old.full==it->full&&old.redmiAddress==it->redmiAddress)
            *it=std::move(old);
    }
    return second;
}

// After a resume: every device that was awake before is back (with a level, or reported asleep).
inline bool ResumeDone(const std::vector<DeviceStatus>& results, const std::set<std::wstring>& awakeBefore) {
    std::set<std::wstring> back;
    for (const auto& s : results) {
        if (Pending(s)) return false;
        if (s.connected) back.insert(s.key);
    }
    for (const auto& key : awakeBefore)
        if (!back.count(key)) return false;
    return true;
}

// After an arrival: a device that had no level before has one now.
inline bool ArrivalDone(const std::vector<DeviceStatus>& results, const std::set<std::wstring>& readyBefore) {
    bool fresh = false;
    for (const auto& s : results) {
        if (Pending(s)) return false;
        if (Ready(s) && !readyBefore.count(s.key)) fresh = true;
    }
    return fresh;
}

class Monitor {
public:
    void BeginStartup() { Begin(Mode::Startup, {}); }
    // awakeBefore: keys of the devices that were connected and awake before the sleep.
    void BeginResume(std::set<std::wstring> awakeBefore) { Begin(Mode::Resume, std::move(awakeBefore)); }
    // readyBefore: keys of the devices that already had a level. A startup or resume check in progress
    // already polls often enough and is kept.
    void BeginArrival(std::set<std::wstring> readyBefore) {
        if (mode_ == Mode::Startup || mode_ == Mode::Resume) return;
        if(mode_==Mode::Arrival && keys_==readyBefore)return;  // duplicate arrival broadcast
        Begin(Mode::Arrival, std::move(readyBefore));
    }

    Mode Current() const { return mode_; }

    // After each poll: how long to wait before the next one.
    unsigned long DelayAfterPoll(const std::vector<DeviceStatus>& results, unsigned long pollIntervalMs) {
        if (mode_ == Mode::Idle) return pollIntervalMs;
        bool done = (mode_ == Mode::Resume && ResumeDone(results, keys_)) ||
                    (mode_ == Mode::Arrival && ArrivalDone(results, keys_));
        bool startup = mode_ == Mode::Startup;
        size_t steps = startup ? std::size(kStartupDelaysMs) : std::size(kFollowUpDelaysMs);
        if (done || step_ >= steps) {
            Begin(Mode::Idle, {});
            return pollIntervalMs;
        }
        return std::min(startup ? kStartupDelaysMs[step_] : kFollowUpDelaysMs[step_], pollIntervalMs);
    }

    // When the wait after a poll ends: timedOut, or early because a device event asked for a refresh.
    void OnWaitFinished(bool timedOut) {
        if (mode_ == Mode::Idle) return;
        if (timedOut || ++eventWakes_ >= kMaxEventWakesPerStep) {
            ++step_;
            eventWakes_ = 0;
        }
    }

private:
    void Begin(Mode mode, std::set<std::wstring> keys) {
        mode_ = mode;
        step_ = 0;
        eventWakes_ = 0;
        keys_ = std::move(keys);
    }

    Mode mode_ = Mode::Idle;
    size_t step_ = 0;
    unsigned eventWakes_ = 0;
    std::set<std::wstring> keys_;
};

}  // namespace refresh_policy
