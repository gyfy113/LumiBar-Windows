#pragma once
#include <windows.h>
namespace lumi::shell {
inline bool unlocked(){
    auto desktop=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if(!desktop)return false;
    wchar_t name[80]{};
    DWORD needed=0;
    bool ok=GetUserObjectInformationW(desktop,UOI_NAME,name,sizeof(name),&needed) &&
            !lstrcmpiW(name,L"Default");
    CloseDesktop(desktop);
    HWND front=GetForegroundWindow();
    if(front){
        DWORD pid=0;GetWindowThreadProcessId(front,&pid);
        HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(process){
            wchar_t file[MAX_PATH]{};DWORD size=MAX_PATH;
            if(QueryFullProcessImageNameW(process,0,file,&size)){
                const auto part=wcsrchr(file,L'\\');
                if(part&&!lstrcmpiW(part+1,L"LockApp.exe"))ok=false;
            }
            CloseHandle(process);
        }
    }
    return ok;
}
}
