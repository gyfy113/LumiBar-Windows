#pragma once
#include "ble_adverts.h"
#include <string_view>
#include <vector>

// Redmi Buds 6 Lite, Xiaomi FD2D over classic Bluetooth. Read-only GetTargetInfo.
// Wire references and model limits in docs/Redmi.md.
namespace redmi::fd2d {
inline bool supported(std::wstring_view name){
    return name.find(L"Redmi Buds 6 青春版")!=name.npos ||
           name.find(L"Redmi Buds 6 Lite")!=name.npos;
}
enum class Result { Unavailable, Timeout, Rejected, Unknown, Reading };
inline constexpr BYTE query[]={0xfe,0xdc,0xba,0xc0,2,0,5,1,255,255,255,255,0xef};
inline constexpr BYTE ack[]={0xfe,0xdc,0xba,0,14,0,2,0,0,0xef};
inline void decode(BYTE raw,int& pct,bool& charging){
    const int n=raw&127;
    pct=n<=100?n:-1;
    charging=pct>=0&&(raw&128);
}
struct Decoder {
    FastPairBattery value;
    Result result=Result::Timeout;
    bool replied=false;
    std::vector<BYTE> buf;
    void attributes(const BYTE* p,size_t n,BYTE wanted){
        const BYTE* battery=nullptr;
        while(n){
            const size_t length=p[0];
            if(!length||length>=n)return;
            if(p[1]==wanted&&length==4)battery=p+2;
            p+=length+1;n-=length+1;
        }
        if(!battery)return;
        FastPairBattery b;
        decode(battery[0],b.left,b.leftChg);
        decode(battery[1],b.right,b.rightChg);
        decode(battery[2],b.box,b.boxChg);
        b.tick=GetTickCount64();
        if(b.left<0&&b.right<0&&b.box<0){
            if(result!=Result::Reading)result=Result::Unknown;
            return;
        }
        // Preserve an earlier valid component only within this short request.
        if(b.left<0){b.left=value.left;b.leftChg=value.leftChg;}
        if(b.right<0){b.right=value.right;b.rightChg=value.rightChg;}
        if(b.box<0){b.box=value.box;b.boxChg=value.boxChg;}
        value=b;result=Result::Reading;
    }
    template<class Reply>
    void feed(const BYTE* data,size_t count,Reply reply){
        buf.insert(buf.end(),data,data+count);
        size_t i=0;
        while(i+7<=buf.size()){
            const BYTE* f=buf.data()+i;
            if(f[0]!=0xfe||f[1]!=0xdc||f[2]!=0xba){++i;continue;}
            const size_t n=f[5]*256u+f[6];
            if(n>4096){++i;continue;}
            if(i+n+8>buf.size())break;
            if(f[n+7]!=0xef){++i;continue;}
            const BYTE* p=f+7;
            if(!(f[3]&128)&&f[4]==2&&n>=2&&p[1]==query[7]){
                replied=true;
                if(!p[0])attributes(p+2,n-2,7);
                else if(result!=Result::Reading)result=Result::Rejected;
            }else if((f[3]&128)&&f[4]==14&&n>=1){
                attributes(p+1,n-1,0);
                if(f[3]&64)reply(p[0]);
            }
            i+=8+n;
        }
        buf.erase(buf.begin(),buf.begin()+i);
    }
};
Result read(UINT64 address,FastPairBattery& out);
bool enabled();
}
