#pragma once
#include <cstdint>
namespace personal_hid {
inline unsigned profile(unsigned vid,unsigned pid){
    if(vid==0x3151&&(pid==0x5038||pid==0x502F))return 1;
    if((vid==0x0D8C&&pid==0x0334)||(vid==0x379A&&pid==0x6600))return 2;
    if(vid==0x413D&&pid==0x2131)return 3;
    if(vid==0x0B05&&(pid==0x1A92||pid==0x1A94||pid==0x1ACE))return 4;
    return 0;
}
inline unsigned batteryUsage(unsigned page,unsigned lo,unsigned hi){
    unsigned u=page==6?0x20:page==0x85?0x65:0;
    return u&&lo<=u&&u<=hi?u:0;
}
inline bool chargingUsage(unsigned page,unsigned lo,unsigned hi){
    return page==0x85&&lo<=0x44&&hi>=0x44;
}
// A missing/sentinel value outside the declared range must not become 100%.
inline int scale(uint32_t raw,int32_t lo,int32_t hi){
    if(hi<=lo)return raw<=100?int(raw):-1;
    const int64_t value=raw;
    if(value<lo||value>hi)return -1;
    return int((value-lo)*100/(int64_t(hi)-lo));
}
}
