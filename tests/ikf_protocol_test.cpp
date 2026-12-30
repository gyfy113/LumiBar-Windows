#include "../src/drivers/ikf_protocol.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace ikf_protocol;

    // Raw CmHIDSDK Write layout (reportId == 0x55)
    auto rawInit = BuildInit(0x55);
    assert(rawInit[0] == 0x55 && rawInit[1] == 0x65 && rawInit[2] == 0x00 && rawInit[3] == 0x00);
    auto rawQuery = BuildQuery(0x55);
    assert(rawQuery[0] == 0x55 && rawQuery[1] == 0x65 && rawQuery[2] == 0x01 && rawQuery[3] == 0x00);

    // Prefixed Report ID layout (reportId == 0x02 or 0x00)
    auto id2Init = BuildInit(0x02);
    assert(id2Init[0] == 0x02 && id2Init[1] == 0x55 && id2Init[2] == 0x65 && id2Init[3] == 0x00);
    auto id2Query = BuildQuery(0x02);
    assert(id2Query[0] == 0x02 && id2Query[1] == 0x55 && id2Query[2] == 0x65 && id2Query[3] == 0x01);

    // Discharging (0x02)
    {
        uint8_t frame[] = { 0x55, 0x65, 73, 0x02, 0x00 };
        auto r = ParseResponse(frame, sizeof(frame), 0x55);
        assert(r.status == Status::Reading && r.percent == 73 && !r.charging && !r.full);
    }
    // Charging (0x03) with Report ID 0x02 prefix
    {
        uint8_t frame[] = { 0x02, 0x55, 0x65, 84, 0x03, 0x00 };
        auto r = ParseResponse(frame, sizeof(frame), 0x02);
        assert(r.status == Status::Reading && r.percent == 84 && r.charging && !r.full);
    }
    // Not charging alt (0x04): 100% -> full, <100% -> not full
    {
        uint8_t fullFrame[] = { 0x55, 0x65, 100, 0x04 };
        auto rf = ParseResponse(fullFrame, sizeof(fullFrame));
        assert(rf.status == Status::Reading && rf.percent == 100 && !rf.charging && rf.full);
        uint8_t midFrame[] = { 0x55, 0x65, 80, 0x04 };
        auto rm = ParseResponse(midFrame, sizeof(midFrame));
        assert(rm.status == Status::Reading && rm.percent == 80 && !rm.charging && !rm.full);
    }
    // Disconnected / BatteryInfoLost (0x1A) even if percentage byte is 0xFF
    {
        uint8_t disc[] = { 0x02, 0x55, 0x65, 0xFF, 0x1A };
        auto r = ParseResponse(disc, sizeof(disc), 0x02);
        assert(r.status == Status::Disconnected && r.percent == -1 && !r.charging);
    }
    // Reject invalid header, out-of-range percentage, unknown state, short buffer
    {
        uint8_t badHdr[] = { 0x55, 0x6F, 50, 0x02 };
        assert(ParseResponse(badHdr, sizeof(badHdr)).status == Status::Invalid);
        uint8_t badPct[] = { 0x55, 0x65, 101, 0x02 };
        assert(ParseResponse(badPct, sizeof(badPct)).status == Status::Invalid);
        uint8_t badState[] = { 0x55, 0x65, 50, 0x09 };
        assert(ParseResponse(badState, sizeof(badState)).status == Status::Invalid);
        uint8_t shortBuf[] = { 0x55, 0x65, 50 };
        assert(ParseResponse(shortBuf, sizeof(shortBuf)).status == Status::Invalid);
        assert(ParseResponse(nullptr, 4).status == Status::Invalid);
    }
    puts("iKF protocol parser: init, query, charging, discharging, full, disconnected, invalid OK");
    return 0;
}
