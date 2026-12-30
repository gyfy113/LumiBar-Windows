#include "drivers.h"
#include "chike.h"
#include <algorithm>
#include <atomic>
#ifdef _WIN32
#include "chike_codec.h"
#endif

void PollChike(PollContext& ctx){
#if defined(_WIN32) && __has_include("../../third_party/chike.h")
    if(ctx.IsClaimed(0x413D,0x2131))return;
    auto matches=ctx.Find(0x413D,0x2131,[](const HidColl& c){
        return c.iface==1&&c.page()==0xff10&&c.usage()==1&&c.inLen()==64&&c.outLen()==64;
    });
    if(matches.size()!=1)return;
    static std::atomic<unsigned> pollSeq{0};
    const unsigned step=pollSeq.fetch_add(1,std::memory_order_relaxed);
    const BYTE seq=BYTE((step+1)&0xff);
    chike::Codec codec;
    auto request=codec.query(step);
    constexpr std::wstring_view digits=L"0123456789ABCDEF";
    if(request.size()!=22||request.find_first_not_of(digits)!=std::wstring::npos)return;
    std::vector<BYTE> cmd(64),report;
    cmd[0]=0x80;cmd[1]=0xf9;cmd[2]=seq;cmd[3]=0x00;cmd[4]=11;
    for(int i=0;i<11;++i)cmd[i+5]=BYTE(digits.find(request[2*i])*16+digits.find(request[2*i+1]));
    HidDev dev;
    if(!dev.Open(*matches[0]))return;
    // One heartbeat per normal poll, no configuration session or keepalive.
    const auto deadline=GetTickCount64()+500;
    bool wrote=false;
    int n=dev.WriteAndRead(cmd,report,500,&wrote);
    if(!wrote)return;
    for(int i=0;i<16;++i){
        std::wstring hex;
        if(n>0&&chike::extractReplyHex(report,n,seq,hex)){
            DeviceStatus s;
            if(chike::reading(codec.battery(hex),s)){
                ctx.Add(s,0x413D,0x2131);
                return;
            }
        }
        if(i==15)break;
        const auto now=GetTickCount64();
        if(now>=deadline)break;
        n=dev.Read(report,std::min<int>(60,int(deadline-now)));
    }
#else
    (void)ctx;
#endif
}
