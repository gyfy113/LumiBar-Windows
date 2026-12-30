#include "endpoint_check.h"
#include "status_json.h"
#include <windows.h>

namespace endpoint_check {
static std::string sample(const Sample& v){
    bool awake=v.connected&&!v.asleep;
    bool live=awake&&v.percent>=0&&v.percent<=100;
    auto flag=[](bool b)->std::string{return b?"true":"false";};
    return "{\"via\":"+JsonQuote(v.path)+
        ",\"pass\":"+std::to_string(v.pass)+
        ",\"connected\":"+flag(v.connected)+",\"asleep\":"+flag(v.asleep)+
        ",\"live\":"+flag(live)+",\"charging\":"+flag(awake&&v.charging)+
        ",\"full\":"+flag(awake&&(v.full||(v.charging&&v.level.empty()&&v.percent==100)))+
        ",\"levelText\":"+JsonQuote(live?v.level:L"")+
        ",\"percent\":"+(live&&v.level.empty()?std::to_string(v.percent):"null")+"}";
}
std::string json(const Capture& c,const std::vector<DeviceStatus>& chosen){
    if(!valid(c.profile)||!c.ticket)return {};
    std::string out="{\"ticket\":"+std::to_string(c.ticket)+",\"profile\":"+std::to_string(c.profile)+
        ",\"updated\":\""+IsoTimestampNow()+"\",\"sources\":[";
    bool first=true;
    for(const auto& s:c.sources){
        if(!first)out+=",";
        first=false;
        out+=sample(s);
    }
    out+="],\"devices\":[";
    first=true;
    for(const auto& d:chosen){
        if(!c.accepts(d))continue;
        auto path=c.profile==4?mousePath(d):d.endpointLabel;
        if(!first)out+=",";
        first=false;
        auto item=sample({path,d.percent,d.levelText,d.connected,d.asleep,d.charging,d.full,0});
        out+="{\"key\":"+JsonQuote(d.key)+","+item.substr(1);
    }
    return out+"]}\n";
}
bool write(const Capture& c,const std::vector<DeviceStatus>& chosen){
    auto data=json(c,chosen);
    if(data.empty())return false;
    auto dir=StatusSnapshotPath();
    auto pos=dir.find_last_of(L"\\/");
    if(pos==std::wstring::npos)return false;
    dir.resize(pos);
    if(!CreateDirectoryW(dir.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    auto path=dir+L"\\device-check.json";
    auto tmp=path+L".tmp";
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD n=0;
    bool ok=WriteFile(f,data.data(),DWORD(data.size()),&n,nullptr)&&n==data.size();
    CloseHandle(f);
    if(ok&&MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(tmp.c_str());
    return false;
}
}
