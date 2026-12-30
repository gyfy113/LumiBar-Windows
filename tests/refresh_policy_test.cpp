// Standalone portable tests for the startup / resume / arrival poll schedule.
#include "../src/refresh_policy.h"

#include <cassert>
#include <cstdio>

namespace {

DeviceStatus Dev(const wchar_t* key, int percent, bool connected = true, bool asleep = false) {
    DeviceStatus s;
    s.key = key;
    s.name = key;
    s.percent = percent;
    s.connected = connected;
    s.asleep = asleep;
    return s;
}

using Results = std::vector<DeviceStatus>;
constexpr unsigned long kPoll = 60000;

}  // namespace

int main() {
    using namespace refresh_policy;
    assert(ActiveWait(60000,false,31000)==60000);
    assert(ActiveWait(60000,true,0)==30000);
    assert(ActiveWait(60000,true,29999)==1);
    assert(ActiveWait(60000,true,30000)==0);
    assert(ActiveWait(1500,true,2000)==1500);
    assert(ActiveWait(0,true,100)==0);
    for(unsigned long elapsed=0;elapsed<=40000;++elapsed){
        auto wake=ActiveWait(86400000,true,elapsed);
        assert(wake==(elapsed<30000?30000-elapsed:0));
    }
    std::puts("Idle deadline: 40001 boundaries, disabled and short poll OK");

    {
        auto mouse=Dev(L"mouse",92),buds=Dev(L"buds",0),unknown=Dev(L"mouse",-1);
        auto sleeper=Dev(L"mouse",-1,true,true),off=Dev(L"mouse",-1,false);
        auto pad=Dev(L"pad",-1);pad.levelText=L"Medium";
        auto unsupported=Dev(L"other",-1);unsupported.unsupported=true;
        RetryState retry;
        assert(!retry.Needed({},0));
        assert(!retry.Needed({unsupported,pad,sleeper},0));
        retry.Remember({mouse});
        assert(retry.Needed({buds},0)); // same count, different device
        assert(retry.Needed({},7999)&&!retry.Needed({},8000));
        assert(retry.Needed({},8000,true));
        assert(!retry.Needed({sleeper},0)&&!retry.Needed({off},0));
        assert(retry.Needed({unknown},0));
        retry.Remember({unknown});
        for(int i=0;i<100;++i)assert(!retry.Needed({unknown},0));
        assert(retry.Needed({unknown},0,true));
        retry.Remember({mouse});
        assert(retry.Needed({unknown},0));
        assert(MergeRetry({mouse},{unknown})[0].percent==92);
        assert(MergeRetry({mouse},{Dev(L"mouse",0)})[0].percent==0);
        assert(MergeRetry({mouse},{sleeper})[0].asleep);
        assert(!MergeRetry({mouse},{off})[0].connected);
        auto cable=unknown;cable.via=L"USB cable";
        assert(MergeRetry({mouse},{cable})[0].percent==-1);
        auto powered=unknown;powered.charging=true;
        assert(MergeRetry({mouse},{powered})[0].charging);
        powered=unknown;powered.full=true;
        assert(MergeRetry({mouse},{powered})[0].full);
        auto other=unknown;other.redmiAddress=11;
        assert(MergeRetry({mouse},{other})[0].percent==-1);
        auto all=MergeRetry({mouse,pad},{unknown,buds});
        assert(all.size()==3&&all[0].percent==92&&all[1].percent==0&&all[2].key==pad.key);
        assert(ArrivalDone({unsupported,pad},{})&&!ArrivalDone({sleeper},{}));
        Monitor m;
        for(auto delay:kFollowUpDelaysMs){
            m.BeginArrival({mouse.key});
            assert(m.DelayAfterPoll({mouse},kPoll)==delay);
            m.OnWaitFinished(true);
        }
        m.BeginArrival({mouse.key});
        assert(m.DelayAfterPoll({mouse},kPoll)==kPoll);
        puts("Recovery: key swaps, slow rounds, missing values, sleep, power, duplicate arrivals OK");
    }

    // Startup keeps the whole schedule even when the first poll looks complete: a device whose link is not
    // up yet is often missing from the results.
    {
        Monitor m;
        m.BeginStartup();
        Results ok = { Dev(L"mouse:1", 82) };
        for (unsigned long d : kStartupDelaysMs) {
            assert(m.DelayAfterPoll(ok, kPoll) == d);
            m.OnWaitFinished(true);
        }
        assert(m.DelayAfterPoll(ok, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
        assert(m.DelayAfterPoll(ok, kPoll) == kPoll);
    }

    // Device events during startup refresh at once without using up the schedule, but stay bounded.
    {
        Monitor m;
        m.BeginStartup();
        Results none;
        assert(m.DelayAfterPoll(none, kPoll) == kStartupDelaysMs[0]);
        m.OnWaitFinished(false);
        assert(m.DelayAfterPoll(none, kPoll) == kStartupDelaysMs[0]);
        m.OnWaitFinished(true);
        assert(m.DelayAfterPoll(none, kPoll) == kStartupDelaysMs[1]);
        for (unsigned i = 0; i < kMaxEventWakesPerStep; i++) m.OnWaitFinished(false);
        assert(m.DelayAfterPoll(none, kPoll) == kStartupDelaysMs[2]);
        for (unsigned i = 0; i < kMaxEventWakesPerStep; i++) m.OnWaitFinished(false);
        assert(m.DelayAfterPoll(none, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // An arrival does not cut a startup check short.
    {
        Monitor m;
        m.BeginStartup();
        m.BeginArrival({});
        assert(m.Current() == Mode::Startup);
    }

    // Resume: wait until every device that was awake before is back, then stop.
    {
        Monitor m;
        m.BeginResume({ L"mouse:1", L"bt:headset" });
        Results partial = { Dev(L"mouse:1", 90) };
        assert(m.DelayAfterPoll(partial, kPoll) == kFollowUpDelaysMs[0]);
        m.OnWaitFinished(true);
        partial.push_back(Dev(L"bt:headset", 55));
        assert(m.DelayAfterPoll(partial, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // Resume: a device reported asleep is back; one that is connected but has no level yet is not.
    {
        Monitor m;
        m.BeginResume({ L"mouse:1" });
        Results pending = { Dev(L"mouse:1", -1) };
        assert(m.DelayAfterPoll(pending, kPoll) == kFollowUpDelaysMs[0]);
        m.OnWaitFinished(true);
        Results asleep = { Dev(L"mouse:1", -1, true, true) };
        assert(m.DelayAfterPoll(asleep, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // Resume with nothing awake before and nothing pending now: one poll is enough.
    {
        Monitor m;
        m.BeginResume({});
        Results offline = { Dev(L"dongle:1", -1, false) };
        assert(m.DelayAfterPoll(offline, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // Resume gives up once the schedule is used, e.g. a device was switched off during the sleep.
    {
        Monitor m;
        m.BeginResume({ L"mouse:1" });
        Results none;
        for (unsigned long d : kFollowUpDelaysMs) {
            assert(m.DelayAfterPoll(none, kPoll) == d);
            m.OnWaitFinished(true);
        }
        assert(m.DelayAfterPoll(none, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // Arrival: keep polling until a device that had no level before reports one.
    {
        Monitor m;
        m.BeginArrival({ L"mouse:1" });
        Results before = { Dev(L"mouse:1", 70) };
        assert(m.DelayAfterPoll(before, kPoll) == kFollowUpDelaysMs[0]);
        m.OnWaitFinished(true);
        Results linking = { Dev(L"mouse:1", 70), Dev(L"bt:headset", -1) };
        assert(m.DelayAfterPoll(linking, kPoll) == kFollowUpDelaysMs[1]);
        m.OnWaitFinished(true);
        linking[1].percent = 45;
        assert(m.DelayAfterPoll(linking, kPoll) == kPoll);
        assert(m.Current() == Mode::Idle);
    }

    // A new arrival restarts the arrival schedule with the devices ready at that point.
    {
        Monitor m;
        m.BeginArrival({});
        Results none;
        assert(m.DelayAfterPoll(none, kPoll) == kFollowUpDelaysMs[0]);
        m.OnWaitFinished(true);
        assert(m.DelayAfterPoll(none, kPoll) == kFollowUpDelaysMs[1]);
        m.BeginArrival({ L"mouse:1" });
        Results same = { Dev(L"mouse:1", 70) };
        assert(m.DelayAfterPoll(same, kPoll) == kFollowUpDelaysMs[0]);
    }

    // A resume replaces an arrival check.
    {
        Monitor m;
        m.BeginArrival({});
        m.BeginResume({ L"mouse:1" });
        assert(m.Current() == Mode::Resume);
    }

    // Never wait longer than the normal poll interval.
    {
        Monitor m;
        m.BeginStartup();
        Results none;
        assert(m.DelayAfterPoll(none, 2000) == 2000);
    }

    std::puts("Refresh policy tests passed (startup schedule, event wakes, resume, arrival)");
}
