#include <winsock2.h>
#include <windows.h>
#include <bluetoothapis.h>
#include "../src/drivers/redmi_fd2d.h"
#include <cstdio>
#include <cstring>
using namespace redmi::fd2d;
bool ReadRedmiStream(UINT64,FastPairBattery&);
#define CHECK(x) do{if(!(x)){fprintf(stderr,"failed at %d\n",__LINE__);return 1;}}while(0)
static int test(){
    CHECK(supported(L"Redmi Buds 6 青春版")&&supported(L"Redmi Buds 6 Lite")&&!supported(L"Redmi Buds 6 Pro"));
    const BYTE docked[]={254,220,186,0,2,0,10,0,1,2,2,10,4,7,225,227,39,239};
    const BYTE loose[]={254,220,186,0,2,0,7,0,1,4,7,97,99,255,239};
    const BYTE event[]={254,220,186,199,14,0,6,23,4,0,94,44,255,239};
    int acked=0;
    auto notify=[&](BYTE b){acked=b;};
    for(size_t pos=0;pos<=sizeof(docked);++pos){
        Decoder d;
        d.feed(docked,pos,notify);
        d.feed(docked+pos,sizeof(docked)-pos,notify);
        CHECK(d.result==Result::Reading&&d.value.left==97&&d.value.leftChg&&d.value.right==99&&d.value.rightChg&&d.value.box==39&&!d.value.boxChg);
    }
    // Replay normalized component data from the 2026-12-19 hardware test.
    // These are reconstructed TLVs, not raw captures.
    for(int mask=0;mask<=3;++mask){
        const BYTE sample[]={254,220,186,0,2,0,7,0,1,4,7,
            BYTE(92|((mask&1)?128:0)),BYTE(91|((mask&2)?128:0)),BYTE(mask?100:255),239};
        Decoder frame;frame.feed(sample,sizeof(sample),notify);
        const auto& b=frame.value;
        CHECK(b.left==92&&b.right==91&&b.box==(mask?100:-1));
        CHECK(b.leftChg==bool(mask&1)&&b.rightChg==bool(mask&2)&&!b.boxChg);
    }
    Decoder d;
    d.feed(loose,sizeof(loose),notify);
    CHECK(d.value.left==97&&!d.value.leftChg&&d.value.right==99&&d.value.box<0&&!d.value.boxChg);
    d.feed(event,sizeof(event),notify);
    CHECK(acked==23&&d.value.left==94&&d.value.right==44);
    std::vector<BYTE> data{0,1,2,254,220,186,0,2,255,255};
    data.insert(data.end(),docked,docked+sizeof(docked));
    data.insert(data.end(),event,event+sizeof(event));
    Decoder combined;combined.feed(data.data(),data.size(),notify);
    CHECK(combined.value.left==94&&combined.value.box==39&&combined.buf.empty());
    for(int offset:{4,7,8,9,10,14}){
        auto bad=std::vector<BYTE>(loose,loose+sizeof(loose));
        ++bad[offset];Decoder broken;broken.feed(bad.data(),bad.size(),notify);
        CHECK(broken.result!=Result::Reading);
    }
    BYTE empty[]={254,220,186,0,2,0,7,0,1,4,7,255,255,255,239};
    Decoder unknown;unknown.feed(empty,sizeof(empty),notify);
    CHECK(unknown.result==Result::Unknown);
    empty[13]=128;
    unknown.feed(empty,sizeof(empty),notify);
    CHECK(unknown.value.box==0&&unknown.value.boxChg&&unknown.value.left==-1);
    puts("FD2D: docked, loose, split, joined, event, invalid, unknown, zero OK");
    return 0;
}
static void print(const char* source,const char* state,const FastPairBattery& b){
    printf("%s,%s,%d,%d,%d,%d,%d,%d\n",source,state,b.left,b.right,b.box,b.leftChg,b.rightChg,b.boxChg);
    fflush(stdout);
}
int main(int argc,char** argv){
    if(argc==2&&!strcmp(argv[1],"--self-test"))return test();
    if(argc!=2||strcmp(argv[1],"--sample"))return 2;
    BLUETOOTH_DEVICE_SEARCH_PARAMS p{sizeof(p)};
    p.fReturnConnected=TRUE;
    BLUETOOTH_DEVICE_INFO d{sizeof(d)};
    auto h=BluetoothFindFirstDevice(&p,&d);
    UINT64 addr=0;
    if(h){
        do{
            if(d.fConnected&&supported(d.szName)){
                if(addr&&addr!=d.Address.ullLong){
                    BluetoothFindDeviceClose(h);print("Windows","ambiguous",{});return 0;
                }
                addr=d.Address.ullLong;
            }
        }while(BluetoothFindNextDevice(h,&d));
        BluetoothFindDeviceClose(h);
    }
    if(!addr){print("Windows","offline",{});return 0;}
    FastPairBattery x,g;
    auto result=read(addr,x);
    const char* labels[]={"unavailable","timeout","rejected","unknown","reading"};
    print("FD2D",labels[int(result)],x);
    bool ok=ReadRedmiStream(addr,g);
    print("FastPair",ok?"reading":"no_data",g);
    return 0;
}
