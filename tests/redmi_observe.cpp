// Receive Fast Pair battery notifications only. Never print addresses or raw payloads.
#include "../src/drivers/redmi.cpp"
#include <bluetoothapis.h>
#include <roapi.h>
#include <cwchar>
// Other advertisement consumers are not part of this standalone observer.
void AirPodsOnAdvert(UINT64,int,const BYTE*,UINT32){}
void ArmorXOnAdvert(UINT64){}
static UINT64 online(){
    BLUETOOTH_DEVICE_SEARCH_PARAMS p{sizeof(p)};
    p.fReturnConnected=TRUE;
    BLUETOOTH_DEVICE_INFO d{sizeof(d)};
    auto h=BluetoothFindFirstDevice(&p,&d);
    if(!h)return 0;
    UINT64 addr=0;
    do{
        if(d.fConnected&&wcsstr(d.szName,L"Redmi Buds 6")){
            if(addr&&addr!=d.Address.ullLong){addr=0;break;}
            addr=d.Address.ullLong;
        }
    }while(BluetoothFindNextDevice(h,&d));
    BluetoothFindDeviceClose(h);
    return addr;
}
static void report(const char* src,const FastPairBattery& b){
    printf("%s L=%d R=%d case=%d charge=%d%d%d\n",src,b.left,b.right,b.box,b.leftChg,b.rightChg,b.boxChg);
    fflush(stdout);
}
int main(int argc,char** argv){
    int seconds=argc==2?atoi(argv[1]):25;
    if(seconds<2||seconds>120)return 1;
    RoInitialize(RO_INIT_MULTITHREADED);
    auto addr=online();
    if(!addr){puts("No unique online Redmi Buds 6");return 2;}

    auto end=GetTickCount64()+seconds*1000;
    SOCKET s=INVALID_SOCKET;
    if(StartWinsock())s=socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);
    if(s!=INVALID_SOCKET){
        SOCKADDR_BTH sa{};sa.addressFamily=AF_BTH;sa.btAddr=addr;sa.serviceClassId=kMessageStream;
        u_long mode=1;
        if(ioctlsocket(s,FIONBIO,&mode)||
           (connect(s,(sockaddr*)&sa,sizeof(sa))!=0&&!(WSAGetLastError()==WSAEWOULDBLOCK&&WaitSocket(s,true,3600)))){
            int err=0,len=sizeof(err);getsockopt(s,SOL_SOCKET,SO_ERROR,(char*)&err,&len);printf("connect error=%d\n",err);closesocket(s);s=INVALID_SOCKET;
        }
    }
    EnsureBleWatcher();
    printf("stream=%s\n",s==INVALID_SOCKET?"unavailable":"connected");fflush(stdout);
    std::vector<BYTE> data;
    ULONGLONG seen=0;
    while(GetTickCount64()<end){
        if(s!=INVALID_SOCKET&&WaitSocket(s,false,200)){
            char buf[256];int n=recv(s,buf,sizeof(buf),0);
            if(n<=0){closesocket(s);s=INVALID_SOCKET;puts("stream closed");fflush(stdout);}
            else data.insert(data.end(),buf,buf+n);
            while(data.size()>=4){
                size_t length=4+data[2]*256u+data[3];
                if(data.size()<length)break;
                if(data[0]==3&&data[1]==3&&length==7){
                    FastPairBattery b;
                    ReadBatteryFrame({data.begin(),data.begin()+length},b);
                    report("stream",b);
                }
                data.erase(data.begin(),data.begin()+length);
            }
        }else if(s==INVALID_SOCKET)Sleep(200);
        FastPairBattery advert;
        if(FastPairLookup(addr,advert)&&seen!=advert.tick){
            seen=advert.tick;report("advert",advert);
        }
    }
    if(s!=INVALID_SOCKET)closesocket(s);
    return 0;
}
