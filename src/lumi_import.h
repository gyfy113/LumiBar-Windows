#pragma once
#include <windows.h>
#include <string>
namespace lumi {
// Only copy the known history files. Keep old versions, settings, and startup entries intact.
inline bool Import(const std::wstring& root, HKEY parent, const wchar_t* oldKey, const wchar_t* newKey) {
    HKEY dst=nullptr;
    DWORD disp=0;
    if (RegCreateKeyExW(parent,newKey,0,nullptr,0,KEY_ALL_ACCESS,nullptr,&dst,&disp)!=ERROR_SUCCESS) return false;
    DWORD done=0,sz=sizeof(done);
    RegGetValueW(dst,nullptr,L"LumiImportedV3",RRF_RT_REG_DWORD,nullptr,&done,&sz);
    if (done) {RegCloseKey(dst);return true;}
    bool ok=true;
    if (disp==REG_CREATED_NEW_KEY) {
        HKEY src=nullptr;
        LONG r=RegOpenKeyExW(parent,oldKey,0,KEY_READ,&src);
        if (r==ERROR_SUCCESS) {
            ok=RegCopyTreeW(src,nullptr,dst)==ERROR_SUCCESS;
            RegCloseKey(src);
        } else if (r!=ERROR_FILE_NOT_FOUND && r!=ERROR_PATH_NOT_FOUND) ok=false;
        if (!ok) {RegCloseKey(dst); RegDeleteTreeW(parent,newKey); return false;}
    }
    const auto dir=root+L"\\LumiBar";
    if(!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) ok=false;
    DWORD attrs=GetFileAttributesW(dir.c_str());
    if (attrs==INVALID_FILE_ATTRIBUTES || (attrs&FILE_ATTRIBUTE_REPARSE_POINT) || !(attrs&FILE_ATTRIBUTE_DIRECTORY)) ok=false;
    for (auto file : {L"battery_history.tsv",L"charging_history.tsv",L"battery_health.tsv",L"autodetect2.tsv"}) {
        if(!ok) break;
        auto src=root+L"\\WirelessBattery\\"+file,dest=dir+L"\\"+file;
        DWORD attr=GetFileAttributesW(src.c_str());
        if (attr==INVALID_FILE_ATTRIBUTES) {
            auto e=GetLastError();
            ok=e==ERROR_FILE_NOT_FOUND || e==ERROR_PATH_NOT_FOUND;
            continue;
        }
        if (attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) {ok=false;break;}
        if (!CopyFileW(src.c_str(),dest.c_str(),TRUE) && GetLastError()!=ERROR_FILE_EXISTS) ok=false;
    }
    done=1;
    if(ok) ok=RegSetValueExW(dst,L"LumiImportedV3",0,REG_DWORD,(const BYTE*)&done,sizeof(done))==ERROR_SUCCESS;
    RegCloseKey(dst);
    return ok;
}
inline bool ImportV3() {
    wchar_t dir[MAX_PATH]{};
    DWORD len=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,MAX_PATH);
    return len && len<MAX_PATH && Import(dir,HKEY_CURRENT_USER,L"Software\\WirelessBattery",L"Software\\LumiBar");
}
}
