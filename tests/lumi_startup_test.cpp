// Simulate the Win32 Run value entirely in memory, including failures and races.
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <string>
static bool present=false,denied=false,ignore=false;
static std::wstring stored;
static unsigned writes=0;
static LSTATUS readValue(HKEY,LPCWSTR,LPCWSTR,DWORD,DWORD*,void* out,DWORD* size){
    if(denied)return ERROR_ACCESS_DENIED;
    if(!present)return ERROR_FILE_NOT_FOUND;
    DWORD n=DWORD((stored.size()+1)*sizeof(wchar_t));
    if(*size<n)return ERROR_MORE_DATA;
    memcpy(out,stored.c_str(),n);*size=n;
    return ERROR_SUCCESS;
}
static LSTATUS removeValue(HKEY,LPCWSTR,LPCWSTR){
    ++writes;
    if(!ignore)present=false;
    return ERROR_SUCCESS;
}
#define RegGetValueW readValue
#define RegDeleteKeyValueW removeValue
#include "../src/lumi_startup.h"

using namespace lumi::startup;
struct Tasks {
    State state=State::Off;
    bool ignoreWrite=false;
    unsigned creates=0,removes=0;
    State inspect(const std::wstring&) const {return state;}
    bool create(const std::wstring&){
        ++creates;
        if(!ignoreWrite)state=State::Current;
        return true;
    }
    bool remove(const std::wstring&){
        ++removes;
        if(!ignoreWrite)state=State::Off;
        return true;
    }
};
int main(){
    const std::wstring exe=L"C:\\本地 程序\\LumiBar\\0.7.7\\LumiBar.exe";
    Tasks tasks;
    auto set=[&](bool on){return changeWith(nullptr,exe,on,tasks);};
    auto read=[&]{return combine(inspectRun(nullptr,exe),tasks.state);};
    assert(read()==State::Off && set(true) && read()==State::Current && !present);
    assert(set(true) && tasks.creates==1);
    tasks.ignoreWrite=true;
    assert(!set(false));
    tasks.ignoreWrite=false;
    assert(set(false) && read()==State::Off);
    stored=command(exe);
    present=true;
    tasks.ignoreWrite=true;
    assert(read()==State::Current && !set(true) && present && writes==0);
    tasks.ignoreWrite=false;
    ignore=true;
    assert(!set(true) && present && tasks.state==State::Off);
    ignore=false;
    assert(set(true) && !present && tasks.state==State::Current);
    present=true;
    assert(set(false) && !present && read()==State::Off);
    present=true;
    const auto changes=writes+tasks.creates+tasks.removes;
    stored+=L" --demo";
    assert(read()==State::Other && !set(false) && !set(true));
    stored=command(L"C:\\旧版\\LumiBar.exe");
    assert(!set(false) && !set(true));
    denied=true;
    assert(read()==State::Unknown && !set(true));
    denied=false;
    stored=command(exe);
    for(auto state:{State::Other,State::Unknown}){
        tasks.state=state;
        assert(read()==state && !set(true) && !set(false));
    }
    assert(changes==writes+tasks.creates+tasks.removes);
    tasks.state=State::Off;
    present=false;
    assert(fits(std::wstring(258,L'a'))&&!fits(std::wstring(259,L'a')));
    assert(!changeWith(nullptr,std::wstring(259,L'a'),true,tasks));
    assert(!fits(L"")&&!fits(L"bad\"path"));
    puts("Login: task creation, migration, cleanup, rollback, ownership, denial and readback OK");
}
