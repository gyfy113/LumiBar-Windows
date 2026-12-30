#include "../src/lumi_import.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdio>
int main() {
 namespace fs=std::filesystem;
 auto name=L"LumiBarImportTest"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64());
 auto temp=fs::temp_directory_path()/name;
 assert(fs::create_directory(temp));
 fs::create_directory(temp/"WirelessBattery");
 std::ofstream(temp/"WirelessBattery"/"battery_history.tsv")<<"sample";
 std::ofstream(temp/"WirelessBattery"/"charging_history.tsv")<<"charge";
 std::ofstream(temp/"WirelessBattery"/"status.json")<<"excluded";
 HKEY key;DWORD disp=0;
 assert(RegCreateKeyExW(HKEY_CURRENT_USER,name.c_str(),0,nullptr,REG_OPTION_NON_VOLATILE,KEY_ALL_ACCESS,nullptr,&key,&disp)==ERROR_SUCCESS && disp==REG_CREATED_NEW_KEY);
 HKEY old;assert(RegCreateKeyExW(key,L"V3",0,nullptr,REG_OPTION_NON_VOLATILE,KEY_ALL_ACCESS,nullptr,&old,nullptr)==ERROR_SUCCESS);
 DWORD val=3;
 RegSetValueExW(old,L"WidgetStyle",0,REG_DWORD,(BYTE*)&val,sizeof(val));RegCloseKey(old);
 assert(lumi::Import(temp.wstring(),key,L"V3",L"New"));
 DWORD check=0,sz=4;assert(RegGetValueW(key,L"New",L"WidgetStyle",RRF_RT_REG_DWORD,nullptr,&check,&sz)==0 && check==3);
 assert(fs::file_size(temp/"LumiBar"/"battery_history.tsv")==6 && fs::file_size(temp/"LumiBar"/"charging_history.tsv")==6);
 assert(!fs::exists(temp/"LumiBar"/"status.json"));
 std::ofstream(temp/"LumiBar"/"battery_history.tsv")<<"changed";
 assert(lumi::Import(temp.wstring(),key,L"V3",L"New"));
 assert(fs::file_size(temp/"LumiBar"/"battery_history.tsv")==7 && fs::file_size(temp/"WirelessBattery"/"battery_history.tsv")==6);
 assert(RegGetValueW(key,L"V3",L"WidgetStyle",RRF_RT_REG_DWORD,nullptr,&check,&sz)==0 && check==3);
 HKEY custom;
 assert(RegCreateKeyExW(key,L"Existing",0,nullptr,0,KEY_ALL_ACCESS,nullptr,&custom,nullptr)==0);
 val=7;
 assert(RegSetValueExW(custom,L"WidgetStyle",0,REG_DWORD,(BYTE*)&val,sizeof(val))==0);
 RegCloseKey(custom);
 assert(lumi::Import(temp.wstring(),key,L"V3",L"Existing"));
 assert(RegGetValueW(key,L"Existing",L"WidgetStyle",RRF_RT_REG_DWORD,nullptr,&check,&sz)==0 && check==7);
 assert(fs::file_size(temp/"LumiBar"/"battery_history.tsv")==7);
 RegCloseKey(key);RegDeleteTreeW(HKEY_CURRENT_USER,name.c_str());fs::remove_all(temp);
 puts("import: ok");
}
