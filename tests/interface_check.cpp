// Read HID descriptors only; no input reports, vendor requests or serial numbers.
#include "../src/hid.h"
#include "../src/drivers/personal_hid.h"
#include <cstdio>
#include <cstring>
using namespace personal_hid;

struct Fields {
    bool level=false,charging=false,complete=true;
    template<class T> void add(const T& cap,bool isValue){
        auto lo=cap.IsRange?cap.Range.UsageMin:cap.NotRange.Usage;
        auto hi=cap.IsRange?cap.Range.UsageMax:cap.NotRange.Usage;
        level|=isValue&&batteryUsage(cap.UsagePage,lo,hi);
        charging|=chargingUsage(cap.UsagePage,lo,hi);
    }
    void inspect(HIDP_REPORT_TYPE type,USHORT values,USHORT buttons,PHIDP_PREPARSED_DATA pp){
        if(values){
            std::vector<HIDP_VALUE_CAPS> v(values);
            if(HidP_GetValueCaps(type,v.data(),&values,pp)!=HIDP_STATUS_SUCCESS)complete=false;
            else for(USHORT i=0;i<values;++i)add(v[i],true);
        }
        if(buttons){
            std::vector<HIDP_BUTTON_CAPS> b(buttons);
            if(HidP_GetButtonCaps(type,b.data(),&buttons,pp)!=HIDP_STATUS_SUCCESS)complete=false;
            else for(USHORT i=0;i<buttons;++i)add(b[i],false);
        }
    }
};
int main(int argc,char** argv){
    if(argc!=2)return 2;
    if(!strcmp(argv[1],"--self-test")){
        HIDP_VALUE_CAPS v{};v.IsRange=TRUE;v.UsagePage=0x85;
        v.Range.UsageMin=0x60;v.Range.UsageMax=0x70;
        Fields f;f.add(v,true);
        if(!f.level||f.charging)return 1;
        HIDP_BUTTON_CAPS b{};b.UsagePage=0x85;b.NotRange.Usage=0x44;f.add(b,false);
        if(!f.charging||batteryUsage(0xffff,0,255)||batteryUsage(6,0x21,0x22))return 1;
        if(scale(255,0,100)!=-1||scale(50,0,100)!=50||scale(0,0,100)!=0||scale(1,2,7)!=-1)return 1;
        if(profile(0x045e,0x028e)||profile(0x413d,0x2131)!=3||profile(0x3151,0x502f)!=1||
           profile(0x379a,0x6600)!=2||profile(0x0d8c,0x0334)!=2)return 1;
        puts("HID descriptor ranges, level checks and profile isolation OK");return 0;
    }
    if(strlen(argv[1])!=1||argv[1][0]<'1'||argv[1][0]>'4')return 2;
    for(const auto& c:EnumHid()){
        if(profile(c.vid,c.pid)!=unsigned(argv[1][0]-'0'))continue;
        Fields fields;
        HANDLE h=CreateFileW(c.path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        PHIDP_PREPARSED_DATA pp=nullptr;
        HIDP_CAPS caps{};
        if(h==INVALID_HANDLE_VALUE||!HidD_GetPreparsedData(h,&pp)||HidP_GetCaps(pp,&caps)!=HIDP_STATUS_SUCCESS)
            fields.complete=false;
        else{
            fields.inspect(HidP_Input,caps.NumberInputValueCaps,caps.NumberInputButtonCaps,pp);
            fields.inspect(HidP_Feature,caps.NumberFeatureValueCaps,caps.NumberFeatureButtonCaps,pp);
        }
        if(pp)HidD_FreePreparsedData(pp);
        if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
        printf("%04X:%04X,%d,%04X,%04X,%u,%u,%u,%d,%d,%d\n",unsigned(c.vid),unsigned(c.pid),c.iface,
            unsigned(caps.UsagePage),unsigned(caps.Usage),unsigned(caps.InputReportByteLength),
            unsigned(caps.OutputReportByteLength),unsigned(caps.FeatureReportByteLength),
            fields.level,fields.charging,fields.complete);
    }
}
