#pragma once
#include <windows.h>
#include <string>

namespace lumi::startup {
enum class State { Off, Current, Other, Unknown };
constexpr wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t value[]=L"LumiBar";
inline std::wstring command(const std::wstring& exe){return L"\""+exe+L"\"";}
inline bool fits(const std::wstring& exe){
    return !exe.empty() && exe.size()+2<=260 && exe.find(L'"')==std::wstring::npos;
}
inline State inspectRun(HKEY root,const std::wstring& exe){
    wchar_t buf[1024]{};
    DWORD size=sizeof(buf);
    auto rc=RegGetValueW(root,runKey,value,RRF_RT_REG_SZ|RRF_NOEXPAND,nullptr,buf,&size);
    if(rc==ERROR_FILE_NOT_FOUND||rc==ERROR_PATH_NOT_FOUND)return State::Off;
    if(rc!=ERROR_SUCCESS||exe.empty()||size!=(wcslen(buf)+1)*sizeof(wchar_t))return State::Unknown;
    return _wcsicmp(buf,command(exe).c_str())==0?State::Current:State::Other;
}
inline State combine(State run, State task) {
    if(run==State::Unknown || task==State::Unknown)return State::Unknown;
    if(run==State::Other || task==State::Other)return State::Other;
    return run==State::Current || task==State::Current ? State::Current : State::Off;
}

template<class Tasks>
bool changeWith(HKEY root,const std::wstring& exe,bool enable,Tasks& tasks) {
    const State run=inspectRun(root,exe), task=tasks.inspect(exe);
    const State state=combine(run,task);
    if(state==State::Other || state==State::Unknown || (enable&&!fits(exe)))return false;
    const bool create=enable && task==State::Off;
    if(create && (!tasks.create(exe) || tasks.inspect(exe)!=State::Current))return false;
    // Recheck before removing a legacy value. Undo only our own new registration on failure.
    if(inspectRun(root,exe)!=run ||
       (run==State::Current && RegDeleteKeyValueW(root,runKey,value)!=ERROR_SUCCESS) ||
       inspectRun(root,exe)!=State::Off) {
        if(create && tasks.inspect(exe)==State::Current)tasks.remove(exe);
        return false;
    }
    if(!enable && task==State::Current && !tasks.remove(exe))return false;
    return tasks.inspect(exe)==(enable?State::Current:State::Off);
}

State inspect(HKEY root,const std::wstring& exe);
bool change(HKEY root,const std::wstring& exe,bool enable);
}
