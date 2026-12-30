#include <winsock2.h>
#include <ws2bth.h>
#include <bluetoothapis.h>
#include "redmi_case.h"
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "ble_adverts.h"
#include "redmi_fd2d.h"
#include <algorithm>
#include <string>

namespace {
// A manual sample can wait for service discovery without blocking other devices.
#ifdef LUMIBAR_REDMI_DIAGNOSTIC
constexpr int kStreamConnectMs=4500,kXiaomiConnectMs=6500;
#else
constexpr int kStreamConnectMs=1800,kXiaomiConnectMs=1500;
#endif
const GUID kMessageStream = { 0xdf21fe2c, 0x2515, 0x4fdb, { 0x88, 0x86, 0xf1, 0x2c, 0x4d, 0x67, 0x92, 0x7c } };
bool StartWinsock() {
    static bool ok = [] {
        WSADATA wsa;
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return ok;
}

bool WaitSocket(SOCKET s, bool forWrite, int timeoutMs) {
    fd_set set, err;
    FD_ZERO(&set);
    FD_ZERO(&err);
    FD_SET(s, &set);
    FD_SET(s, &err);
    timeval tv{ timeoutMs / 1000, (timeoutMs % 1000) * 1000 };
    int r = select(0, forWrite ? nullptr : &set, forWrite ? &set : nullptr, &err, &tv);
    return r > 0 && FD_ISSET(s, &set) && !FD_ISSET(s, &err);
}


// Group 3, code 3, length 3. The stream may split a frame across reads.
bool ReadBatteryFrame(const std::vector<BYTE>& bytes, FastPairBattery& out) {
    bool seen=false;
    FastPairBattery merged;
    for (size_t i=0; i+4<=bytes.size();) {
        size_t size=bytes[i+2]*256u+bytes[i+3];
        if (i+4+size>bytes.size()) break;
        if (bytes[i]==3 && bytes[i+1]==3 && size==3) {
            auto decode=[](BYTE b,bool& charge) {
                int n=b&127;
                charge=n<=100 && (b&128);
                return n<=100 ? n : -1;
            };
            auto take=[&](BYTE raw,int& value,bool& charging){
                bool flag=false;
                int decoded=decode(raw,flag);
                if(decoded>=0){value=decoded;charging=flag;seen=true;}
            };
            take(bytes[i+4],merged.left,merged.leftChg);
            take(bytes[i+5],merged.right,merged.rightChg);
            take(bytes[i+6],merged.box,merged.boxChg);
        }
        i+=4+size;
    }
    if(seen){merged.tick=GetTickCount64();out=merged;}
    return seen;
}
} // namespace

// Read only the initial unsolicited Google Fast Pair battery event, then release RFCOMM.
bool ReadRedmiStream(UINT64 addr, FastPairBattery& out) {
    if (!addr || !StartWinsock()) return false;
    SOCKET s=socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);
    if (s==INVALID_SOCKET) return false;
    u_long nonblocking=1;
    if (ioctlsocket(s,FIONBIO,&nonblocking)) { closesocket(s); return false; }
    SOCKADDR_BTH sa{};
    sa.addressFamily=AF_BTH;
    sa.btAddr=addr;
    sa.serviceClassId=kMessageStream;
    bool ok=false;
    if (connect(s,(sockaddr*)&sa,sizeof(sa))==0 ||
        (WSAGetLastError()==WSAEWOULDBLOCK && WaitSocket(s,true,kStreamConnectMs))) {
        std::vector<BYTE> data;
        const auto end=GetTickCount64()+1200;
        while (data.size()<4096) {
            const auto now=GetTickCount64();
            if (now>=end || !WaitSocket(s,false,(int)(end-now))) break;
            char buf[256];
            int n=recv(s,buf,sizeof buf,0);
            if (n<=0) break;
            data.insert(data.end(),buf,buf+n);
            if (ReadBatteryFrame(data,out)) {
                ok=true;
                if(out.left>=0&&out.right>=0&&out.box>=0)break;
            }
        }
    }
    closesocket(s);
    return ok;
}

// Use the Windows connected-device list only. Do not initiate discovery or
// open an RFCOMM connection to a headset that has gone offline.
bool redmi::connectedNow(UINT64 address){
    if(!address)return false;
    BLUETOOTH_DEVICE_SEARCH_PARAMS p{sizeof(p)};
    p.fReturnConnected=TRUE;
    BLUETOOTH_DEVICE_INFO info{sizeof(info)};
    auto search=BluetoothFindFirstDevice(&p,&info);
    if(!search)return false;
    bool found=false;
    do{
        if(info.fConnected&&info.Address.ullLong==address){found=true;break;}
    }while(BluetoothFindNextDevice(search,&info));
    BluetoothFindDeviceClose(search);
    return found;
}

namespace redmi::fd2d {
bool enabled(){
    wchar_t file[MAX_PATH]{};
    DWORD n=GetModuleFileNameW(nullptr,file,MAX_PATH);
    if(!n||n>=MAX_PATH)return false;
    auto path=std::wstring(file);
    path.resize(path.find_last_of(L"\\/")+1);
    auto attr=GetFileAttributesW((path+L"RedmiFD2D.enabled").c_str());
    return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
}
Result read(UINT64 address,FastPairBattery& out){
    out={};
    if(!address||!StartWinsock())return Result::Unavailable;
    const GUID service={0x0000fd2d,0,0x1000,{0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb}};
    SOCKET s=socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);
    if(s==INVALID_SOCKET)return Result::Unavailable;
    struct Close {SOCKET socket;~Close(){closesocket(socket);}} close{s};
    u_long mode=1;
    if(ioctlsocket(s,FIONBIO,&mode))return Result::Unavailable;
    SOCKADDR_BTH sa{};
    sa.addressFamily=AF_BTH;sa.btAddr=address;sa.serviceClassId=service;
    if(connect(s,(sockaddr*)&sa,sizeof(sa))!=0){
        if(WSAGetLastError()!=WSAEWOULDBLOCK||!WaitSocket(s,true,kXiaomiConnectMs))return Result::Unavailable;
        int error=0,len=sizeof(error);
        if(getsockopt(s,SOL_SOCKET,SO_ERROR,(char*)&error,&len)||error)return Result::Unavailable;
    }
    auto sendFrame=[&](const BYTE* p,int n){
        while(n>0){
            int sent=send(s,(const char*)p,n,0);
            if(sent<=0)return false;
            n-=sent;p+=sent;
        }
        return true;
    };
    if(!sendFrame(query,sizeof(query)))return Result::Unavailable;
    Decoder decoder;
    auto end=GetTickCount64()+1100;
    for(int count=0;count<32;++count){
        auto now=GetTickCount64();
        if(now>=end||!WaitSocket(s,false,int(end-now)))break;
        BYTE buffer[512];
        int n=recv(s,(char*)buffer,sizeof(buffer),0);
        if(n<=0)break;
        decoder.feed(buffer,n,[&](BYTE seq){
            BYTE response[sizeof(ack)];
            std::copy(ack,ack+sizeof(ack),response);
            response[8]=seq;sendFrame(response,sizeof(response));
        });
        if(decoder.replied&&decoder.value.box>=0)break;
    }
    out=decoder.value;
    return decoder.result;
}
}
